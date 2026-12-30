// The print log and the print file, unchanged, against a card in memory: power cuts, read and write errors, changes
// from the page in the middle of a count.
#define ARDUINO_XIAO_ESP32S3
#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
uint32_t fakeMs = 0;
static time_t fakeEpoch = 1798000000;
FakeSerial Serial;
FakeEsp ESP;
FakeSpi SPI;
Card sdCard;
FakeSd SD;
#include <sd_diskio.h>
RawCard rawCard;
uint8_t sdcard_init(uint8_t, SPIClass*, int) { rawCard.inits++; return 0; }
sdcard_type_t sdcard_type(uint8_t) { return rawCard.sectors ? 1 : 0; }
std::vector<std::function<void()>> fakeTasks;
#include <sys/time.h>
#include <ArduinoJson.h>
#define time(x) (fakeEpoch + fakeMs / 1000)
#include "../../src/history.cpp"
#define mtx pf_mtx
#define task pf_task
#define WORK PF_WORK
#include "../../src/print_file.cpp"
#undef mtx
#undef task
#undef WORK
#include <iostream>
#include <fstream>
#include <sstream>

static hist::Metrics M;
static int fatMade = 0; static bool fatWorks = true;
bool cardMakeFat(uint8_t, uint32_t) { fatMade++; return fatWorks; }
bool printerActive() { return !strcmp(M.state, "RUNNING"); }
void printerMetrics(hist::Metrics& m) { m = M; }
bool printerOnline() { return true; }
void printerNote(const char* t) { historyEvent(t); }
ClockSettings clockGet() { return ClockSettings{true, 0}; }
void clockSave(const ClockSettings&) {}
bool filesGet() { return true; }
bool camHold(bool) { return true; }
Settings settingsGet() { Settings s; memset(&s, 0, sizeof(s)); strcpy(s.ip, "1"); strcpy(s.serial, "1"); strcpy(s.code, "1"); s.hasPin = true; return s; }
static std::string ftpFile, ftpPath;
const char* ftpReadHead(const FtpHead& h, uint8_t* b, size_t cap) {
  char p[220];
  for (int i = 0; h.path(h.ctx, i, p, sizeof(p)); i++) if (p[0]) { ftpPath = p; break; }
  size_t n = std::min(cap, ftpFile.size());
  memcpy(b, ftpFile.data(), n);
  h.enough(h.ctx, n, true);
  return nullptr;
}
static std::function<void()> everyTick;
static uint32_t until = 0;
void onDelay() {
  auto t = fakeTasks;
  fakeTasks.clear();
  for (auto& x : t) x();
  if (everyTick) everyTick();
  if (fakeMs >= until) throw Stop();
}

static int ok = 0, bad = 0;
#define CHECK(x) do { if (x) ok++; else { bad++; std::cout << "FAILED line " << __LINE__ << ": " #x "\n"; } } while (0)

using std::string;
using fil::Spool;
static const char *JOBS = "/rhizome/jobs.csv", *BAK = "/rhizome/jobs.bak", *FIL = "/rhizome/filament.json";
static Spool sp(const char* t, const char* c) { Spool s; fil::set(s, t, c); return s; }
static const Spool WHITE = sp("PLA", "FFFFFF"), GREY = sp("PLA", "808080");
static string row(const char* name, const Spool& s, float g, int i) {
  hist::Job a;
  a.grams = g; a.printing = 9000; strcpy(a.result, "finished"); strcpy(a.name, name); a.mix.add(s, 1000);
  return a.row(1798000000 + i * 3600, 0);
}
static string log(int n) { string s = hist::Job::header(); for (int i = 0; i < n; i++) s += row(("p" + std::to_string(i)).c_str(), WHITE, 10, i); return s; }
static int rows(const char* f) { string& s = sdCard.f[f]; return std::count(s.begin(), s.end(), '\n') - 1; }
static void unlock() { *::mtx = 0; *card = 0; }
static void boot() {                                 // the hub starts with this card in it
  unlock();
  mounted = totalsReady = totalsDirty = false;
  totals = fil::Totals();
  job = hist::Job();
  Lock c(card);
  if (mountCard()) { measure(); loadFilament(); }
}
static void fresh(const string& jobs = "") {
  unlock();
  sdCard = Card();
  SD.used = 0;
  full = false;
  pendingEvents.clear();
  everyTick = nullptr;
  if (!jobs.empty()) sdCard.f[JOBS] = jobs;
  boot();
}
static void count() { Lock c(card); countFilament(); }
static void save() { Lock c(card); saveFilament(); }
static double used(const Spool& s) { for (auto& t : totals.shown()) if (t.spool == s) return t.grams; return -1; }
static void go(uint32_t seconds) { until = fakeMs + seconds * 1000; try { task(nullptr); } catch (Stop&) {} catch (PowerLoss&) {} unlock(); }
static const char* edit(const Spool& from, const Spool& to, const char* end = "", const char* name = "") {
  fil::Edit e; e.from = from; e.to = to; e.end = end; e.name = name; return historyFilamentEdit(e);
}
static std::vector<std::vector<string>> table() {
  std::vector<std::vector<string>> o; std::istringstream is(sdCard.f[JOBS]); string l;
  while (std::getline(is, l)) o.push_back(fil::cells(l));
  return o;
}
static string slurp(const char* p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }

