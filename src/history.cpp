// Print log on a microSD card, in its own task: a slow or
// missing card never holds up the printer connection or the web pages.
//   /rhizome/jobs.csv             one row per print
//   /rhizome/prints/<start>.csv   a sample every 10 seconds during a print
//   /rhizome/events.csv           everything in "Recent events", kept for good
//   /rhizome/jobs.bak             the log before the last correction
//   /rhizome/filament.json        where the filament counters start
//   /rhizome/current.json         the running print, so a hub restart does not lose it
#include <SD.h>
#include <SPI.h>
#include <sd_diskio.h>
#include "card_core.h"
extern "C" uint8_t ff_disk_initialize(uint8_t drive);   // of the FAT library, whose own header has a DIR that clashes with ours
#include <sys/time.h>
#include "app.h"
#include "history_core.h"

// The slot of the XIAO ESP32S3 Sense, unless platformio.ini sets other pins.
#ifndef HUB_SD_CS
#define HUB_SD_CS 21
#endif
#ifndef HUB_SD_SCK
#define HUB_SD_SCK 7
#endif
#ifndef HUB_SD_MISO
#define HUB_SD_MISO 8
#endif
#ifndef HUB_SD_MOSI
#define HUB_SD_MOSI 9
#endif
static const int PIN_CS = HUB_SD_CS, PIN_SCK = HUB_SD_SCK, PIN_MISO = HUB_SD_MISO, PIN_MOSI = HUB_SD_MOSI;
static const char* DIR = "/rhizome";
static const uint32_t SAMPLE_MS = 10000, WRITE_MS = 60000, EVENT_MS = 5000;
static const char* EVENT_HEAD = "time,type,event\r\n";
static const uint64_t MIN_FREE = 20ULL << 20;

static SemaphoreHandle_t mtx = xSemaphoreCreateMutex();    // job, last, pending events, card figures
static SemaphoreHandle_t card = xSemaphoreCreateMutex();   // the card itself; never taken while holding mtx
static hist::Job job;
static bool mounted = false, full = false;
static uint32_t totalMb = 0, freeMb = 0;
static std::string pendingEvents;
static hist::Undated undated;                              // guarded by mtx, like pendingEvents
static fil::Totals totals;                                 // guarded by mtx
static bool totalsReady = false, totalsDirty = false;
static bool countAgain = false;                            // the card gave a read error; guarded by card

static time_t nowT() { return time(nullptr); }

void historyEvent(const char* text) {
  if (!HUB_SD) return;
  std::string t = hist::localTime(nowT(), clockGet().tzMin), r = hist::Undated::row(t, text);
  Lock l(mtx);
  if (t.empty()) { undated.add(millis(), text); return; }
  if (pendingEvents.size() < 8000) pendingEvents += r;     // no card: keep the oldest, bounded
}

static size_t sizeOf(const char* path) {
  File t = SD.open(path, FILE_READ);
  size_t n = t ? t.size() : 0;
  if (t) t.close();
  return n;
}

static bool append(const char* name, const char* header, const std::string& data) {   // caller holds card
  if (!mounted) return false;
  char path[64];
  snprintf(path, sizeof(path), "%s/%s", DIR, name);
  // Not f.size() after opening: for a file it just created, the core returns leftover memory.
  bool fresh = !SD.exists(path), cut = false, ok = true;
  size_t want = data.size();
  if (!fresh) {
    File t = SD.open(path, FILE_READ);
    ok = (bool)t;
    size_t was = ok ? t.size() : 0;
    fresh = ok && was == 0;
    if (was) { t.seek(was - 1); cut = t.read() != '\n'; }    // edited on a PC, or a row that was cut off
    if (t) t.close();
    want += was + (cut ? 2 : 0);
  }
  if (fresh) want += strlen(header);
  File f = ok ? SD.open(path, FILE_APPEND) : File();
  ok = (bool)f;
  if (ok && cut) ok = f.print("\r\n") == 2;
  if (ok && fresh) ok = f.print(header) == strlen(header);
  if (ok) ok = f.write((const uint8_t*)data.data(), data.size()) == data.size();
  if (f) f.close();
  if (ok) ok = sizeOf(path) == want;                       // the core hides an error when it closes the file
  if (!ok) {
    Serial.println("[sd] write failed, card taken offline");
    SD.end();
    mounted = false;
  }
  return ok;
}

