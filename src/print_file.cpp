// Preview picture, filament weight and slicer estimate of the running print, read once from the
// first part of its file on the printer. Runs in a short-lived task; cameras pause meanwhile,
// because a download needs the memory of two more encrypted connections.
#include <esp_idf_version.h>
#if ESP_IDF_VERSION_MAJOR >= 5
#include <miniz.h>
#else
#include <rom/miniz.h>
#endif
#include "app.h"
#include "ftp_head.h"
#include "history_core.h"
#include "print_file_core.h"
#include "cam_stream.h"

static const size_t CAP = pf::HEAD_CAP, MAX_PNG = 100 * 1024, WORK = 8192;
static const uint32_t START_DELAY = 20000, RETRY_MS = 120000, LIMIT_MS = 30000;
static const uint32_t NEED_FREE = 110000, NEED_BLOCK = 50000;
static const int TRIES = 3;

static SemaphoreHandle_t mtx = xSemaphoreCreateMutex();
static struct {
  char job[128] = "", file[96] = "";
  bool ok = false;
  pf::Info info;
  uint8_t* png[2] = {nullptr, nullptr};              // from the side, from above
  size_t pngLen[2] = {0, 0};
  uint32_t seq = 0;                                  // names the picture for the browser, which keeps it for an hour
  const char* error = "";
} cur;
static volatile bool running = false;
static bool stale = false;                           // a new print started, perhaps with the same name; guarded by mtx
static int tries = 0;
static uint32_t nextAt = 0;

