// Picture source: the camera on this board, another board's camera on the network, or the
// printer's own camera (printer_cam.cpp).
//
// The board-camera part is adapted, by way of an earlier camera firmware by GrayHatGuy, from
// Espressif's CameraWebServer example (Apache-2.0), Copyright Espressif Systems (Shanghai) PTE LTD.
// Changes: XIAO Sense only, left out without a camera, hub settings, no battery modes, network source added.
// License: licenses/Apache-2.0.txt
#include "camera.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include "app.h"
#include "esp_camera.h"
#include "printer_cam.h"
#if HUB_CAMERA
#include "camera_pins.h"
#endif

static const uint32_t IDLE_OFF_MS = 30000;
static const size_t MAX_FRAME = 512 * 1024, SPARE = 300 * 1024;

// The index is stored in flash: append new entries, don't reorder.
static const struct { const char* name; framesize_t size; } RES[] = {
  {"320x240", FRAMESIZE_QVGA}, {"640x480", FRAMESIZE_VGA}, {"800x600", FRAMESIZE_SVGA},
  {"1024x768", FRAMESIZE_XGA}, {"1280x720", FRAMESIZE_HD}, {"1600x1200", FRAMESIZE_UXGA}};
static const uint8_t RES_COUNT = sizeof(RES) / sizeof(RES[0]);

static SemaphoreHandle_t mux;
static volatile bool on = false;
static volatile uint32_t lastUse = 0, lastPrinterUse = 0;
static uint16_t pid = 0;
static int lastError = 0;
static bool fitted = HUB_CAMERA;                     // a camera on this board; looked for once, at start
static volatile uint32_t frames = 0, failures = 0, damaged = 0;
static const char* volatile problems[core::CAM_IDS] = {"", "", "", "", "", "", ""};
static volatile uint32_t bytesOf[core::CAM_IDS] = {0};

uint8_t camResolutionCount() { return RES_COUNT; }
const char* camResolutionName(uint8_t i) { return i < RES_COUNT ? RES[i].name : "?"; }

#if HUB_CAMERA
static uint32_t lastGrab = 0, lastInitFail = 0;

static void discardFrames(int n) {
  while (n-- > 0) {
    camera_fb_t* fb = esp_camera_fb_get();
    if (!fb) return;
    esp_camera_fb_return(fb);
  }
}

static void stopLocked() {
  if (!on) return;
  esp_camera_deinit();                               // also stops the sensor clock
  on = false;
}

static bool startLocked(const CamSettings& cfg) {
  if (on) return true;
  if (lastError && millis() - lastInitFail < 5000) return false;

  camera_config_t c;
  memset(&c, 0, sizeof(c));
  c.ledc_channel = LEDC_CHANNEL_0;
  c.ledc_timer = LEDC_TIMER_0;
  c.pin_pwdn = PWDN_GPIO_NUM;
  c.pin_reset = RESET_GPIO_NUM;
  c.pin_xclk = XCLK_GPIO_NUM;
  c.pin_sccb_sda = SIOD_GPIO_NUM;
  c.pin_sccb_scl = SIOC_GPIO_NUM;
  c.pin_d0 = Y2_GPIO_NUM;
  c.pin_d1 = Y3_GPIO_NUM;
  c.pin_d2 = Y4_GPIO_NUM;
  c.pin_d3 = Y5_GPIO_NUM;
  c.pin_d4 = Y6_GPIO_NUM;
  c.pin_d5 = Y7_GPIO_NUM;
  c.pin_d6 = Y8_GPIO_NUM;
  c.pin_d7 = Y9_GPIO_NUM;
  c.pin_vsync = VSYNC_GPIO_NUM;
  c.pin_href = HREF_GPIO_NUM;
  c.pin_pclk = PCLK_GPIO_NUM;
  c.xclk_freq_hz = 20000000;
  c.pixel_format = PIXFORMAT_JPEG;
  c.frame_size = RES[cfg.resolution].size;
  c.jpeg_quality = cfg.quality;
  // One buffer, refilled only after it is read: the fps limit then limits capture
  // work too, instead of the sensor transfer running flat out.
  c.fb_count = 1;
  c.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  c.fb_location = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;

  lastError = esp_camera_init(&c);
  if (lastError != ESP_OK) {
    lastInitFail = millis();
    problems[CAM_BOARD] = lastError == ESP_ERR_NO_MEM ? "Not enough memory for the camera" : "No camera found on the hub board";
    Serial.printf("[cam] init failed: 0x%x (%s)\n", lastError, esp_err_to_name(lastError));
    return false;
  }
  on = true;

  sensor_t* s = esp_camera_sensor_get();
  pid = s->id.PID;
  // From the stock example: the OV3660 is upside down and oversaturated by default.
  bool flip = cfg.vflip;
  if (pid == OV3660_PID) {
    flip = !flip;
    s->set_brightness(s, 1);
    s->set_saturation(s, -2);
  }
  s->set_vflip(s, flip);
  s->set_hmirror(s, cfg.hmirror);
  discardFrames(3);                                  // give auto-exposure a start
  lastGrab = millis();
  return true;
}