// Gives a log file the current column titles if it has older ones, or none (0.5.0 and 0.7.0
// left them out). New columns are only ever added at the end, so old rows stay valid.
// The original is kept as <name>_old.csv.
static void fixTitles(const char* name, const char* head) { // caller holds card
  char now[48], old[48];
  snprintf(now, sizeof(now), "%s/%s.csv", DIR, name);
  snprintf(old, sizeof(old), "%s/%s_old.csv", DIR, name);
  if (!SD.exists(now)) return;
  File a = SD.open(now, FILE_READ);
  if (!a) return;
  std::string line;
  while (a.available() && line.size() < 4000) { char c = a.read(); line += c; if (c == '\n') break; }
  size_t rest = line.compare(0, 6, head, 6) == 0 ? a.position() : 0;   // has titles: skip them
  a.close();
  if (line.empty() || line == head) return;
  if (SD.exists(old)) SD.remove(old);
  if (!SD.rename(now, old)) return;
  a = SD.open(old, FILE_READ);
  File b = SD.open(now, FILE_WRITE);
  uint8_t* buf = (uint8_t*)malloc(2048);
  bool ok = a && b && buf && b.print(head) == strlen(head);
  if (ok) a.seek(rest);
  while (ok && a.available()) { int n = a.read(buf, 2048); ok = n > 0 && b.write(buf, n) == (size_t)n; }
  free(buf);
  if (a) a.close();
  if (b) b.close();
  if (!ok) { SD.remove(now); SD.rename(old, now); }        // back to how it was
  Serial.printf("[sd] %s.csv: %s\n", name, ok ? "column titles updated" : "could not update the column titles");
}

static char cardWhy[150] = "";                             // why there is no card, for the page; empty: none was looked for yet

// The card couldn't be opened: what is it? Only reads. True: it is FAT, so a slower speed is worth a try. Caller holds card.
static bool cardLook() {
  char t[150] = "";
  bool fat = false;
  uint8_t* s = (uint8_t*)malloc(512);
  const uint8_t d = s ? sdcard_init(PIN_CS, &SPI, 4000000) : 0xFF;
  if (d != 0xFF) {
    ff_disk_initialize(d);
    const sdcard_type_t type = sdcard_type(d);
    if (type == CARD_NONE || type == CARD_UNKNOWN) strcpy(t, "No card answers. The hub works without one. If there is one, push it in all the way, and press the board with the slot on firmly");
    else {
      const unsigned gb10 = (uint64_t)sdcard_num_sectors(d) * 512 / 100000000;
      uint32_t start = 0;
      if (!sd_read_raw(d, s, 0)) snprintf(t, sizeof(t), "The card (%u.%u GB) answers but can't be read. Try another card", gb10 / 10, gb10 % 10);
      else {
        cardfmt::Kind k = cardfmt::first(s, start);
        if (start && sd_read_raw(d, s, start)) k = cardfmt::volume(s);
        fat = k == cardfmt::FAT;
        snprintf(t, sizeof(t), "The card (%u.%u GB) can't be used: %s", gb10 / 10, gb10 % 10, cardfmt::text(k));
      }
    }
    sdcard_uninit(d);
  }
  free(s);
  Serial.printf("[sd] %s\n", t);
  Lock l(mtx);
  strlcpy(cardWhy, t, sizeof(cardWhy));
  return fat;
}

static bool mountCard() {                                  // caller holds card
  if (!HUB_SD) return false;                               // no slot: never touch the pins
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_CS);
  bool ok = SD.begin(PIN_CS, SPI, 20000000, "/sd", 4);
  if (!ok) {
    SD.end();
    if (!cardLook()) return false;
    for (int mhz : {8, 2}) {                               // some cards can't keep up in this simple mode
      ok = SD.begin(PIN_CS, SPI, mhz * 1000000, "/sd", 4);
      if (ok) { Serial.printf("[sd] opened at %d MHz\n", mhz); break; }
      SD.end();
    }
    if (!ok) return false;
  }
  if (SD.cardType() == CARD_NONE) { SD.end(); return false; }
  char p[32];
  SD.mkdir(DIR);
  snprintf(p, sizeof(p), "%s/prints", DIR);
  SD.mkdir(p);
  mounted = true;
  char o[32];                                              // power lost while the log was being replaced
  snprintf(p, sizeof(p), "%s/jobs.csv", DIR);
  snprintf(o, sizeof(o), "%s/jobs.bak", DIR);
  if (!SD.exists(p) && SD.exists(o)) SD.rename(o, p);
  fixTitles("jobs", hist::Job::header());
  fixTitles("events", EVENT_HEAD);
  return true;
}

