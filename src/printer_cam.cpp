#include "printer_cam.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include "app.h"
#include "cam_stream.h"

static const uint16_t PORT = 6000;
static const uint32_t FIRST_BYTE_MS = 8000, BODY_MS = 5000;   // without a single byte
static const uint32_t LONGEST_MS = 40000;            // for one picture, while data still comes: slow when others, such as Bambu Studio, watch too
static const uint32_t SHARED_MS = 8000;              // when someone waits for another camera: they take turns
static const uint32_t STALE_MS = 6000;               // unread longer than this: old pictures are queued up
static const uint32_t RETRY_MS = 10000;              // don't hammer the printer after a failure

static WiFiClientSecure tls;
static bool camOpen = false;
static uint32_t lastRead = 0, failedAt = 0;
static bool backoff = false;
static const char* lastProblem = "";

bool printerCamOpen() { return camOpen; }

void printerCamStop() {
  if (camOpen) tls.stop();
  camOpen = false;
  backoff = false;
}

static size_t readGot = 0;                           // how much of it came, for the message
static uint32_t readMs = 0;

static bool readExact(uint8_t* b, size_t n, uint32_t limit) {
  size_t got = readGot = 0;
  const uint32_t t0 = millis();
  uint32_t last = t0, asked = t0;
  bool shared = false;
  while (got < n) {
    int r = tls.read(b + got, n - got);
    if (r > 0) { readGot = got += r; last = millis(); if (last - t0 < SHARED_MS) continue; }
    if (got >= n) break;
    if (millis() - asked > 500) { asked = millis(); shared = streamOthersWait(CAM_PRINTER); }
    if (shared && millis() - t0 > SHARED_MS) { readMs = millis() - t0; return false; }
    if (!tls.connected() || millis() - last > limit || millis() - t0 >= LONGEST_MS) { readMs = millis() - t0; return false; }
    delay(5);
  }
  return true;
}

// Where the time goes until the first picture after a start, so that a slow start explains itself.
static int tries = 0;
static bool firstDone = false;
static char note[200] = "";
static uint32_t tLine = 0, tByte = 0, tWhole = 0;     // ms: connection and encryption, waiting for the first byte, the picture

bool printerCamNote(char* out, size_t n) {
  if (!note[0]) return false;
  strlcpy(out, note, n);
  note[0] = 0;
  return true;
}

static const char* connectCam() {
  Settings s = settingsGet();
  if (!s.printerReady()) return "Set up the printer first";
  if (!s.hasPin) return "Waiting for the first printer connection";
  tls.setInsecure();                                 // checked against the remembered certificate below
  tls.setHandshakeTimeout(10);
  camOpen = true;                                       // so that a failure below is cleaned up
  if (!tls.connect(s.ip, PORT, 4000)) return "Printer camera not reachable";
  uint8_t fp[32], hello[80];
  if (!tls.getFingerprintSHA256(fp)) return "Printer camera not reachable";
  if (memcmp(fp, s.pin, 32)) return "Printer certificate changed";       // code not sent
  core::printerCamHello(s.code, hello);
  if (tls.write(hello, sizeof(hello)) != sizeof(hello)) return "Printer camera closed the connection";
  return nullptr;
}

static int row = 0;                                  // failures one after the other, once it had worked

static bool failWith(const char* why, const char*& problem) {
  printerCamStop();
  problem = lastProblem = why;
  if (!firstDone && ++tries <= 5)
    snprintf(note, sizeof(note), "No picture at %u s, try %d: %.60s (line %u ms, byte %u ms)", (unsigned)(millis() / 1000), tries, why, (unsigned)tLine, (unsigned)tByte);
  if (firstDone && ++row == 3)
    snprintf(note, sizeof(note), "No picture from the printer's camera, 3 tries: %.90s", why);
  backoff = true;
  failedAt = millis();
  return false;
}

bool printerCamGrab(Frame& f, const char*& problem, bool& damaged) {
  damaged = false;
  if (backoff && millis() - failedAt < RETRY_MS) { problem = lastProblem; return false; }
  if (WiFi.status() != WL_CONNECTED) return failWith("Hub is off Wi-Fi", problem);
  if (camOpen && millis() - lastRead > STALE_MS) printerCamStop();
  bool fresh = !camOpen;
  uint32_t t0 = millis();
  if (!firstDone) tLine = tByte = tWhole = 0;
  if (fresh) {
    const char* e = connectCam();
    tLine = millis() - t0;
    if (e) return failWith(e, problem);
  }
  t0 = millis();

  uint8_t head[16];
  const bool began = readExact(head, sizeof(head), FIRST_BYTE_MS);
  tByte = millis() - t0;
  if (!began)
    return failWith(fresh ? "Printer camera sent nothing. Check the access code" : "Printer camera sent no more pictures", problem);
  size_t n = core::printerCamSize(head);
  if (!n) return failWith("Printer camera sent unexpected data", problem);
  if (!frameReserve(f, n)) return failWith("Not enough memory for the picture", problem);
  if (!readExact(f.buf, n, BODY_MS)) {
    static char why[2][140];                         // two, as the page may be reading the last one
    static int k = 0;
    k ^= 1;
    snprintf(why[k], sizeof(why[k]), "Printer camera is slow: %u of %u KB in %u.%u s%s. Is another hub or Bambu Studio watching too?", (unsigned)(readGot / 1024), (unsigned)(n / 1024),
             (unsigned)(readMs / 1000), (unsigned)(readMs / 100 % 10), tls.connected() ? "" : ", connection closed");
    return failWith(why[k], problem);
  }
  lastRead = millis();
  backoff = false;
  if (!core::looksLikeJpeg(f.buf, n)) { damaged = true; problem = "Printer camera sent a damaged picture"; return false; }
  f.len = n;
  if (row >= 3) snprintf(note, sizeof(note), "The printer's camera works again after %d tries", row);
  row = 0;
  if (!firstDone) {
    firstDone = true;
    tWhole = millis() - t0 - tByte;
    auto s = [](uint32_t ms) { return ms / 1000.0f; };
    snprintf(note, sizeof(note), "Picture at %.1f s: Wi-Fi %.1f, heard %.1f, printer %.1f; line %.1f, byte %.1f, body %.1f; failed %d; stack %u",
             s(millis()), s(startWifi), s(startHeard), s(startPrinter), s(tLine), s(tByte), s(tWhole), tries, (unsigned)uxTaskGetStackHighWaterMark(nullptr));
  }
  return true;
}
