// Clean Plate Club: looks at the parked plate with the printer's camera. Off until turned on in
// Settings, and only for an A1 mini. The rules for what a look may do are in plate_core.h.
#include <esp_idf_version.h>
#if ESP_IDF_VERSION_MAJOR >= 5
#include <jpeg_decoder.h>
#else
#include <esp_jpg_decode.h>
#endif
#include "app.h"
#include "cam_stream.h"
#include "plate_core.h"

static const uint32_t PARK_MS = 20000, OFTEN_MS = 30000, SELDOM_MS = 120000, OFTEN_FOR_MS = 30 * 60000;
static const uint32_t LIGHT_MS = 5000, ASK_LIMIT_MS = 25000;

static SemaphoreHandle_t mtx = xSemaphoreCreateMutex();
static plate::Judge judge;
static volatile bool due = false;                    // the stream task should take a picture
static bool watching = false, asked = false, kept = false, lightOurs = false, first = false;
static uint32_t since = 0, lastAt = 0, askedAt = 0, lightAt = 0;
static plate::See last = plate::CANT_TELL;
static bool haveLast = false;

// A look that someone asked for with "Check plate now". It only reports; what it means is theirs to confirm. It works
// without Clean Plate Club, and never marks anything.
static enum { NOT_ASKED, WAITING, LOOKING, DONE } check = NOT_ASKED;
static plate::See checkSees = plate::CANT_TELL;
static uint32_t checkAt = 0;
static bool checkLight = false;                      // the light was switched on for it
static bool checkAgain = false;                      // it already looked twice
static const char* checkWhy = "";
static bool checkDim = false;                        // the printer's light is off and stays off: look with the light there is
static char checkInfo[96] = "";                      // what was measured, for finding out why it can't tell
static const char* readProblem = "";
static const uint32_t CHECK_SHOWN_MS = 120000;

static bool offDue = false;                          // switching the light off again was refused, so try again
static uint32_t offAt = 0;

// Call with mtx held.
static void light(bool on) {
  if (!printerCommand("light", on)) { lightOurs = on; lightAt = millis(); offDue = false; }
  else if (!on && !offDue) { offDue = true; offAt = millis(); }
}

// Call with mtx held.
static void checkEnd(plate::See s, const char* why) {
  checkSees = s;
  checkWhy = why;
  checkAt = millis();
  check = DONE;
  if (checkLight) light(false);
  checkLight = lightOurs = false;
}

static void checkTick(const PlateInfo& i, uint32_t now) {
  if (!i.online || i.active) { due = false; return checkEnd(plate::CANT_TELL, i.active ? "The printer started to work" : "The printer isn't connected"); }
  if (now - checkAt > ASK_LIMIT_MS) { due = false; return checkEnd(plate::CANT_TELL, "The camera sent no picture"); }
  if (check == LOOKING || due) return;               // due: a look of its own is on the way, that one first
  if (!checkLight && lightAt && now - lightAt < 3000) return;   // the hub just switched it: wait until the printer says so
  if (!i.lightOn && !checkLight && !checkDim) {
    light(true);
    if (lightOurs) checkLight = true;
    else checkDim = true;                            // daylight can be enough. If it isn't, the answer says why
    return;
  }
  if (checkLight && (!i.lightOn || now - lightAt < LIGHT_MS)) return;   // the camera needs a moment to adjust
  check = LOOKING;
  due = true;
  streamPoke();
}

const char* plateCamCheck() {
  PlateInfo i;
  printerPlateInfo(i);
  if (!i.online) return "The printer isn't connected";
  if (i.active) return "Not while the printer is working";
  if (!i.a1mini) return "The hub only knows the plate of an A1 mini";
  Lock l(mtx);
  if (check == WAITING || check == LOOKING) return nullptr;
  check = WAITING;
  checkAgain = checkDim = false;
  *checkInfo = 0;
  checkLight = lightOurs;                            // it was just switched on for a look of its own
  checkAt = millis();
  return nullptr;
}