static void measure() {                                    // caller holds card; slow on large cards
  uint64_t t = SD.totalBytes(), u = SD.usedBytes();
  Lock l(mtx);
  totalMb = t >> 20;
  freeMb = (t - u) >> 20;
  full = t - u < MIN_FREE;
}

static void saveCurrent(const hist::Job& j) {              // caller holds card
  JsonDocument d;
  j.save(d);
  d["at"] = (uint32_t)nowT();
  char p[40];
  snprintf(p, sizeof(p), "%s/current.json", DIR);
  File f = SD.open(p, FILE_WRITE);
  if (!f) return;
  serializeJson(d, f);
  f.close();
}

static bool loadCurrent(hist::Job& j) {                    // caller holds card
  char p[40];
  snprintf(p, sizeof(p), "%s/current.json", DIR);
  if (!SD.exists(p)) return false;
  File f = SD.open(p, FILE_READ);
  JsonDocument d;
  bool ok = f && !deserializeJson(d, f) && j.load(d);
  if (f) f.close();
  if (!ok) return false;
  uint32_t at = d["at"], now = nowT();
  if (hist::clockOk(at) && hist::clockOk(now) && now > at && now - at < 7 * 86400) {
    j.total += (now - at) * 1000;                          // the hub was off for this long
    j.offline += (now - at) * 1000;
  }
  return true;
}

static void removeCurrent() {
  char p[40];
  snprintf(p, sizeof(p), "%s/current.json", DIR);
  SD.remove(p);
}

// Reads jobs.csv line by line. use(row number, titles, line); stops when it returns false. unread: the card gave an
// error, which otherwise looks like the end of the file.
template <class F> static bool eachRow(File& f, uint32_t& rows, bool& unread, F use) {
  uint8_t* b = (uint8_t*)malloc(2048);
  std::string line;
  std::vector<std::string> head;
  int n = 0;
  size_t got = 0;
  bool ok = b != nullptr;
  rows = 0;
  while (ok && (n = f.read(b, 2048)) > 0) {
    got += n;
    for (int i = 0; ok && i < n; i++) {
      line += (char)b[i];
      if (line.size() > 8000) ok = false;
      if (b[i] != '\n') continue;
      if (head.empty()) head = fil::cells(line); else rows++;
      ok = use(rows, head, line);
      line.clear();
    }
  }
  free(b);
  unread = !b || (ok && got != f.size());
  if (unread) return false;
  if (ok && !line.empty() && !head.empty()) ok = use(++rows, head, line += "\r\n");   // the last line was cut off
  return ok;
}

// Adds up the counters from the whole log. If the card can't be read, they stay as they are, and task() tries again.
static bool countFilament() {                              // caller holds card
  countAgain = true;
  char p[40];
  snprintf(p, sizeof(p), "%s/jobs.csv", DIR);
  fil::Totals t;
  { Lock l(mtx); t = totals; }
  uint32_t rows = 0;
  for (int pass = 0; pass < 2; pass++) {                   // again if the log turns out to be a new one
    t.begin();
    bool there = SD.exists(p);
    if (!there && !SD.exists(DIR)) return false;           // the card doesn't answer
    if (there) {
      File f = SD.open(p, FILE_READ);
      bool unread = !f;
      if (f) eachRow(f, rows, unread, [&](uint32_t n, const std::vector<std::string>& head, const std::string& line) {
        if (n) t.addRow(n, head, fil::cells(line));
        return true;
      });
      if (f) f.close();
      if (unread) return false;
    }
    bool shorter = rows < t.rows;
    if (t.finish(rows)) { Lock l(mtx); totalsDirty = true; }
    if (!shorter) break;
  }
  Lock l(mtx);
  totals = t;
  countAgain = false;
  return true;
}