// The same start as for a picture, so a camera that works is found. Only a clear "nothing there"
// counts as no camera.
static void lookForCamera() {
  CamSettings c = camSettingsGet();
  c.resolution = 0;
  uint32_t t0 = millis();
  for (int i = 0; i < 2 && millis() - t0 < 3000; i++) {   // a second look, unless the first was slow
    lastError = 0;
    if (startLocked(c)) { stopLocked(); fitted = true; break; }
    bool none = lastError == ESP_ERR_NOT_FOUND || lastError == ESP_ERR_CAMERA_NOT_DETECTED ||
                lastError == ESP_ERR_NOT_SUPPORTED || lastError == ESP_ERR_CAMERA_NOT_SUPPORTED;
    fitted = !none;
    if (!none) break;
    delay(100);
  }
  if (!fitted) Serial.println("[cam] no camera on this board");
  lastError = 0;
  problems[CAM_BOARD] = "";
}
#else
static void stopLocked() {}
#endif

bool frameReserve(Frame& f, size_t n) {
  if (n <= f.cap) return true;
  size_t want = n + n / 4;
  if (ESP.getFreePsram() < want + SPARE) return false;   // the rest is for the printer's data
  uint8_t* b = (uint8_t*)ps_realloc(f.buf, want);
  if (!b) return false;
  f.buf = b;
  f.cap = want;
  return true;
}

#if HUB_CAMERA
static bool grabBoard(Frame& f, const CamSettings& cfg) {
  if (!startLocked(cfg)) return false;
  // The single buffer holds an old frame if nobody has read it recently.
  if (millis() - lastGrab > 250) discardFrames(1);
  bool ok = false;
  for (int tries = 0; tries < 3 && !ok; tries++) {
    camera_fb_t* fb = esp_camera_fb_get();
    if (!fb) break;
    if (!core::looksLikeJpeg(fb->buf, fb->len)) damaged++;   // cut off: take another
    else if (frameReserve(f, fb->len)) {
      memcpy(f.buf, fb->buf, fb->len);
      f.len = fb->len;
      ok = true;
    }
    esp_camera_fb_return(fb);
  }
  if (!ok) {
    problems[CAM_BOARD] = "The hub camera stopped sending pictures";
    stopLocked();                                    // full restart on the next request
  }
  lastGrab = millis();
  return ok;
}
#endif

static bool grabNetwork(Frame& f, int cam) {
  const char* volatile& problem = problems[cam];
  NetCams nets = netCamsGet();
  const char* host = nets.cam[core::netSlot(cam)].host;
  char ip[16], url[48];
  uint16_t port;
  const char* const AWAY = "Network camera not reachable";
  if (WiFi.status() != WL_CONNECTED || !core::parseCamHost(host, ip, port) ||
      WiFi.localIP().toString() == ip) {             // its own address: would wait for itself
    problem = AWAY;
    return false;
  }
  snprintf(url, sizeof(url), "http://%s:%u/capture", ip, port);
  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(1500);
  http.setTimeout(4000);                             // the first picture after a pause is slow
  if (!http.begin(client, url)) { problem = AWAY; return false; }
  core::CamPasswords w = camPasswordsGet();
  if (w.p[core::netSlot(cam)][0]) http.setAuthorization("rhizome", w.p[core::netSlot(cam)]);
  int code = http.GET();
  int n = http.getSize();
  bool ok = false;
  if (code == 200 && n > 0 && (size_t)n <= MAX_FRAME && frameReserve(f, n)) {
    size_t got = 0;
    uint32_t t0 = millis();
    while (got < (size_t)n && millis() - t0 < 4000) {
      int r = client.read(f.buf + got, n - got);
      if (r > 0) got += r;
      else if (!client.connected()) break;
      else delay(2);
    }
    ok = got == (size_t)n && core::looksLikeJpeg(f.buf, n);
    if (ok) f.len = n;
  }
  if (!ok && code == 200) damaged++;
  if (code == 401) problem = "The network camera wants its access token. Enter it in Settings";
  else if (code == 429) problem = "The network camera got too many wrong passwords and waits";
  else if (!ok) problem = code > 0 ? "Network camera did not send a usable picture" : AWAY;
  http.end();
  return ok;
}

