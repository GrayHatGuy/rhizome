// One task takes every picture and sends it to all viewers. The web server only hands
// over the socket, so neither a slow camera nor a slow viewer holds up the dashboard.
// The design comes from an earlier camera firmware by GrayHatGuy, after Espressif's CameraWebServer example,
// Apache-2.0, see licenses/Apache-2.0.txt. Changed: single pictures use it too.
#include "printer_cam.h"
#include "cam_stream.h"
#include <lwip/sockets.h>
#include "app.h"
#include "camera.h"

#define BOUNDARY "rhizomeframe"
static const int MAX_LIVE = 3, SLOTS = 5;            // the rest is kept for single pictures
static const uint32_t SEND_MS = 2500;

struct Viewer { httpd_handle_t server; int fd; bool live; int cam; };
static Viewer viewers[SLOTS];
static SemaphoreHandle_t mux;
static TaskHandle_t task;
static volatile int count = 0, liveCount = 0;
static volatile uint32_t dropped = 0;           // live viewers too slow to keep up, or gone
static volatile float fps[core::CAM_IDS] = {0};

// Snapshots for the camera page. Taken only while a page asks for them.
static const uint32_t WATCH_MS = 15000;              // how long after the last request to go on
static const uint32_t LIVE_GAP_MS = 10000;           // while someone watches live: one snapshot per this time
static const size_t MAX_SNAP = 300 * 1024;           // times 6 cameras = 1.8 MB of PSRAM at most
static const uint32_t MIN_FREE = 60000, MIN_BLOCK = 45000;   // room for one more encrypted connection
static struct { Frame f; uint32_t seq, at; bool tooBig; } snaps[core::CAM_IDS];
static SemaphoreHandle_t snapMux;
static volatile uint32_t watchedAt = 0;
static volatile bool watched = false, lowMemory = false;

// Why the last send failed, for the monitor: 0 = took too long, else errno.
static int sendErr = 0;

static bool sendAll(int fd, const void* data, size_t n, uint32_t deadline) {
  const uint8_t* p = (const uint8_t*)data;
  while (n) {
    if ((int32_t)(millis() - deadline) > 0) { sendErr = 0; return false; }
    int r = send(fd, p, n, 0);
    if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) continue;   // busy: keep trying until the deadline
    if (r <= 0) { sendErr = errno; return false; }
    p += r;
    n -= r;
  }
  return true;
}

static void drop(int i) {                            // call with mux held
  if (viewers[i].live) liveCount--;
  viewers[i].fd = -1;
  count--;
}

// The server calls this for every socket it closes. Taking the mutex means a socket
// can't be closed (and its number reused) while the task is writing to it.
void streamOnClose(httpd_handle_t, int fd) {
  { Lock l(mux); for (int i = 0; i < SLOTS; i++) if (viewers[i].fd == fd) drop(i); }
  close(fd);
}

static bool sendTo(const Viewer& v, const Frame& f, bool ok) {
  uint32_t deadline = millis() + SEND_MS + f.len / 100;   // large pictures get longer
  char h[200];
  int n;
  if (v.live) {
    if (!ok) return camConfigured(v.cam);            // keep waiting for the camera
    n = snprintf(h, sizeof(h), "--" BOUNDARY "\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", (unsigned)f.len);
    return sendAll(v.fd, h, n, deadline) && sendAll(v.fd, f.buf, f.len, deadline) && sendAll(v.fd, "\r\n", 2, deadline);
  }
  if (!ok) {
    static const char E[] = "HTTP/1.1 503 Service Unavailable\r\nContent-Type: text/plain\r\nContent-Length: 17\r\n"
                            "Connection: close\r\n\r\nNo camera picture";
    sendAll(v.fd, E, sizeof(E) - 1, deadline);
    return false;
  }
  n = snprintf(h, sizeof(h), "HTTP/1.1 200 OK\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n"
               "Cache-Control: no-store\r\nConnection: close\r\n\r\n", (unsigned)f.len);
  if (sendAll(v.fd, h, n, deadline)) sendAll(v.fd, f.buf, f.len, deadline);
  return false;                                      // one picture, then done
}

static void keepSnap(int cam, const Frame& f) {
  Lock l(snapMux);
  auto& p = snaps[cam];
  p.tooBig = f.len > MAX_SNAP;
  if (p.tooBig || !frameReserve(p.f, f.len)) return;
  memcpy(p.f.buf, f.buf, f.len);
  p.f.len = f.len;
  p.seq++;
  p.at = millis();
}

static volatile bool hold = false, held = false;
static volatile uint32_t holdAt = 0;

static bool snapNeeded() { return watched && millis() - watchedAt < WATCH_MS; }