// Corrects the filament in jobs.csv. Writes a new file and only then replaces the old one, kept as jobs.bak.
static const char* editLog(const fil::Edit& e) {           // caller holds card
  char p[40], w[40], o[40];
  snprintf(p, sizeof(p), "%s/jobs.csv", DIR);
  snprintf(w, sizeof(w), "%s/jobs.new", DIR);
  snprintf(o, sizeof(o), "%s/jobs.bak", DIR);
  File a = SD.exists(p) ? SD.open(p, FILE_READ) : File();
  if (!a) return "Nothing logged yet";
  File b = SD.open(w, FILE_WRITE);
  if (!b) { a.close(); return "Could not write to the card"; }
  fil::Totals t;
  { Lock l(mtx); t = totals; }
  uint32_t rows, hits = 0;
  std::string out;
  size_t size = 0;
  bool unread;
  bool ok = eachRow(a, rows, unread, [&](uint32_t n, const std::vector<std::string>& head, const std::string& line) {
    std::string x = n ? t.apply(e, n, head, line) : "";
    if (!x.empty()) hits++;
    out += x.empty() ? line : x;
    if (out.size() < 4096) return true;
    bool good = b.write((const uint8_t*)out.data(), out.size()) == out.size();
    size += out.size();
    out.clear();
    return good;
  });
  if (ok && !out.empty()) ok = b.write((const uint8_t*)out.data(), out.size()) == out.size();
  size += out.size();
  a.close();
  b.close();
  ok = ok && sizeOf(w) == size;
  const bool every = e.end.empty() && e.name.empty();
  if (ok && !hits && every) {                              // a spool without prints yet: only its start weight
    bool moved;
    {
      Lock l(mtx);
      moved = totals.startGrams(e.from) > 0;
      if (moved) { totals.moveStart(e.from, e.to); if (e.link) totals.relink(e.from, e.to); totalsDirty = true; }
    }
    if (moved) { SD.remove(w); return nullptr; }
  }
  if (!ok || !hits) { SD.remove(w); return ok ? "That print isn't in the log any more" : unread ? "Could not read the card" : "Could not write to the card"; }
  if (SD.exists(o)) SD.remove(o);
  if (!SD.rename(p, o)) { SD.remove(w); return "Could not write to the card"; }
  if (!SD.rename(w, p)) { SD.rename(o, p); return "Could not write to the card"; }
  if (every) {
    Lock l(mtx);
    totals.moveStart(e.from, e.to, e.whole);
    if (e.link) { totals.relink(e.from, e.to); if (!totals.reel(totals.onReel) && totals.reel(e.to)) totals.putOn(e.to); }   // "for the next prints too"
    totalsDirty = true;
  }
  countFilament();
  return nullptr;
}

static void loadFilament() {                               // caller holds card
  char p[40], o[40];
  snprintf(p, sizeof(p), "%s/filament.json", DIR);
  snprintf(o, sizeof(o), "%s/filament.old", DIR);
  fil::Totals t;
  for (const char* n : {p, o}) {
    if (!SD.exists(n)) continue;
    File f = SD.open(n, FILE_READ);
    JsonDocument d;
    bool ok = f && !deserializeJson(d, f) && t.load(d);
    if (f) f.close();
    if (ok) break;
  }
  { Lock l(mtx); totals = t; totalsDirty = false; }
  if (!countFilament()) return;
  Lock l(mtx);
  totalsReady = true;
}

static void saveFilament() {                               // caller holds card; the old file stays until the new one is there
  JsonDocument d;
  { Lock l(mtx); totals.save(d); totalsDirty = false; }
  char p[40], o[40], w[40];
  snprintf(p, sizeof(p), "%s/filament.json", DIR);
  snprintf(o, sizeof(o), "%s/filament.old", DIR);
  snprintf(w, sizeof(w), "%s/filament.new", DIR);
  File f = SD.open(w, FILE_WRITE);
  bool ok = f && serializeJson(d, f) == measureJson(d);
  if (f) f.close();
  ok = ok && sizeOf(w) == measureJson(d);
  if (ok) {
    if (SD.exists(p)) { SD.remove(o); SD.rename(p, o); }
    ok = SD.rename(w, p);
  }
  if (!ok) { Lock l(mtx); totalsDirty = true; }
}