void plateCamTick() {                                // from loop()
  static uint32_t tickAt = 0;
  if (millis() - tickAt < 250) return;
  tickAt = millis();
  PlateInfo i;
  printerPlateInfo(i);
  bool on = plateCamGet() && i.a1mini && i.online && i.finished && i.dirty;
  Lock l(mtx);
  uint32_t now = millis();
  if (check == WAITING || check == LOOKING) { checkTick(i, now); return; }
  if (offDue) { if (now - offAt > 600000) offDue = false; else if (i.online && !due) light(false); }
  if (check == DONE && now - checkAt > CHECK_SHOWN_MS) check = NOT_ASKED;
  if (!on) {
    if (lightOurs && (i.lightOn || !i.online || now - lightAt < 10000)) light(false);   // not if someone already did
    lightOurs = false;
    if (watching) { watching = asked = kept = haveLast = false; due = false; judge.reset(); }
    return;
  }
  if (!watching) { watching = true; first = true; since = now; lastAt = now; judge.reset(); }
  if (due) return;                                   // being looked at
  if (asked && now - askedAt > ASK_LIMIT_MS) {       // no picture: the person decides
    asked = false;
    printerPlateClean();
    return;
  }
  uint32_t wait = first ? PARK_MS : now - since < OFTEN_FOR_MS ? OFTEN_MS : SELDOM_MS;
  if (!asked && now - lastAt < wait) return;
  if (!i.lightOn) {
    // The light is only turned on for the first look and when someone asks, not all night long.
    if (!asked && !first) { lastAt = now; return; }
    if (!lightOurs) { light(true); if (!lightOurs) { first = false; lastAt = now; if (asked) { asked = false; printerPlateClean(); } } }
    else if (now - lightAt > LIGHT_MS * 2) { first = false; lastAt = now; lightOurs = false; }
    return;
  }
  if (lightOurs && now - lightAt < LIGHT_MS) return; // the camera needs a moment to adjust
  due = true;
  streamPoke();
}

bool plateCamDue() { return due; }

// The picture at an eighth of its size, as red, green, blue. False if it isn't the size the plate check knows.
#if ESP_IDF_VERSION_MAJOR >= 5
static bool smallRgb(const uint8_t* jpg, size_t len, uint8_t* rgb) {
  esp_jpeg_image_cfg_t c = {};
  c.indata = (uint8_t*)jpg;
  c.indata_size = len;
  c.outbuf = rgb;
  c.outbuf_size = plate::W * plate::H * 3;
  c.out_format = JPEG_IMAGE_FORMAT_RGB888;
  c.out_scale = JPEG_IMAGE_SCALE_1_8;
  esp_jpeg_image_output_t o = {};
  // This gives the picture's own size, whatever the scale was set to.
  if (esp_jpeg_get_image_info(&c, &o) != ESP_OK || o.width != plate::W * 8 || o.height != plate::H * 8) return false;
  return esp_jpeg_decode(&c, &o) == ESP_OK;
}
#else
struct Pic { const uint8_t* jpg; size_t len; uint8_t* rgb; int w, h; };

static size_t readJpg(void* a, size_t at, uint8_t* buf, size_t n) {
  Pic* p = (Pic*)a;
  if (at >= p->len) return 0;
  if (n > p->len - at) n = p->len - at;
  if (buf) memcpy(buf, p->jpg + at, n);
  return n;
}

static bool writeRgb(void* a, uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t* d) {
  Pic* p = (Pic*)a;
  if (!d) {                                          // start (0,0) gives the size, then the end
    if (!x && !y) { p->w = w; p->h = h; }
    return p->w == plate::W && p->h == plate::H;
  }
  for (int r = 0; r < h; r++)
    if (y + r < plate::H && x < plate::W)
      memcpy(p->rgb + ((y + r) * plate::W + x) * 3, d + r * w * 3, 3 * (x + w > plate::W ? plate::W - x : w));
  return true;
}

static bool smallRgb(const uint8_t* jpg, size_t len, uint8_t* rgb) {
  Pic p = {jpg, len, rgb, 0, 0};
  return esp_jpg_decode(len, JPG_SCALE_8X, readJpg, writeRgb, &p) == ESP_OK;
}
#endif