bool camConfigured(int cam) {
  if (cam == CAM_BOARD) return fitted;
  if (camOnlyGet()) return false;
  if (cam == CAM_PRINTER) return true;
  int s = core::netSlot(cam);
  return s >= 0 && netCamsGet().cam[s].host[0];
}

static bool getJpeg(int cam, Frame& f) {
  Lock l(mux);
  bool ok = false;
#if HUB_CAMERA
  if (cam == CAM_BOARD) ok = grabBoard(f, camSettingsGet());
#endif
  if (cam == CAM_BOARD) {}
  else if (cam == CAM_PRINTER) {
    const char* why = "";
    bool bad = false;
    // Only next to a working connection: before that, the hub may not know yet if LAN Only mode is on.
    if (!printerOnline()) { printerCamStop(); why = printerLanOff() ? "LAN Only mode is off" : "The printer isn't connected"; }
    else ok = printerCamGrab(f, why, bad);
    if (bad) damaged++;
    if (!ok) problems[cam] = why;
  }
  else ok = grabNetwork(f, cam);
  if (ok) { frames++; bytesOf[cam] = f.len; problems[cam] = ""; }
  else failures++;
  if (cam == CAM_BOARD) lastUse = millis();
  if (cam == CAM_PRINTER) lastPrinterUse = millis();
  return ok;
}

bool camGetJpeg(int cam, Frame& f) {
  if (!camConfigured(cam)) return false;
  bool ok = getJpeg(cam, f);
  char note[200];
  if (cam == CAM_PRINTER && printerCamNote(note, sizeof(note))) printerNote(note);   // after the lock is free again
  return ok;
}

void camRelease(int cam) {
  if (cam != CAM_PRINTER) return;
  Lock l(mux);
  printerCamStop();
}

void camBegin() {
  mux = xSemaphoreCreateMutex();
#if HUB_CAMERA
  lookForCamera();
#endif
}

// New settings are read at the next start. Checked in loop(), so saving never waits
// for a slow network camera.
static volatile bool restartCam = false;
void camReconfigure() { restartCam = true; }

void camIdleCheck() {
  bool boardIdle = on && millis() - lastUse >= IDLE_OFF_MS;
  bool printerIdle = printerCamOpen() && millis() - lastPrinterUse >= IDLE_OFF_MS;
  if (!restartCam && !boardIdle && !printerIdle) return;
  if (xSemaphoreTake(mux, 0) != pdTRUE) return;      // in use right now
  if (restartCam) {
    restartCam = false;
    lastError = 0;
    for (int i = 0; i < core::CAM_IDS; i++) { problems[i] = ""; bytesOf[i] = 0; }
    stopLocked();
    printerCamStop();
  }
  if (on && millis() - lastUse >= IDLE_OFF_MS) stopLocked();
  if (printerCamOpen() && millis() - lastPrinterUse >= IDLE_OFF_MS) printerCamStop();
  xSemaphoreGive(mux);
}

static const char* camName(int cam, const NetCams& n) {
  if (cam == CAM_BOARD) return camOnlyGet() ? "Camera" : "Hub camera";
  if (cam == CAM_PRINTER) return "Printer's camera";
  int s = core::netSlot(cam);
  return s < 0 ? "" : n.cam[s].name[0] ? n.cam[s].name : n.cam[s].host;
}

void camStatus(JsonObject o) {
  CamSettings c = camSettingsGet();
  int s = c.source;
  o["cam"] = s;
  o["source"] = s == CAM_BOARD ? "board" : s == CAM_PRINTER ? "printer" : core::netSlot(s) >= 0 ? "network" : "off";
  if (s == CAM_OFF || s >= core::CAM_IDS) return;
  o["name"] = String(camName(s, netCamsGet()));
  if (s == CAM_BOARD) {
    o["on"] = (bool)on;
    o["sensor"] = pid == OV2640_PID ? "OV2640" : pid == OV3660_PID ? "OV3660" : pid == OV5640_PID ? "OV5640" : pid ? "Unknown" : "";
    o["resolution"] = camResolutionName(c.resolution);
  }
  o["frames"] = frames;
  o["failures"] = failures;
  o["damaged"] = damaged;
  o["frame_bytes"] = bytesOf[s];
  o["error"] = problems[s];
  o["open"] = c.open;
}

void camList(JsonArray a) {
  NetCams n = netCamsGet();
  for (int cam : {(int)CAM_PRINTER, (int)CAM_BOARD, 2, 4, 5, 6}) {
    if (!camConfigured(cam)) continue;
    JsonObject o = a.add<JsonObject>();
    o["cam"] = cam;
    o["name"] = String(camName(cam, n));
    o["error"] = problems[cam];
  }
}