static std::string spoolText(const fil::Spool& s) {
  return std::string(s.type[0] ? s.type : "not recorded") + (s.color[0] ? std::string(" #") + s.color : "");
}

static std::string gramsText(float g) { char b[24]; snprintf(b, sizeof(b), "%.6g g", fil::oneDecimal(g)); return b; }

const char* historyFilamentStart(const fil::Spool& which, float grams, float size) {
  {
    Lock c(card);
    Lock l(mtx);
    if (!mounted || !totalsReady) return "No microSD card";
    if (!totals.setStart(which, grams, size)) return "That start weight can't be saved";
    if (!totals.seed) totals.seed = 1 + esp_random() % 2047;
    if (grams > 0 && !totals.reel(which)) totals.setReel(which, ++totals.lastReel);   // a reel already in use gets its word too
    totalsDirty = true;
  }
  printerNote(("Start weight, " + spoolText(which) + ": " + (grams > 0 ? gramsText(grams) : "removed")).c_str());
  return nullptr;
}

const char* historyFilamentReset(const fil::Spool* which, float startGrams, float size) {
  {
    Lock c(card);
    Lock l(mtx);
    if (!mounted || !totalsReady) return "No microSD card";
    if (!totals.seed) totals.seed = 1 + esp_random() % 2047;
    if (!which) totals.resetAll();
    else if (!totals.reset(*which)) return "That filament isn't in the list any more";
    if (which && startGrams > 0) totals.setStart(*which, startGrams, size);
    totalsDirty = true;
  }
  printerNote(which ? ("Filament counter set to zero: " + spoolText(*which) + (startGrams > 0 ? ", " + gramsText(startGrams) + " on the spool" : "")).c_str() : "Filament counters set to zero");
  return nullptr;
}

const char* historyFilamentLoad(const fil::Spool& reported, const fil::Spool& real) {
  {
    Lock c(card);
    Lock l(mtx);
    if (!mounted || !totalsReady) return "No microSD card";
    totals.link(reported, real);
    totals.putOn(real);
    totalsDirty = true;
  }
  printerNote(("Filament on the printer: " + spoolText(real) + ", reported as " + spoolText(reported)).c_str());
  return nullptr;
}

const char* historyFilamentNew(const fil::Spool& reported, const fil::Spool& real, float grams, float size, bool keep) {
  if (printerActive()) return "A print is running. Start the new reel when it is done";
  uint32_t n;
  std::string word;
  {
    Lock c(card);
    Lock l(mtx);
    if (!mounted || !totalsReady) return "No microSD card";
    if (job.active || countAgain) return "The last print isn't in the log yet. Try again in a few seconds";
    if (!totals.seed) totals.seed = 1 + esp_random() % 2047;
    n = totals.newReel(reported, real, grams, size, keep);
    if (!n) return keep ? "That reel can't be saved. The shelf holds 24: remove one that is empty" : "That reel can't be saved";
    word = fil::reelWord(n, totals.seed);
    totalsDirty = true;
  }
  printerNote(("New reel \"" + word + "\": " + spoolText(real) + (grams > 0 ? ", " + gramsText(grams) : "")).c_str());
  return nullptr;
}

const char* historyReelPick(const fil::Spool& reported, uint32_t id) {
  const bool printing = printerActive();
  std::string word;
  {
    Lock c(card);
    Lock l(mtx);
    if (!mounted || !totalsReady) return "No microSD card";
    if (!totals.reelInUse(id)) {                       // from the shelf: that changes the counters
      if (printing) return "A print is running. Put a reel from the shelf on when it is done";
      if (job.active || countAgain) return "The last print isn't in the log yet. Try again in a few seconds";
    }
    if (!totals.pick(reported, id)) return "That reel isn't in the list any more";
    word = fil::reelWord(id, totals.seed);
    totalsDirty = true;
  }
  printerNote(("Reel on the printer: \"" + word + "\"").c_str());
  return nullptr;
}