// Sends the picture to the viewers of this camera that were waiting before it was taken.
static void deliver(int cam, const int fds[SLOTS], const Frame& f, bool ok) {
  for (int i = 0; i < SLOTS; i++) {
    Lock l(mux);                                     // per viewer, so the server waits for one at most
    if (fds[i] < 0 || viewers[i].fd != fds[i] || viewers[i].cam != cam) continue;
    uint32_t sendStart = millis();
    if (sendTo(viewers[i], f, ok)) {
      httpd_sess_update_lru_counter(viewers[i].server, viewers[i].fd);   // don't recycle a live stream
      continue;
    }
    if (viewers[i].live) {
      dropped++;
      Serial.printf("[cam] viewer dropped after %u ms, picture %u bytes, %s %d\n", (unsigned)(millis() - sendStart),
                    (unsigned)f.len, sendErr ? "error" : "too slow", sendErr);
    }
    httpd_sess_trigger_close(viewers[i].server, viewers[i].fd);
    drop(i);
  }
}

// The printer's first picture after a start, before anyone asks: it is there when the page opens. A few tries, then the page asks.
static volatile bool firstPic = true;
static int firstTries = 0;
static uint32_t firstAt = 0;
static bool firstWanted() { return firstPic && firstTries < 4 && printerOnline(); }
static bool firstDue() { return firstWanted() && (!firstTries || millis() - firstAt > 11000); }   // after the camera's own pause

static void run(void*) {
  Frame f;
  core::SnapPlan plan;
  uint32_t windowStart = millis(), lastSnap = 0;
  uint32_t got[core::CAM_IDS] = {0};
  int turn = 0;
  for (;;) {
    if (hold && millis() - holdAt < 40000) {
      if (!held) camRelease(CAM_PRINTER);
      held = true;
      delay(100);
      continue;
    }
    held = false;
    // Hang up on the printer's camera as soon as nobody watches it. A line left open and unread fills up, and that can jam the
    // camera inside the printer until the printer is restarted (seen on 2026-12-28: leaving the page and coming back).
    if (printerCamOpen()) {
      bool wanted = false;
      { Lock l(mux); for (auto& v : viewers) if (v.fd >= 0 && v.cam == CAM_PRINTER) wanted = true; }
      if (!wanted) camRelease(CAM_PRINTER);
    }
    if (count == 0 && !snapNeeded() && !plateCamDue() && !firstDue()) {
      for (auto& x : fps) x = 0;
      memset(got, 0, sizeof(got));
      watched = false;
      ulTaskNotifyTake(pdTRUE, firstWanted() ? pdMS_TO_TICKS(1000) : portMAX_DELAY);
      windowStart = millis();
      plan = core::SnapPlan();                       // after weeks, its times would seem to lie ahead
      continue;
    }
    uint32_t t0 = millis(), period = 200;

    // 1. Viewers. Several cameras watched at once take turns.
    int fds[SLOTS], cam = 0;
    {
      Lock l(mux);
      for (int i = 0; i < SLOTS; i++) fds[i] = viewers[i].fd;
      for (int k = 1; k <= core::CAM_IDS && !cam; k++) {
        int c = (turn + k) % core::CAM_IDS;
        for (auto& v : viewers) if (v.fd >= 0 && v.cam == c) cam = c;
      }
    }
    if (cam) {
      turn = cam;
      bool ok = camGetJpeg(cam, f);
      deliver(cam, fds, f, ok);
      // Last viewer served: don't leave the printer sending pictures that nobody reads.
      bool wanted = false;
      { Lock l(mux); for (auto& v : viewers) if (v.fd >= 0 && v.cam == cam) wanted = true; }
      if (ok && !wanted) camRelease(cam);
      if (ok) {
        got[cam]++;
        if (cam == CAM_PRINTER) firstPic = false;
        if (snapNeeded() || cam == CAM_PRINTER) keepSnap(cam, f);   // the printer's last one is always kept: a new one takes seconds
        if (snapNeeded()) plan.done(cam, millis(), true);
      }
      period = ok ? 1000 / camSettingsGet().maxFps : 1000;
    }

    if (!hold && !cam && firstDue()) {
      firstTries++;
      firstAt = millis();
      if (ESP.getFreeHeap() >= MIN_FREE && camGetJpeg(CAM_PRINTER, f)) { firstPic = false; keepSnap(CAM_PRINTER, f); }
      firstAt = millis();
      bool live = false;
      { Lock l(mux); for (auto& v : viewers) if (v.fd >= 0 && v.cam == CAM_PRINTER) live = true; }
      if (!live) camRelease(CAM_PRINTER);
    }

    // Clean Plate Club: one picture, also when nobody is watching.
    if (!hold && plateCamDue()) {
      bool ok = ESP.getFreeHeap() >= MIN_FREE && camGetJpeg(CAM_PRINTER, f);
      plateCamLook(ok ? f.buf : nullptr, f.len);
      bool live = false;
      { Lock l(mux); for (auto& v : viewers) if (v.fd >= 0 && v.cam == CAM_PRINTER) live = true; }
      if (!live) camRelease(CAM_PRINTER);
    }

    // 2. At most one snapshot, so live video is held up by one camera at a time.
    lowMemory = ESP.getFreeHeap() < MIN_FREE ||
                heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < MIN_BLOCK;
    if (!hold && snapNeeded() && !lowMemory && (!liveCount || millis() - lastSnap > LIVE_GAP_MS)) {
      bool have[core::CAM_IDS];
      for (int i = 0; i < core::CAM_IDS; i++) have[i] = camConfigured(i);
      int c = plan.pick(have, millis());
      if (c > 0) {
        bool ok = camGetJpeg(c, f);
        if (ok) {
          keepSnap(c, f);
          if (c == CAM_PRINTER) firstPic = false;
          bool live = false;
          { Lock l(mux); for (auto& v : viewers) if (v.fd >= 0 && v.cam == c) live = true; }
          if (!live) camRelease(c);
        }
        plan.done(c, millis(), ok);
        lastSnap = millis();
      }
    }

    if (millis() - windowStart >= 3000) {
      for (int i = 0; i < core::CAM_IDS; i++) { fps[i] = got[i] * 1000.0f / (millis() - windowStart); got[i] = 0; }
      windowStart = millis();
    }
    uint32_t spent = millis() - t0;
    // A new viewer ends the wait early; the frame-rate limit is kept by the minimum delay.
    if (spent < period) ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(period - spent));
    delay(20);
  }
}