bool plateLookAt(const uint8_t* jpg, size_t len, plate::Look& out) {
  const size_t N = plate::W * plate::H;
  uint8_t* mem = (uint8_t*)heap_caps_malloc(N * (3 + 4 + 1 + 2), MALLOC_CAP_SPIRAM);
  if (!mem) { readProblem = "The hub is out of memory"; return false; }
  uint8_t* rgb = mem + N * 6;                        // floats first, then the 16-bit list, so all are aligned
  bool ok = smallRgb(jpg, len, rgb);
  if (!ok) readProblem = "The hub couldn't read the camera's picture";
  if (ok) out = plate::look(rgb, (float*)mem, mem + N * 9, (uint16_t*)(mem + N * 4));
  free(mem);
  return ok;
}

// From the stream task, with the picture it took for us, or null if there was none.
void plateCamLook(const uint8_t* jpg, size_t len) {
  plate::Look k;
  uint32_t t0 = millis();
  readProblem = "The camera sent no picture";
  bool ok = jpg && plateLookAt(jpg, len, k);
  static const char* const N[] = {"can't tell", "empty", "print"};
  Serial.printf("[plate] %s, contrast %.1f, fit %.1f, height %.2f, largest %d of %d, %u ms\n",
                ok ? N[k.see] : "no picture", k.contrast, k.fit, k.height, k.largest, k.total, (unsigned)(millis() - t0));
  bool clear = false, camera = false;
  {
    Lock l(mtx);
    due = false;
    if (check == LOOKING) {
      // The hub switched the light on itself: the camera may not have adjusted yet. One more look before answering.
      if (checkLight && !checkAgain && (!ok || k.see == plate::CANT_TELL)) {
        checkAgain = true;
        check = WAITING;
        lightAt = millis();
        return;
      }
      if (ok && watching) judge.note(k.see);         // worth remembering for the next look
      bool dim = checkDim;
      checkEnd(ok ? k.see : plate::CANT_TELL, !ok ? readProblem : dim && k.see == plate::CANT_TELL ? "The printer's light is off, and the hub can't turn it on" : "");
      if (ok) snprintf(checkInfo, sizeof(checkInfo), "edges %.1f, height %.2f, contrast %.1f, marked %d/%d, patch %d/%d, %u KB%s",
                       k.fit, k.height, k.contrast, k.largest, k.total, k.patch, k.colored, (unsigned)(len / 1024), dim ? ", light off" : "");
      return;
    }
    if (check == WAITING && watching) checkLight = false;   // this look turns the light off again: let the next one see to it
    if (!watching) return;
    lastAt = millis();
    first = false;
    last = ok ? k.see : plate::CANT_TELL;
    haveLast = true;
    auto act = judge.judge(last, asked);
    clear = act == plate::Judge::CLEAR;
    camera = clear && !asked;
    kept = act == plate::Judge::KEEP || (kept && last == plate::PRINT);   // still there
    asked = false;
    if (lightOurs) light(false);
    lightOurs = false;
  }
  if (camera) printerPlateSeenEmpty();
  else if (clear) printerPlateClean();
}

// Someone pressed "Plate is clean". true: the camera checks first, the answer follows in the status.
bool plateCamAsk() {
  Lock l(mtx);
  if (!watching) return false;
  asked = true;
  kept = false;
  askedAt = millis();
  return true;
}

void plateCamStatus(JsonObject printer) {
  Lock l(mtx);
  if (check != NOT_ASKED) {
    JsonObject c = printer["plate_check"].to<JsonObject>();
    static const char* const S[] = {"unknown", "empty", "print"};
    if (check != DONE) c["checking"] = true;
    else { c["sees"] = S[checkSees]; if (*checkWhy) c["why"] = checkWhy; if (*checkInfo) c["info"] = checkInfo; }
  }
  if (!watching) return;
  JsonObject o = printer["plate_cam"].to<JsonObject>();
  static const char* const N[] = {"unknown", "empty", "print"};
  if (haveLast) { o["sees"] = N[last]; o["age_s"] = (millis() - lastAt) / 1000; }
  if (asked) o["checking"] = true;
  if (kept) o["kept"] = true;
}