const char* historyReelRemove(uint32_t id) {
  std::string word;
  {
    Lock c(card);
    Lock l(mtx);
    if (!mounted || !totalsReady) return "No microSD card";
    word = fil::reelWord(id, totals.seed);
    if (!totals.removeReel(id)) return "That reel isn't on the shelf any more";
    totalsDirty = true;
  }
  printerNote(("Reel removed from the shelf: \"" + word + "\"").c_str());
  return nullptr;
}

const char* historyFilamentEdit(const fil::Edit& e) {
  {
    Lock c(card);
    { Lock l(mtx); if (!mounted || !totalsReady) return "No microSD card"; if (full) return "The card is almost full"; }
    if (const char* p = editLog(e)) return p;
  }
  printerNote(("Filament corrected, " + (e.name.empty() && e.end.empty() ? std::string("all counted prints") : e.name.empty() ? e.end : fil::whole(e.name.substr(0, 60))) + ": " + spoolText(e.from) + " to " + spoolText(e.to)).c_str());
  return nullptr;
}

static void newId(hist::Job& j) {
  std::string t = hist::localTime(nowT(), clockGet().tzMin, "%Y%m%d_%H%M%S");
  if (t.empty()) snprintf(j.id, sizeof(j.id), "nodate_%08x", (unsigned)esp_random());
  else snprintf(j.id, sizeof(j.id), "%s", t.c_str());
}

static volatile bool formatWanted = false, formatting = false;
static volatile bool restored = false;                     // the hub knows by now if a print was running at its start
static const char* volatile formatText = "";

// Erases the card and gives it the one format the hub needs: FAT32 with an MBR partition table. Caller holds card.
static bool formatCard() {
  if (mounted) SD.end();
  {
    Lock l(mtx);
    mounted = full = totalsReady = totalsDirty = false;
    totals = fil::Totals();                                // the counts were on the card
    cardWhy[0] = 0;
  }
  countAgain = false;
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_CS);
  uint8_t* s = (uint8_t*)malloc(512);
  bool ok = false;
  for (int mhz : {20, 4}) {                                // some cards can't keep up in this simple mode
    const uint8_t d = s && !ok ? sdcard_init(PIN_CS, &SPI, mhz * 1000000) : 0xFF;
    if (d == 0xFF) break;
    ff_disk_initialize(d);
    const sdcard_type_t type = sdcard_type(d);
    const uint32_t n = sdcard_num_sectors(d);
    if (type != CARD_NONE && type != CARD_UNKNOWN && n >= cardfmt::PART_LEAST) {
      // First nothing is left of an old format. A GPT table has a copy at the end.
      memset(s, 0, 512);
      ok = sd_write_raw(d, s, 0) && sd_write_raw(d, s, 1) && sd_write_raw(d, s, n - 1);
      ok = ok && cardfmt::partition(s, n, esp_random()) && sd_write_raw(d, s, 0) && cardMakeFat(d, n);
    }
    sdcard_uninit(d);
  }
  free(s);
  return ok && mountCard();
}

const char* historyFormat() {
  if (!HUB_SD) return "This board has no card slot";
  if (!restored) return "The hub has just started. Try again in half a minute";
  if (printerActive()) return "Not while a print is running";
  Lock l(mtx);
  if (job.active) return "The last print isn't in the log yet. Try again in a few seconds";
  if (formatting) return "The card is being formatted already";
  formatText = "";
  formatting = formatWanted = true;
  return nullptr;
}