int main(int, char** v) {
  fakeMs = 5000;
  // Formatting: the partition table, nothing left of an old GPT table, and what happens with a card that fails.
  for (uint32_t n : {131072u, 3862528u, 15622144u, 60440576u, 249995264u, 4000000000u}) {
    uint8_t s[512]; uint32_t start = 0;
    CHECK(cardfmt::partition(s, n, 0x12345678));
    auto u = [&](int o) { return s[o] | s[o + 1] << 8 | s[o + 2] << 16 | (uint32_t)s[o + 3] << 24; };
    CHECK(cardfmt::first(s, start) == cardfmt::OTHER && start == 8192 && u(440) == 0x12345678 && s[450] == 0x0C && s[446] == 0);
    CHECK(u(454) == 8192 && u(458) % 2048 == 0 && u(454) + u(458) + 2048 <= n && u(454) + u(458) + 4096 > n);
    for (int i = 462; i < 510; i++) CHECK(s[i] == 0);
    CHECK(s[447] == 130 && s[448] == 3 && s[449] == 0);          // sector 8192 with 255 heads and 63 sectors
    if (n > 1024u * 255 * 63 + 4096) CHECK(s[451] == 0xFE && s[452] == 0xFF && s[453] == 0xFF);
    CHECK(cardfmt::partition(s, n, 0) && u(440) == 1);
  }
  { uint8_t s[512]; CHECK(!cardfmt::partition(s, 131071, 1) && !cardfmt::partition(s, 0, 1)); }
  {
    fresh(); rawCard = RawCard(); rawCard.sectors = 60440576; fatMade = 0;
    for (uint32_t k : {0u, 1u, 60440575u}) rawCard.s[k] = string(512, 'x');
    { Lock c(card); CHECK(formatCard()); }
    CHECK(mounted && fatMade == 1 && rawCard.inits == 1 && rawCard.s.size() == 3);
    CHECK(rawCard.s[1] == string(512, '\0') && rawCard.s[60440575] == string(512, '\0') && (uint8_t)rawCard.s[0][510] == 0x55);
    for (int k = 0; k < 4; k++) {                                // one write fails: the second, slower try does it all again
      fresh(); rawCard = RawCard(); rawCard.sectors = 60440576; rawCard.failAt = k; fatMade = 0;
      { Lock c(card); CHECK(formatCard()); }
      CHECK(rawCard.inits == 2 && fatMade == 1 && mounted);
    }
    fresh(); rawCard = RawCard(); rawCard.sectors = 60440576; fatWorks = false; fatMade = 0;
    { Lock c(card); CHECK(!formatCard()); }
    CHECK(!mounted && fatMade == 2); fatWorks = true;
    for (uint32_t n : {0u, 100000u}) { fresh(); rawCard = RawCard(); rawCard.sectors = n; fatMade = 0; { Lock c(card); CHECK(!formatCard()); } CHECK(!mounted && !fatMade && rawCard.s.empty()); }
    fresh();
  }
  // Power lost at any step of a correction: no row is ever lost.
  for (int k = 0;; k++) {
    fresh(log(50)); sdCard.ops = 0; sdCard.dieAt = k;
    bool died = false;
    try { edit(WHITE, GREY); } catch (PowerLoss&) { died = true; }
    sdCard.dead = false; sdCard.dieAt = -1;
    if (!died) break;
    boot(); CHECK(rows(JOBS) == 50);
  }
  // Power lost at any step of saving the counters: the old or the new ones are there.
  for (int k = 0;; k++) {
    fresh(log(5)); CHECK(!historyFilamentReset(&WHITE, 500, 1000)); save(); CHECK(!historyFilamentStart(WHITE, 900, 1000)); sdCard.ops = 0; sdCard.dieAt = k;
    bool died = false;
    try { save(); } catch (PowerLoss&) { died = true; }
    sdCard.dead = false; sdCard.dieAt = -1;
    if (!died) break;
    boot(); double g = totals.startGrams(WHITE); CHECK(g == 500 || g == 900);
  }
  // The card is out while a print ends, and comes back.
  fresh();
  { uint32_t t0 = fakeMs; M.online = true; strcpy(M.name, "Owl"); strcpy(M.state, "IDLE"); fil::set(M.spool, "PLA", "FFFFFF");
    everyTick = [=] { int s = (fakeMs - t0) / 1000;
      if (s == 20) { strcpy(M.state, "RUNNING"); M.layer = 1; M.progress = 5; }
      if (s == 300) sdCard.present = false;
      if (s == 500) { strcpy(M.state, "FINISH"); M.progress = 100; }
      if (s == 600) sdCard.present = true; }; }
  go(1500); CHECK(rows(JOBS) == 1);
  // The same name, sliced again: the second row has the new weight.
  string first = slurp(v[1]), again = slurp(v[2]); CHECK(first.size() > 100000 && again.size() > 100000);
  fresh();
  { uint32_t t0 = fakeMs; strcpy(M.name, "Cube"); strcpy(M.state, "IDLE"); M.layer = M.progress = 0; M.layers = 10; ftpFile = first;
    everyTick = [=] { int s = (fakeMs - t0) / 1000;
      if (s == 30) strcpy(M.state, "PREPARE");
      if (s == 60) { strcpy(M.state, "RUNNING"); M.layer = 1; M.progress = 5; }
      if (s == 300) { strcpy(M.state, "FINISH"); M.layer = 10; M.progress = 100; }
      if (s == 400) { strcpy(M.state, "PREPARE"); M.layer = M.progress = 0; ftpFile = again; }
      if (s == 460) { strcpy(M.state, "RUNNING"); M.layer = 1; M.progress = 5; }
      if (s == 700) { strcpy(M.state, "FINISH"); M.layer = 10; M.progress = 100; } }; }
  go(800);
  { auto t = table(); CHECK(t.size() == 3); if (t.size() == 3) { CHECK(atof(fil::cell(t[0], t[1], "filament_g").c_str()) > 37); CHECK(fil::cell(t[0], t[1], "filament_g") != "120.0"); CHECK(fil::cell(t[0], t[2], "filament_g") == "120.0" && fil::cell(t[0], t[2], "estimated_s") == "14400"); } }
  // A name longer than 63 bytes keeps its file and stays whole in the log.
  { string n; for (int i = 0; i < 25; i++) n += "\xE6\xA8\xA1"; pf::Found f; (void)f; char p[220]; CHECK(pf::candidate(1, "", n.c_str(), p, sizeof(p)) && strlen(p) == 1 + 75 + 10);
    JsonDocument s; s["print"]["gcode_state"] = "IDLE"; s["print"]["subtask_name"] = n; hist::Metrics m; hist::readMetrics(s, m); CHECK(n == m.name); }

  // An error at close(), which the core doesn't report: not taken for written.
  fresh(log(3)); sdCard.failClose = true;
  { Lock c(card); CHECK(!append("jobs.csv", hist::Job::header(), row("lost", WHITE, 10, 9)) && !mounted); }
  fresh(log(5)); CHECK(!historyFilamentStart(WHITE, 500, 1000)); save(); CHECK(sdCard.f.count(FIL)); sdCard.failClose = true; CHECK(!historyFilamentStart(WHITE, 900, 1000)); save(); sdCard.failClose = false; boot(); CHECK(totals.startGrams(WHITE) == 500);
  // One failed read while counting: the counters stay, and the next count is right.
  fresh(log(100)); CHECK(!historyFilamentReset(&WHITE, 1000, 1000)); save(); sdCard.badFile = JOBS; sdCard.badAt = 4096; count(); save(); CHECK(totals.startGrams(WHITE) == 1000 && countAgain); sdCard.badAt = -1; count(); CHECK(!countAgain && totals.startGrams(WHITE) == 1000 && used(WHITE) == 0);
  // The same at the start: not ready until the log could be read, and nothing is saved over the old file.
  { string was = sdCard.f[FIL]; sdCard.badAt = 4096; boot(); CHECK(!totalsReady && historyFilamentReset(&WHITE)); CHECK(sdCard.f[FIL] == was); sdCard.badAt = -1; strcpy(M.state, "IDLE"); everyTick = nullptr; go(60); CHECK(totalsReady && totals.startGrams(WHITE) == 1000); }
  // A failed read during a correction leaves the log as it was.
  fresh(log(100)); sdCard.badFile = JOBS; sdCard.badAt = 4096; { const char* e = edit(WHITE, GREY); CHECK(e && strstr(e, "read")); } sdCard.badAt = -1; CHECK(rows(JOBS) == 100 && !sdCard.f.count(BAK));
  // The page can't change the counters in the middle of a count, which would then overwrite them.
  fresh(log(5)); { bool waits = false; sdCard.onRead = [&] { try { historyFilamentReset(&WHITE, 1000, 1000); } catch (Waits&) { waits = true; } }; count(); CHECK(waits); }
  // A counter changed to a filament that has older prints: those don't come off this spool.
  { string l = log(300); for (int i = 0; i < 20; i++) l += row("g", GREY, 10, 400 + i); fresh(l); CHECK(!historyFilamentReset(&GREY, 1000, 1000)); for (int i = 0; i < 20; i++) sdCard.f[JOBS] += row("h", GREY, 10, 500 + i); count(); CHECK(used(GREY) == 200);
    CHECK(!edit(GREY, WHITE)); CHECK(used(WHITE) == 200 && totals.startGrams(WHITE) == 1000 && totals.startGrams(GREY) == 0); }
  // A spool without prints can be corrected too, and one print by its end and name only.
  { Spool b = sp("PETG", "0000FF"), g = sp("PETG", "00FF00"); fresh(log(5)); CHECK(!historyFilamentStart(b, 1000, 1000)); CHECK(!edit(b, g)); CHECK(totals.startGrams(g) == 1000 && totals.startGrams(b) == 0 && rows(JOBS) == 5 && !sdCard.f.count("/rhizome/jobs.new")); CHECK(edit(b, g)); }
  // Less than 20 MB free: what the page accepted is saved.
  fresh(log(5)); SD.used = (32ull << 30) - (10 << 20); boot(); CHECK(full && !historyFilamentReset(&WHITE, 1000, 1000)); go(30); boot(); CHECK(totals.startGrams(WHITE) == 1000);
  // A log without a line end, after it was edited on a PC: the next print gets its own row.
  { string l = log(3); l.resize(l.size() - 2); fresh(l); { Lock c(card); CHECK(append("jobs.csv", hist::Job::header(), row("next", WHITE, 10, 9))); } count(); CHECK(rows(JOBS) == 4 && used(WHITE) == 40); }
  // What the printer calls "PLA #A4AAAC" is really silver silk: a print after "New reel" is logged and counted as that.
  const Spool RAW = sp("PLA", "A4AAAC"), SILK = sp("PLA Silk+", "C8C8C8");
  strcpy(M.state, "IDLE"); fresh(log(5));
  CHECK(!historyFilamentNew(RAW, SILK, 1000, 1000)); save(); boot();
  CHECK(totals.real(RAW) == SILK && totals.startGrams(SILK) == 1000 && totals.reel(SILK) == 1 && totals.seed && used(WHITE) == 50);
  string name1; { JsonDocument o; totals.status(o.to<JsonObject>()); for (JsonVariantConst x : o["filament"].as<JsonArrayConst>()) if (x["type"] == "PLA Silk+") name1 = x["reel"] | ""; CHECK(name1.size() >= 3 && o["links"][0][1] == "A4AAAC" && o["links"][0][2] == "PLA Silk+"); }
  auto print = [&](const char* n) { uint32_t t0 = fakeMs; strcpy(M.name, n); M.spool = RAW; M.layer = M.progress = 0; M.layers = 10; ftpFile = first;
    everyTick = [=] { int s = (fakeMs - t0) / 1000;
      if (s == 30) strcpy(M.state, "PREPARE");
      if (s == 60) { strcpy(M.state, "RUNNING"); M.layer = 1; M.progress = 5; }
      if (s == 300) { strcpy(M.state, "FINISH"); M.layer = 10; M.progress = 100; } };
    go(400); everyTick = nullptr; strcpy(M.state, "IDLE"); };
  print("Cube");
  { auto t = table(); CHECK(t.size() == 7); if (t.size() == 7) CHECK(fil::cell(t[0], t[6], "filament_type") == "PLA Silk+" && fil::cell(t[0], t[6], "filament_color") == "#C8C8C8"); CHECK(used(SILK) > 37 && used(RAW) == -1); }
  // The next reel: from zero, with another word. The old one's grams stay in "All prints".
  { double was = used(SILK); CHECK(!historyFilamentNew(RAW, SILK, 750, 1000)); CHECK(used(SILK) == 0 && totals.reel(SILK) == 2 && totals.startGrams(SILK) == 750); count(); CHECK(used(SILK) == 0 && fil::Totals::find(totals.whole, SILK)->grams == was); }
  // Another filament that the printer calls the same: only said so, no new reel, and the silk keeps its counter.
  CHECK(!historyFilamentLoad(RAW, GREY)); print("Cube"); CHECK(used(GREY) > 37 && used(SILK) == 0 && totals.reel(GREY) == 0 && totals.startGrams(SILK) == 750);
  // Not during a print, and not without a card.
  strcpy(M.state, "RUNNING"); CHECK(historyFilamentNew(RAW, SILK, 1000, 1000)); strcpy(M.state, "IDLE"); CHECK(historyFilamentNew(RAW, SILK, 30000, 1000) && totals.startGrams(SILK) == 750 && totals.real(RAW) == GREY);
  // Named under Change, for the next prints too: the log is corrected, and the reported one doesn't come back.
  { string l = hist::Job::header(); for (int i = 0; i < 3; i++) l += row("s", RAW, 10, i); fresh(l); fil::Edit e; e.from = RAW; e.to = SILK; e.link = true; CHECK(!historyFilamentEdit(e)); CHECK(used(SILK) == 30 && used(RAW) == -1); print("Cube"); CHECK(used(SILK) > 67 && used(RAW) == -1);
    e.from = SILK; e.to = WHITE; CHECK(!historyFilamentEdit(e)); CHECK(totals.real(RAW) == WHITE && totals.links.size() == 1);
    e.from = WHITE; e.to = RAW; CHECK(!historyFilamentEdit(e)); CHECK(totals.links.empty() && used(RAW) > 67); }
  fresh(log(5)); CHECK(!historyFilamentStart(WHITE, 1000, 1000) && totals.reel(WHITE) == 1 && !historyFilamentStart(WHITE, 900, 1000) && totals.reel(WHITE) == 1 && used(WHITE) == 50);
  // Power lost while a new reel is saved: all of it or nothing.
  for (int k = 0;; k++) {
    fresh(log(5)); CHECK(!historyFilamentNew(RAW, SILK, 500, 1000)); save(); CHECK(!historyFilamentNew(RAW, GREY, 900, 1000)); sdCard.ops = 0; sdCard.dieAt = k;
    bool died = false;
    try { save(); } catch (PowerLoss&) { died = true; }
    sdCard.dead = false; sdCard.dieAt = -1;
    if (!died) break;
    boot(); bool old = totals.real(RAW) == SILK; CHECK(old ? totals.startGrams(GREY) == 0 && totals.lastReel == 1 : totals.real(RAW) == GREY && totals.startGrams(GREY) == 900 && totals.lastReel == 2);
  }
  // Two reels of the same silk, swapped, with a restart after each step and a whole print on each.
  { strcpy(M.state, "IDLE"); fresh(log(5));
    auto left = [&](uint32_t id) { JsonDocument o; totals.status(o.to<JsonObject>()); for (const char* k : {"filament", "shelf"}) for (JsonVariantConst x : o[k].as<JsonArrayConst>()) if (x["id"].as<uint32_t>() == id) return x["left_g"].as<double>(); return -1.0; };
    CHECK(!historyFilamentNew(RAW, SILK, 1000, 1000)); print("Cube"); double a = left(1); CHECK(a > 950 && a < 963);
    CHECK(!historyFilamentNew(RAW, SILK, 500, 1000, true)); save(); boot(); CHECK(left(1) == a && left(2) == 500); print("Cube"); double b = left(2); CHECK(b < 463 && left(1) == a);
    CHECK(!historyReelPick(RAW, 1)); save(); boot(); CHECK(left(1) == a && left(2) == b); print("Cube"); CHECK(left(1) < a - 37 && left(2) == b);
    strcpy(M.state, "RUNNING"); CHECK(historyReelPick(RAW, 2)); strcpy(M.state, "IDLE"); CHECK(historyReelPick(RAW, 7) && historyReelRemove(1) && historyReelRemove(7));
    CHECK(!historyReelRemove(2)); save(); boot(); CHECK(left(2) == -1 && left(1) > 0 && rows(JOBS) == 8);
    // 2026-12-29: the printer calls the reel by another color once the print runs. It is picked during the print, and gets all of its grams.
    { fresh(log(5)); CHECK(!historyFilamentNew(RAW, SILK, 1000, 1000)); const Spool CYAN = sp("PLA", "A4DAE6"); uint32_t t0 = fakeMs; strcpy(M.name, "Late"); M.spool = CYAN; M.layer = M.progress = 0; M.layers = 10; ftpFile = first;
      const char* said = "never"; everyTick = [&] { int s = (fakeMs - t0) / 1000;
        if (s == 60) { strcpy(M.state, "RUNNING"); M.layer = 1; M.progress = 5; }
        if (s == 200) said = historyReelPick(CYAN, 1);
        if (s == 300) { strcpy(M.state, "FINISH"); M.layer = 10; M.progress = 100; } };
      go(400); everyTick = nullptr; strcpy(M.state, "IDLE"); CHECK(!said && left(1) > 950 && left(1) < 963 && used(CYAN) == -1); save(); boot(); CHECK(left(1) < 963 && totals.real(CYAN) == SILK && totals.real(RAW) == SILK); }
    // The same, but noticed only after the print: "Change" on the wrong row, with the box for later prints ticked.
    { M.spool = RAW; fresh(log(5)); CHECK(!historyFilamentNew(RAW, SILK, 1000, 1000)); const Spool CYAN = sp("PLA", "A4DAE6"); uint32_t t0 = fakeMs; strcpy(M.name, "After"); M.spool = CYAN; M.layer = M.progress = 0; M.layers = 10; ftpFile = first;
      everyTick = [&] { int s = (fakeMs - t0) / 1000; if (s == 60) { strcpy(M.state, "RUNNING"); M.layer = 1; M.progress = 5; } if (s == 300) { strcpy(M.state, "FINISH"); M.layer = 10; M.progress = 100; } };
      go(400); everyTick = nullptr; strcpy(M.state, "IDLE"); CHECK(left(1) == 1000 && used(CYAN) > 37);
      fil::Edit x; x.from = CYAN; x.to = SILK; x.link = true; CHECK(!historyFilamentEdit(x)); go(40); save(); boot(); CHECK(left(1) > 950 && left(1) < 963 && used(CYAN) == -1 && totals.real(CYAN) == SILK && totals.reel(SILK) == 1); }
    // 2026-12-29: one spool holder. The reel someone put on stays on, whatever color Bambu Studio sends with a print. Another material doesn't count on it.
    { M.spool = RAW; M.single = true; fresh(log(5)); go(5); const Spool PETG = sp("PETG", "A4DAE6"), RED = sp("PLA", "FF0000"), BLUE = sp("PLA Translucent", "0047BB");
      auto run = [&](const char* n, const Spool& s, bool restart = false) { uint32_t t0 = fakeMs; strcpy(M.name, n); M.spool = s; M.layer = M.progress = 0; M.layers = 10; ftpFile = first;
        auto step = [&, t0] { int k = (fakeMs - t0) / 1000; if (k == 60) { strcpy(M.state, "RUNNING"); M.layer = 1; M.progress = 5; } if (k == 300) { strcpy(M.state, "FINISH"); M.layer = 10; M.progress = 100; } };
        everyTick = step; go(180); if (restart) { boot(); everyTick = step; } go(220); everyTick = nullptr; strcpy(M.state, "IDLE"); go(20); };
      CHECK(!historyFilamentNew(RAW, BLUE, 1000, 1000) && totals.onReel == BLUE);
      const Spool CYAN = sp("PLA", "A4DAE6"); run("One", CYAN); const double a = left(1); CHECK(a > 950 && a < 963 && used(CYAN) == -1);
      run("Two", RED, true); const double b = left(1); CHECK(b > 910 && b < 926 && used(RED) == -1);
      save(); boot(); go(5); CHECK(totals.onReel == BLUE && totals.real(CYAN) == BLUE && totals.real(PETG) == PETG);
      run("Three", PETG); CHECK(left(1) == b && used(PETG) > 37);
      CHECK(!historyFilamentNew(PETG, SILK, 500, 1000) && totals.real(CYAN) == SILK); run("Four", CYAN); CHECK(left(1) == b && left(2) < 463);      // another reel, reported the same way
      CHECK(!historyReelPick(CYAN, 1)); run("Five", RED); CHECK(left(1) < b - 37 && left(2) > 455);
      CHECK(!historyFilamentLoad(CYAN, CYAN) && totals.real(CYAN) == CYAN);                                                                   // something else, without a reel
      // A card from before: with one reel in use, that one is on. With an AMS none is, and each slot goes by what it reports.
      fil::Totals t; JsonDocument d; totals.save(d); d.remove("on"); d["reels"].as<JsonArray>().remove(1); t.single = true; CHECK(t.load(d) && t.reels.size() == 1 && t.real(RED) == t.reels[0].spool); t.single = false; CHECK(t.real(RED) == RED);
      M.single = false; go(5); }
    // 2026-12-28: "New reel" while the printer reported white, named PLA cyan, then corrected. The printer reports cyan from then on.
    { fil::Totals t; t.seed = 5; const Spool CY = sp("PLA", "A4DAE6"), ICE = sp("PLA Translucent", "B8CDE9"), MATTE = sp("PLA Matte", "A3D8E1");
      CHECK(t.newReel(WHITE, CY, 1000, 1000)); t.moveStart(CY, ICE); t.relink(CY, ICE); CHECK(t.real(CY) == ICE && t.real(WHITE) == ICE && t.reel(ICE) == 1);
      t.moveStart(ICE, MATTE); t.relink(ICE, MATTE); CHECK(t.real(CY) == MATTE && t.real(WHITE) == MATTE && t.links.size() == 2); }
    // Power lost while the reels are swapped: as before or as after, never in between.
    for (int k = 0;; k++) {
      fresh(log(5)); CHECK(!historyFilamentNew(RAW, SILK, 1000, 1000) && !historyFilamentNew(RAW, SILK, 500, 1000, true)); save(); CHECK(!historyReelPick(RAW, 1)); sdCard.ops = 0; sdCard.dieAt = k;
      bool died = false;
      try { save(); } catch (PowerLoss&) { died = true; }
      sdCard.dead = false; sdCard.dieAt = -1;
      if (!died) break;
      boot(); CHECK(left(1) == 1000 && left(2) == 500 && totals.kept.size() == (totals.reel(SILK) == 2 ? 1u : 2u) && totals.reel(SILK));
    } }
  { std::vector<string> w; for (int i = 1; i <= 2048; i++) w.push_back(fil::reelWord(i, 77)); std::sort(w.begin(), w.end()); CHECK(std::unique(w.begin(), w.end()) == w.end() && w[0] == "abandon" && w[2047] == "zoo"); CHECK(fil::reelWord(2049, 77) == fil::reelWord(1, 77) && fil::reelWord(0, 77).empty()); }
  std::cout << ok << " passed, " << bad << " failed\n";
  return bad != 0;
}