bool streamAdd(httpd_req_t* r, bool live, int cam) {
  static const char HEAD[] = "HTTP/1.1 200 OK\r\nContent-Type: multipart/x-mixed-replace;boundary=" BOUNDARY
                             "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
  int fd = httpd_req_to_sockfd(r);
  {
    Lock l(mux);
    if (live && liveCount >= MAX_LIVE) return false;
    int slot = -1;
    for (int i = 0; i < SLOTS; i++) {
      if (viewers[i].fd == fd) return false;         // second request on a busy socket
      if (viewers[i].fd < 0 && slot < 0) slot = i;
    }
    if (slot < 0) return false;
    timeval tv = {0, 250000};                         // short waits, so sendAll can enforce its deadline
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    if (live) httpd_send(r, HEAD, sizeof(HEAD) - 1);  // if this fails, the first frame fails too
    viewers[slot] = {r->handle, fd, live, cam};
    count++;
    if (live) liveCount++;
  }
  xTaskNotifyGive(task);
  return true;
}

void streamBegin() {
  mux = xSemaphoreCreateMutex();
  snapMux = xSemaphoreCreateMutex();
  for (auto& v : viewers) v.fd = -1;
  xTaskCreate(run, "stream", 10240, nullptr, 4, &task);
}

void streamStatus(JsonVariant o) {
  o["viewers"] = (int)liveCount;
  o["dropped"] = dropped;
  int cam = camSettingsGet().source;
  if (liveCount && cam < core::CAM_IDS) o["fps"] = roundf(fps[cam] * 10) / 10;
}

bool streamOthersWait(int cam) {
  Lock l(mux);
  for (auto& v : viewers) if (v.fd >= 0 && v.cam != cam) return true;
  return false;
}

void streamPoke() { if (task) xTaskNotifyGive(task); }

bool camHold(bool on) {
  if (!on) { hold = false; return true; }
  if (!task) return true;
  holdAt = millis();
  hold = true;
  xTaskNotifyGive(task);
  for (int i = 0; i < 100 && !held; i++) delay(100);
  return held;
}

void snapWatch() {
  watchedAt = millis();
  if (watched) return;
  watched = true;
  xTaskNotifyGive(task);
}

void snapStatus(JsonDocument& d) {
  d["low_memory"] = (bool)lowMemory;
  Lock l(snapMux);
  for (JsonObject o : d["cams"].as<JsonArray>()) {
    int c = o["cam"];
    o["fps"] = roundf(fps[c] * 10) / 10;
    if (snaps[c].tooBig) o["error"] = "Picture is over 300 KB. Choose a smaller size on that camera";
    if (!snaps[c].seq) continue;
    o["seq"] = snaps[c].seq;
    o["age_s"] = (millis() - snaps[c].at) / 1000;
    o["bytes"] = snaps[c].f.len;
  }
}

void snapForget(int cam) {
  Lock l(snapMux);
  free(snaps[cam].f.buf);
  snaps[cam].f = Frame();
  snaps[cam].seq = 0;
  snaps[cam].tooBig = false;
  if (cam == CAM_PRINTER) { firstTries = 0; firstPic = true; }   // another printer: fetch its first one too
}

// Copied first: sending to a slow phone must not hold up the stream task.
bool snapCopy(int cam, Frame& out, uint32_t* age) {
  Lock l(snapMux);
  auto& p = snaps[cam];
  if (!p.seq || !frameReserve(out, p.f.len)) return false;
  memcpy(out.buf, p.f.buf, p.f.len);
  out.len = p.f.len;
  if (age) *age = (millis() - p.at) / 1000;
  return true;
}