static void task(void*) {
  std::string samples, jobRows;
  uint32_t last = millis(), lastSample = 0, lastWrite = 0, lastEvent = 0, lastMount = 0, lastMeasure = 0, lastTotals = 0, lastCount = 0;
  int mountTries = 0;
  bool hadCard = false;
  bool unsaved = false;                  // unsaved: a finished print still has samples to write
  const uint32_t boot = millis();
  for (;;) {
    delay(1000);
    uint32_t now = millis(), dt = now - last;
    last = now;
    if (dt > 30000) dt = 30000;

    if (formatWanted) {
      formatWanted = false;
      bool ok = false;
      if (!printerActive()) { Lock c(card); ok = formatCard(); if (ok) { measure(); loadFilament(); } }
      lastMount = lastMeasure = millis();
      mountTries = 1;
      formatText = ok ? "The card is formatted and in use" : "The card couldn't be formatted. Push it in all the way and try again, or use another card";
      historyEvent(ok ? "microSD card formatted" : "The microSD card couldn't be formatted");
      formatting = false;
    }

    // Mount: a few quick tries, then every 5 minutes.
    if (HUB_SD && !mounted && (mountTries == 0 || now - lastMount > (mountTries < 3 ? 20000u : 300000u))) {
      bool ok;
      { Lock c(card); ok = mountCard(); if (ok) { measure(); loadFilament(); } }
      lastMount = lastMeasure = millis();
      mountTries = ok ? 1 : mountTries + 1;
      if (ok) Serial.printf("[sd] card ready, %u MB free\n", (unsigned)freeMb);
      else if (mountTries == 1) Serial.println("[sd] no card found; prints are not logged");
    }
    if (mounted && now - lastMeasure > 600000) { Lock c(card); measure(); lastMeasure = millis(); }

    // No slot, or no card since the start: don't collect up to 60 KB of samples that nobody will save.
    hadCard |= mounted;
    const bool keep = HUB_SD && (hadCard || mountTries < 3);
    if (!keep && !samples.empty()) std::string().swap(samples);

    hist::Metrics m;
    printerMetrics(m);
    // Pick up the print that was running before a restart, before looking at the new data.
    // Give the clock a moment first, so the time the hub was off can be added.
    if (!restored) {
      if (!mounted ? now - boot < 25000 : !hist::clockOk(nowT()) && now - boot < 15000) continue;
      restored = true;
      hist::Job j;
      bool ok = false;
      if (mounted) { Lock c(card); ok = loadCurrent(j); }
      if (ok) { Lock l(mtx); job = j; }
    }

    hist::Job::Event ev;
    hist::Job copy;
    {
      Lock l(mtx);
      if (m.online && m.state[0]) totals.single = m.single;
      ev = job.tick(m, dt);
      if (ev == hist::Job::STARTED) newId(job);
      uint32_t est;
      float g, mt;
      if (job.active && ev != hist::Job::STARTED && !job.estimateS && printFileInfo(job.name, est, g, mt)) { job.estimateS = est; job.grams = g; job.metres = mt; }
      copy = job;
      if (ev == hist::Job::ENDED && totalsReady) copy.mix = totals.real(job.mix);   // logged as what it really was
    }
    printFileTick(m, copy.active, ev == hist::Job::STARTED);
    int tz = clockGet().tzMin;
    if (ev == hist::Job::STARTED) { samples.clear(); unsaved = false; lastSample = now - SAMPLE_MS; lastWrite = now; }
    if (keep && copy.active && now - lastSample >= SAMPLE_MS) {
      lastSample = now;
      if (samples.size() < 60000) samples += hist::sampleRow(m, copy.total / 1000, nowT(), tz);
    }
    bool ended = ev == hist::Job::ENDED;
    if (ended) unsaved = true;
    if (HUB_SD && ended && jobRows.size() < 8000) jobRows += copy.row(nowT(), tz);

    if (!mounted) continue;
    bool isFull;
    { Lock l(mtx); isFull = full; }
    if (now - lastEvent > EVENT_MS || ended) {
      lastEvent = now;
      std::string e;
      { Lock l(mtx); e = undated.take(millis(), nowT(), tz, now - boot > 120000); e += pendingEvents; pendingEvents.clear(); }
      if (!e.empty()) {
        Lock c(card);
        if (!append("events.csv", EVENT_HEAD, e)) { Lock l(mtx); pendingEvents = e + pendingEvents; }
      }
    }
    if ((copy.active && now - lastWrite > WRITE_MS) || unsaved) {
      lastWrite = now;
      char name[48];
      snprintf(name, sizeof(name), "prints/%s.csv", copy.id);
      Lock c(card);
      if (isFull || append(name, hist::sampleHeader(), samples)) { samples.clear(); unsaved = false; }
      if (mounted && copy.active) saveCurrent(copy);
    }
    if (!jobRows.empty()) {                                // also retried after a card problem
      Lock c(card);
      if (append("jobs.csv", hist::Job::header(), jobRows)) { jobRows.clear(); removeCurrent(); countFilament(); }
    }
    if (mounted && now - lastCount > 30000) {
      lastCount = now;
      Lock c(card);
      if (countAgain && countFilament()) { Lock l(mtx); totalsReady = true; }
    }
    bool dirty;
    { Lock l(mtx); dirty = totalsDirty && totalsReady; }
    if (dirty && mounted && now - lastTotals > 5000) { lastTotals = now; Lock c(card); saveFilament(); }
  }
}