static size_t unpack(const uint8_t* in, size_t n, uint8_t* out, size_t cap) {
  tinfl_decompressor* d = (tinfl_decompressor*)heap_caps_malloc(sizeof(tinfl_decompressor), MALLOC_CAP_SPIRAM);
  if (!d) return 0;
  tinfl_init(d);
  size_t il = n, ol = cap;
  tinfl_decompress(d, in, &il, out, out, &ol, TINFL_FLAG_HAS_MORE_INPUT | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
  free(d);
  return ol;
}

struct Work {
  char job[128], file[96];
  uint8_t* buf = nullptr;
  char* text = nullptr;
  pf::Found found;
};

static const char* fetch(Work& w) {
  Settings s = settingsGet();
  if (!s.printerReady() || !s.hasPin || !printerOnline()) return "Waiting for the printer connection";
  if (ESP.getFreeHeap() < NEED_FREE || heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < NEED_BLOCK)
    return "Not enough free memory to read the print file";
  w.buf = (uint8_t*)heap_caps_malloc(CAP, MALLOC_CAP_SPIRAM);
  w.text = (char*)heap_caps_malloc(WORK, MALLOC_CAP_SPIRAM);
  if (!w.buf || !w.text) return "Not enough free memory to read the print file";
  FtpHead h = {s.ip, 990, s.code, s.pin, []() -> uint32_t { return millis(); }, LIMIT_MS,
    [](void* c, int i, char* out, size_t n) { Work* w = (Work*)c; return pf::candidate(i, w->file, w->job, out, n); },
    [](void* c, size_t have, bool whole) { Work* w = (Work*)c; return pf::scan(w->buf, have, whole, unpack, w->text, WORK, w->found, pf::plateIn(w->file)); },
    &w};
  if (const char* e = ftpReadHead(h, w.buf, CAP)) return e;
  return w.found.gcode || w.found.pngLen ? nullptr : "The print file has no preview or slicer data";
}

static void task(void*) {
  Work* w = new Work;
  { Lock l(mtx); strlcpy(w->job, cur.job, sizeof(w->job)); strlcpy(w->file, cur.file, sizeof(w->file)); }
  const char* e = camHold(true) ? fetch(*w) : "The cameras are still busy";
  uint32_t low = ESP.getMinFreeHeap();
  camHold(false);
  char note[120];
  {
    Lock l(mtx);
    if (stale || strcmp(w->job, cur.job)) e = "Another print started";
    else {
      cur.ok = !e;
      cur.error = e ? e : "";
      if (!e) {
        cur.info = w->found.info;
        for (int i = 0; i < 2; i++) {
          size_t at = i ? w->found.top : w->found.png, len = i ? w->found.topLen : w->found.pngLen;
          uint8_t* p = len && len <= MAX_PNG ? (uint8_t*)heap_caps_malloc(len, MALLOC_CAP_SPIRAM) : nullptr;
          if (p) { memcpy(p, w->buf + at, len); free(cur.png[i]); cur.png[i] = p; cur.pngLen[i] = len; }
        }
        cur.seq++;
      }
    }
  }
  if (!e) snprintf(note, sizeof(note), "Print file read: %.1f g, estimate %u min", w->found.info.grams, (unsigned)(w->found.info.estimateS / 60));
  else snprintf(note, sizeof(note), "Print file not read: %s", e);
  Serial.printf("[file] %s (lowest free memory %u KB)\n", note, (unsigned)(low / 1024));
  if (!e || tries >= TRIES) historyEvent(note);
  free(w->buf);
  free(w->text);
  delete w;
  nextAt = millis() + RETRY_MS;
  running = false;
  vTaskDelete(nullptr);
}

void printFileTick(const hist::Metrics& m, bool active, bool started) {
  if (started) { Lock l(mtx); stale = true; }        // also if the name isn't there yet
  if (!active || !m.online || !m.name[0]) return;
  {
    Lock l(mtx);
    if (stale || strcmp(cur.job, m.name)) {
      if (running) return;                           // finish the old one first
      stale = false;
      strlcpy(cur.job, m.name, sizeof(cur.job));
      cur.ok = false;
      cur.error = "";
      cur.info = pf::Info();
      for (int i = 0; i < 2; i++) { free(cur.png[i]); cur.png[i] = nullptr; cur.pngLen[i] = 0; }
      // Not from 1 after every restart: the browser would show the picture it kept from before.
      if (!cur.seq) cur.seq = 1 + esp_random() % 1000000000;
      cur.seq++;
      tries = 0;
      nextAt = millis() + START_DELAY;               // the printer reads the file itself first
    }
    strlcpy(cur.file, m.file, sizeof(cur.file));
    if (cur.ok) return;
  }
  if (!filesGet() || running || tries >= TRIES || (int32_t)(millis() - nextAt) < 0) return;
  running = true;
  tries++;
  if (xTaskCreate(task, "printfile", 10240, nullptr, 1, nullptr) != pdPASS) { running = false; nextAt = millis() + RETRY_MS; }
}

bool printFileInfo(const char* job, uint32_t& estimateS, float& grams, float& metres) {
  Lock l(mtx);
  if (stale || !cur.ok || strcmp(job, cur.job)) return false;
  estimateS = cur.info.estimateS;
  grams = cur.info.grams;
  metres = cur.info.metres;
  return true;
}

void printFileStatus(JsonObject o) {
  Lock l(mtx);
  o["job"] = cur.job;
  o["reading"] = (bool)running;
  if (cur.error[0]) o["error"] = cur.error;
  if (cur.pngLen[0]) o["preview"] = cur.seq;
  if (cur.pngLen[1]) o["top"] = true;
  if (!cur.ok) return;
  if (cur.info.estimateS) o["estimate_s"] = cur.info.estimateS;
  if (cur.info.grams > 0) o["grams"] = fil::oneDecimal(cur.info.grams);
  if (cur.info.metres > 0) o["metres"] = core::round1(cur.info.metres);
}

uint8_t* printFilePreview(size_t& n, bool top) {
  Lock l(mtx);
  n = cur.pngLen[top];
  uint8_t* p = n ? (uint8_t*)heap_caps_malloc(n, MALLOC_CAP_SPIRAM) : nullptr;
  if (p) memcpy(p, cur.png[top], n);
  return p;
}