void historyBegin() { xTaskCreatePinnedToCore(task, "history", 10240, nullptr, 1, nullptr, 1); }

static void stat(JsonObject o, const char* k, const hist::Stat& s) {
  if (!s.ms) return;
  JsonArray a = o[k].to<JsonArray>();
  a.add(core::round1(s.mn)); a.add(core::round1(s.avg())); a.add(core::round1(s.mx));
}

void historyStatus(JsonObject o) {
  Lock l(mtx);
  o["slot"] = (bool)HUB_SD;
  o["card"] = mounted;
  if (!mounted && *cardWhy) o["card_why"] = cardWhy;
  if (formatting) o["formatting"] = true;
  if (*formatText) { o["format"] = formatText; }
  o["full"] = mounted && full;
  o["total_mb"] = mounted ? totalMb : 0;
  o["free_mb"] = mounted ? freeMb : 0;
  o["clock"] = hist::clockOk(nowT());
  if (mounted && totalsReady) totals.status(o);
  if (!job.active) return;
  JsonObject j = o["current"].to<JsonObject>();
  j["name"] = job.name;
  j["partial"] = job.partial;
  j["duration_s"] = job.total / 1000;
  j["printing_s"] = job.printing / 1000;
  if (job.estimateS) j["estimate_s"] = job.estimateS;
  if (job.grams > 0) j["grams"] = fil::oneDecimal(job.grams);
  const fil::Mix mix = totals.real(job.mix);
  for (int i = 0; i < mix.n; i++) {
    JsonObject x = j["spools"].add<JsonObject>();
    x["type"] = fil::copy(mix.spool[i].type); x["color"] = fil::copy(mix.spool[i].color);
  }
  j["pauses"] = job.pauses;
  j["errors"] = job.errors;
  stat(j, "nozzle", job.nozzle);
  stat(j, "bed", job.bed);
  stat(j, "fan_part", job.fan[0]);
}

// tail > 0 sends only the last lines (after the header), for the page's table.
int historySend(const char* name, size_t tail, bool (*out)(void*, const char*, size_t), void* ctx) {
  if (!hist::logSafeName(name)) return 400;
  char path[64];
  snprintf(path, sizeof(path), "%s/%s", DIR, name);
  Lock c(card);
  if (!mounted) return 503;
  if (!SD.exists(path)) return 404;
  File f = SD.open(path, FILE_READ);
  if (!f) return 404;
  char* b = (char*)malloc(4096);
  if (!b) { f.close(); return 503; }
  bool ok = true;
  if (tail && f.size() > tail + 2048) {
    int n = f.readBytesUntil('\n', b, 4095);               // header line
    b[n++] = '\n';
    ok = out(ctx, b, n);
    f.seek(f.size() - tail);
    while (f.available() && f.read() != '\n') {}
  }
  while (ok && f.available()) {
    int n = f.read((uint8_t*)b, 4096);
    if (n <= 0) break;
    ok = out(ctx, b, n);
  }
  free(b);
  f.close();
  return ok ? 200 : -1;
}

// ---------- Clock ----------
void clockApply() {
  ClockSettings c = clockGet();
  if (c.ntp) configTime(0, 0, "pool.ntp.org");             // UTC; the offset is added when formatting
}

void clockFromBrowser(uint32_t epoch, int tzMin) {
  ClockSettings c = clockGet();
  if (tzMin >= -840 && tzMin <= 840 && c.tzMin != tzMin) { c.tzMin = tzMin; clockSave(c); }
  if (!hist::clockOk(nowT()) && hist::clockOk(epoch)) {
    timeval t = {(time_t)epoch, 0};
    settimeofday(&t, nullptr);
  }
}
