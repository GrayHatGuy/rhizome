#include <iostream>
#include <string>
#include "history_core.h"
using namespace hist;
static int ok = 0, bad = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL line " << __LINE__ << ": " #x "\n"; bad++; } else ok++; } while (0)
static size_t cells(const std::string& s) { size_t n = 1; bool q = false; for (char c : s) { if (c == '"') q = !q; else if (c == ',' && !q) n++; } return n; }

static double gramsOf(std::vector<fil::Total>& l, const fil::Spool& s) { fil::Total* x = fil::Totals::find(l, s); return x ? x->grams : 0; }
int main() {
  Stat s; s.add(200, 1000); s.add(220, 3000); s.add(NAN, 9999); s.add(5, 0);
  CHECK(s.avg() == 215); CHECK(s.mn == 200 && s.mx == 220); CHECK(isnan(Stat().avg()));
  CHECK(logSafeName("jobs.csv")); CHECK(logSafeName("prints/20261222_203400.csv"));
  for (const char* n : {"", "../jobs.csv", "prints/../../x.csv", "prints/a/b.csv", "current.json", "/jobs.csv", ".csv", "a%2f.csv", "prints/", "jobs.csv/"}) CHECK(!logSafeName(n));
  CHECK(!logSafeName(nullptr));
  std::string c; csvText(c, "=1+1, \"x\"\n"); CHECK(c == "\"'=1+1, \"\"x\"\"\""); c.clear(); csvText(c, ""); CHECK(c == "\"\""); c.clear(); csvText(c, "\t=1+1"); CHECK(c == "\"'=1+1\"");
  CHECK(localTime(1798000000, -300) == "2026-12-22 23:26:40"); CHECK(localTime(100, 0) == "");
  CHECK(!strcmp(eventType("Error 0300-8003"), "error")); CHECK(!strcmp(eventType("Printer accepted: light"), "control"));
  CHECK(!strcmp(eventType("Printer connection lost"), "connection")); CHECK(!strcmp(eventType("RUNNING: x"), "print"));

  Job j; Metrics m; m.online = true; strcpy(m.state, "IDLE");
  CHECK(j.tick(m, 1000) == Job::NONE && !j.active);
  strcpy(m.state, "PREPARE"); strcpy(m.name, "Owl, big"); m.speed = 2; m.nozzle = 25; m.nozzleT = 220; m.bed = 30; m.bedT = 65;
  CHECK(j.tick(m, 1000) == Job::STARTED); CHECK(!j.partial);
  for (int i = 0; i < 60; i++) j.tick(m, 1000);
  CHECK(j.heatup == 60000 && j.nozzle.ms == 0);                    // heating is not in the averages
  strcpy(m.state, "RUNNING"); m.layer = 1; m.layers = 10; m.stage = 0; m.nozzle = 220; m.bed = 65; m.fan[0] = 0;
  for (int i = 0; i < 100; i++) j.tick(m, 1000);
  m.nozzle = 230; m.fan[0] = 100; m.layer = 5; m.progress = 50; m.speed = 3;
  for (int i = 0; i < 100; i++) j.tick(m, 1000);
  CHECK(j.nozzle.mn == 220 && j.nozzle.mx == 230 && j.nozzle.avg() == 225); CHECK(j.fan[0].avg() == 50 && j.fan[0].ms0 == 100000);
  CHECK(j.nozzleDev.mx == 10 && j.nozzleDev.off == 100000); CHECK(j.speedChanges == 1); CHECK(j.chamber.ms == 0);
  j.estimateS = 4269; j.grams = 37.55f; j.metres = 12.4f;
  strcpy(m.state, "PAUSE"); for (int i = 0; i < 30; i++) j.tick(m, 1000); CHECK(j.paused == 30000 && j.pauses == 1 && j.printing == 200000);
  m.online = false; for (int i = 0; i < 20; i++) j.tick(m, 1000); CHECK(j.offline == 20000 && j.active);
  JsonDocument d, e; j.save(d); std::string t; serializeJson(d, t); deserializeJson(e, t);
  Job k; CHECK(k.load(e)); CHECK(k.row(1798000000, 0) == j.row(1798000000, 0)); CHECK(!k.load(JsonDocument()));   // survives a restart
  CHECK(k.load(e));
  m.online = true; strcpy(m.state, "RUNNING"); m.error = 7; k.tick(m, 1000); k.tick(m, 1000); CHECK(k.errors == 1 && k.active);
  strcpy(m.state, "FINISH"); CHECK(k.tick(m, 1000) == Job::ENDED); CHECK(!strcmp(k.result, "finished") && k.progress == 100);
  std::string r = k.row(1798000000, -300); CHECK(cells(r) == cells(Job::header())); CHECK(r.find(",4269,37.5,12.4,") != std::string::npos || r.find(",4269,37.6,12.4,") != std::string::npos); CHECK(r.find("\"Owl, big\"") != std::string::npos);
  CHECK(cells(sampleRow(m, 5, 1798000000, 0)) == cells(sampleHeader())); m.online = false; CHECK(cells(sampleRow(m, 5, 0, 0)) == cells(sampleHeader()));
  CHECK(Job().row(0, 0).size() > 10 && cells(Job().row(0, 0)) == cells(Job::header()));
  CHECK(k.tick(m, 1000) == Job::NONE);
  m.online = true; strcpy(m.state, "RUNNING"); m.layer = 40; m.progress = 60; CHECK(k.tick(m, 1000) == Job::STARTED && k.partial);
  strcpy(m.name, "Next"); m.layer = 0; m.progress = 0; CHECK(k.tick(m, 1000) == Job::ENDED && !strcmp(k.result, "unknown")); CHECK(k.tick(m, 1000) == Job::STARTED);
  strcpy(m.state, "FAILED"); CHECK(k.tick(m, 1000) == Job::ENDED && !strcmp(k.result, "stopped or failed"));
  // Filament
  {
    using namespace fil;
    JsonDocument p; Spool s;
    deserializeJson(p, R"({"ams":{"ams":[],"tray_now":"254"},"vt_tray":{"id":"254","tray_type":"PLA","tray_color":"000000FF"}})");
    CHECK(active(p, s) && !strcmp(s.type, "PLA") && !strcmp(s.color, "000000"));
    deserializeJson(p, R"({"ams":{"ams":[{"id":"1","tray":[{"id":"0"},{"id":"2","tray_type":"PETG","tray_color":"9b9ea0ff"}]},{"id":"128","tray":[{"id":"0","tray_type":"ASA","tray_color":"FF0000FF"}]}],"tray_now":"6"},"vt_tray":{"tray_type":"PLA"}})");
    CHECK(active(p, s) && !strcmp(s.type, "PETG") && !strcmp(s.color, "9B9EA0"));
    p["ams"]["tray_now"] = "128"; CHECK(active(p, s) && !strcmp(s.type, "ASA"));
    p["ams"]["tray_now"] = "4"; CHECK(!active(p, s)); p["ams"]["tray_now"] = "255"; CHECK(!active(p, s));
    CHECK(set(s, "PLA\",;<b>", "xyz") && !strcmp(s.type, "PLAb") && !s.color[0]); CHECK(!set(s, nullptr, nullptr)); CHECK(!set(s, ";;", "000000"));

    Job a; Metrics q; q.online = true; strcpy(q.name, "Two"); strcpy(q.state, "RUNNING"); q.layers = 9;
    set(q.spool, "PLA", "808080"); a.tick(q, 1000); q.layer = 1; a.grams = 40;
    for (int i = 0; i < 30; i++) a.tick(q, 1000);
    set(q.spool, "PLA", "FFFFFF"); q.progress = 50; for (int i = 0; i < 10; i++) a.tick(q, 1000);
    JsonDocument sv; a.save(sv); Job c; CHECK(c.load(sv) && c.mix.n == 2 && c.mix.ms[0] == 30000);
    Job fin = a; strcpy(q.state, "FAILED"); CHECK(a.tick(q, 1000) == Job::ENDED);
    std::string stopped = a.row(1798000000, 0); CHECK(stopped.find(",\"PLA;PLA\",#808080;#FFFFFF,15.0;5.0\r\n") != std::string::npos);
    CHECK(fil::cells(stopped).size() == fil::cells(Job::header()).size());
    strcpy(q.state, "FINISH"); fin.tick(q, 1000); std::string done = fin.row(1798086400, 0); CHECK(done.find(",30.0;10.0\r\n") != std::string::npos);

    std::vector<std::string> h = fil::cells(Job::header()); Spool gray, white, none; set(gray, "PLA", "808080"); set(white, "PLA", "ffffff");
    std::string old = done.substr(0, done.find(",\"PLA;PLA\"")) + "\r\n"; CHECK(fil::cells(old).size() + 3 == h.size());      // a row from 1.2 or older
    std::vector<std::string> log = {stopped, done, old, "x,y\r\n", "\r\n"};
    auto count = [&](Totals& t) { t.begin(); for (size_t i = 0; i < log.size(); i++) t.addRow(i + 1, h, fil::cells(log[i])); return t.finish(log.size()); };
    auto g = [](Totals& t, const Spool& s) { Total* x = t.find(s); return x ? x->grams : -1; };
    auto edit = [&](Totals& t, const Edit& e) { int n = 0; for (size_t i = 0; i < log.size(); i++) { std::string x = t.apply(e, i + 1, h, log[i]); if (!x.empty()) { CHECK(fil::cells(x).size() == h.size()); CHECK(x.compare(0, 60, log[i], 0, 60) == 0); log[i] = x; n++; } } count(t); return n; };
    Totals t; CHECK(count(t) && !count(t)); CHECK(fabs(g(t, gray) - 45) < .01 && fabs(g(t, white) - 15) < .01 && fabs(g(t, none) - 40) < .01);
    CHECK(t.find(gray)->prints == 2 && !strcmp(t.find(gray)->since, "2026-12-23") && t.list.size() == 3);
    Edit e; e.from = none; e.to = gray; e.end = fil::cell(h, fil::cells(old), "end"); e.name = "Two";
    CHECK(edit(t, e) == 1 && fabs(g(t, gray) - 85) < .01 && !t.find(none)); CHECK(edit(t, e) == 0);     // one old print
    CHECK(log[2].find(",\"PLA\",#808080,40.0\r\n") != std::string::npos);
    CHECK(t.reset(gray) && !t.find(gray) && !t.reset(gray)); count(t); CHECK(!t.find(gray) && fabs(g(t, white) - 15) < .01);
    log.push_back(done); count(t); CHECK(fabs(g(t, gray) - 30) < .01 && t.find(gray)->prints == 1);       // only after the reset
    JsonDocument td; t.save(td); Totals u; CHECK(u.load(td) && !count(u) && fabs(g(u, gray) - 30) < .01);
    Edit a2; a2.from = white; a2.to = gray; CHECK(edit(t, a2) == 3 && !t.find(white) && fabs(g(t, gray) - 40) < .01);   // the whole counter; two spools become one
    CHECK(log[5].find(",\"PLA\",#808080,40.0\r\n") != std::string::npos);
    t.resetAll(); count(t); CHECK(t.list.empty()); log.resize(1); CHECK(count(t)); count(t); CHECK(fabs(g(t, gray) - 20) < .01);   // a new log starts from zero
    CHECK(!u.load(JsonDocument())); deserializeJson(td, "{\"v\":1,\"list\":[]}"); CHECK(!u.load(td));
    Totals m2; for (int i = 0; i < 40; i++) { char x[8]; snprintf(x, sizeof(x), "%06d", i); set(s, "PLA", x); Totals::add(m2.list, s, 1, 1, ""); m2.rows = i + 1; if (i % 2) m2.reset(s); }
    CHECK(m2.list.size() <= Totals::MAX + 1); CHECK(m2.resets.size() <= Totals::MAX_RESETS);
    CHECK(writeRow("a,\"b,\"\"c\",1\r\n", 5, {}) == "a,\"b,\"\"c\",1,,,,,\r\n");
  }
  {
    std::string zh = "4\xE9\xA2\x97M6"; CHECK(fil::whole(zh) == zh); CHECK(fil::whole(zh.substr(0, 3)) == "4"); CHECK(fil::whole(zh.substr(0, 4)) == zh.substr(0, 4)); CHECK(fil::whole("") == "" && fil::whole("abc") == "abc");
    CHECK(fil::sameName(zh, zh) && fil::sameName(zh.substr(0, 3), "4\xEF\xBF\xBD") && !fil::sameName(zh, "4"));
    JsonDocument n; std::string big = "a"; for (int i = 0; i < 60; i++) big += "\xE9\xA2\x97"; n["print"]["subtask_name"] = big; Metrics mm; readMetrics(n, mm); CHECK(strlen(mm.name) == 127);
    CHECK(!strcmp(eventType("Filament corrected, x"), "hub"));
  }
  {
    CHECK(fil::usedGrams(20, false, 6, false) == 0 && fil::usedGrams(20, true, 100, false) == 20 && fil::usedGrams(20, false, 50, true) == 10);
    CHECK(fil::oneDecimal(4.35f) == 4.3 && fil::oneDecimal(39.1f) == 39.1);
    Job a; Metrics q; q.online = true; strcpy(q.name, "Basket"); strcpy(q.state, "RUNNING"); fil::set(q.spool, "PLA", "000000"); q.stage = 1; a.tick(q, 1000); a.grams = 21.3f;
    q.progress = 6; for (int i = 0; i < 200; i++) a.tick(q, 1000);
    strcpy(q.state, "FAILED"); CHECK(a.tick(q, 1000) == Job::ENDED); std::string f = a.row(1798000000, 0);
    std::vector<std::string> h = fil::cells(Job::header()); CHECK(fil::cell(h, fil::cells(f), "printing_s") == "0" && fil::cell(h, fil::cells(f), "progress") == "6");
    fil::Totals t; t.begin(); t.addRow(1, h, fil::cells(f)); CHECK(t.list.empty());                  // failed while leveling: nothing used
    Undated u; u.add(5000, "Hub 1 started"); u.add(9000, "Wi-Fi connected"); CHECK(u.take(20000, 100, 0, false).empty() && u.list.size() == 2);
    std::string r = u.take(65000, 1798000060, 0, false); CHECK(r == localTime(1798000000, 0) + ",hub,\"Hub 1 started\"\r\n" + localTime(1798000004, 0) + ",connection,\"Wi-Fi connected\"\r\n" && u.list.empty());
    u.add(1, "Hub 1 started"); CHECK(u.take(200000, 100, 0, true) == ",hub,\"Hub 1 started\"\r\n");
  }
  {                                                                        // since reset, and the whole log
    std::vector<std::string> h = fil::cells(Job::header()), log; fil::Spool w, g; fil::set(w, "PLA", "FFFFFF"); fil::set(g, "PLA", "808080");
    for (int i = 0; i < 4; i++) { Job a; a.grams = 10; a.printing = 9000; strcpy(a.result, "finished"); a.mix.add(i % 2 ? w : g, 1000); log.push_back(a.row(1798000000 + i * 86400, 0)); }
    fil::Totals t; auto count = [&]() { t.begin(); for (size_t i = 0; i < log.size(); i++) t.addRow(i + 1, h, fil::cells(log[i])); t.finish(log.size()); };
    auto gr = [&](std::vector<fil::Total>& l, const fil::Spool& s) { fil::Total* x = fil::Totals::find(l, s); return x ? x->grams : 0; };
    auto edit = [&](const fil::Edit& e) { int n = 0; for (size_t i = 0; i < log.size(); i++) { std::string x = t.apply(e, i + 1, h, log[i]); if (!x.empty()) { log[i] = x; n++; } } count(); return n; };
    count(); CHECK(gr(t.list, w) == 20 && gr(t.whole, w) == 20);
    CHECK(t.reset(w)); CHECK(gr(t.list, w) == 0 && gr(t.whole, w) == 20); count(); CHECK(gr(t.list, w) == 0 && gr(t.whole, w) == 20 && gr(t.list, g) == 20);
    log.push_back(log[3]); count(); CHECK(gr(t.list, w) == 10 && gr(t.whole, w) == 30);
    {                                                      // start weights
      fil::Totals k = t; auto left = [](const fil::Totals& x, const fil::Spool& s) { for (auto& y : x.shown()) if (y.spool == s) return x.startGrams(s) - y.grams; return -1.0; };
      fil::Spool none, blue; fil::set(blue, "PETG", "0000FF"); double used = gr(k.list, w);
      CHECK(k.startGrams(w) == 0 && k.setStart(w, 1000) && k.startGrams(w) == 1000 && left(k, w) == 1000 - used);
      CHECK(!k.setStart(w, -1) && !k.setStart(w, 20001) && !k.setStart(w, NAN) && !k.setStart(none, 5) && k.startGrams(w) == 1000);
      CHECK(k.sizeGrams(w) == 1000 && k.setStart(w, 640) && k.sizeGrams(w) == 1000 && k.setStart(w, 400, 500) && k.sizeGrams(w) == 500 && k.setStart(w, 300) && k.sizeGrams(w) == 500);
      CHECK(k.setStart(w, 2500) && k.sizeGrams(w) == 2500 && !k.setStart(w, 5, 20001) && !k.setStart(w, 5, NAN) && k.setStart(w, 750.26, 1000));   // never more than full
      CHECK(k.startGrams(w) == 750.3 && k.stock.size() == 1 && k.sizeGrams(w) == 1000);
      size_t n = k.list.size(); CHECK(k.setStart(blue, 500) && k.list.size() == n && k.shown().size() == n + 1 && left(k, blue) == 500 && k.setStart(blue, 500, 750));
      JsonDocument d; k.save(d); fil::Totals l; CHECK(l.load(d) && l.startGrams(w) == 750.3 && l.startGrams(blue) == 500 && l.stock.size() == 2 && l.sizeGrams(blue) == 750 && l.sizeGrams(w) == 1000);
      { JsonDocument o; deserializeJson(o, "{\"v\":2,\"rows\":4,\"all\":0,\"resets\":[],\"stock\":[[\"PLA\",\"FFFFFF\",640]]}"); fil::Totals q; CHECK(q.load(o) && q.startGrams(w) == 640 && q.sizeGrams(w) == 1000); }   // saved by 1.5.2
      d.remove("stock"); CHECK(l.load(d) && l.stock.empty());                                       // a file from 1.3
      fil::Totals m = k; m.moveStart(w, blue); CHECK(m.startGrams(w) == 0 && m.startGrams(blue) == 500);     // blue keeps its own
      m = k; m.setStart(blue, 0); m.moveStart(w, blue); CHECK(m.startGrams(w) == 0 && m.startGrams(blue) == 750.3 && m.sizeGrams(blue) == 1000 && m.stock.size() == 1);
      {                                                    // the page's list must not point into anything that is gone (1.5.0 did)
        JsonDocument out, file; { fil::Totals* z = new fil::Totals(k); z->status(out.to<JsonObject>()); z->save(file); delete z; }
        bool white = false, petg = false;
        for (JsonVariantConst x : out["filament"].as<JsonArrayConst>()) {
          if (x["type"] == "PLA" && x["color"] == "FFFFFF") white = x["start_g"] == 750.3 && x["left_g"] == fil::oneDecimal(750.3 - used) && x["prints"].as<int>() > 0 && strlen(x["since"] | "") == 10;
          if (x["type"] == "PETG" && x["color"] == "0000FF") petg = x["left_g"] == 500 && x["size_g"] == 750 && x["prints"] == 0 && x["since"] == "";
        }
        CHECK(white); CHECK(petg); CHECK(out["filament_total"].size() == k.whole.size() && out["filament_total"][0]["start_g"].isNull());
        std::string text; serializeJson(out, text); CHECK(text.find("{\"type\":\"PETG\",\"color\":\"0000FF\"") != std::string::npos);
        fil::Totals again; CHECK(again.load(file) && again.startGrams(w) == 750.3);
        fil::Mix* mix = new fil::Mix; mix->add(w, 5); JsonDocument m2; mix->save(m2.to<JsonArray>()); delete mix; CHECK(m2[0][0] == "PLA");
      }
      CHECK(k.reset(w) && k.startGrams(w) == 0 && gr(k.list, w) == 0 && k.startGrams(blue) == 500);
      CHECK(k.setStart(w, 1000) && left(k, w) == 1000 && k.reset(w) && !k.reset(w));                  // no print since: still there to reset
      CHECK(k.reset(blue) && k.stock.empty()); k.setStart(w, 9); k.resetAll(); CHECK(k.stock.empty() && k.shown().empty());
      k.setStart(w, 9); k.finish(0); CHECK(k.stock.empty());                                       // the log was deleted
      for (int i = 0; i < 40; i++) { fil::Spool s; char c[8]; snprintf(c, sizeof(c), "%06X", i); fil::set(s, "ABS", c); k.setStart(s, 100); } CHECK(k.stock.size() == fil::Totals::MAX);
    }
    fil::Edit e; e.from = w; e.to = g; CHECK(edit(e) == 1 && gr(t.whole, w) == 20); e.whole = true; CHECK(edit(e) == 2 && gr(t.whole, w) == 0 && gr(t.whole, g) == 50 && gr(t.list, g) == 50);
    t.resetAll(); CHECK(t.list.empty() && gr(t.whole, g) == 50); count(); CHECK(t.list.empty() && gr(t.whole, g) == 50);
  }
  {                                                                        // a count for every reel
    std::vector<std::string> h = fil::cells(Job::header()), log; fil::Spool w, g, rep; fil::set(w, "PLA", "FFFFFF"); fil::set(g, "PLA", "808080"); fil::set(rep, "PLA", "FEFEFE");
    fil::Totals t; t.seed = 7;
    auto count = [&]() { t.begin(); for (size_t i = 0; i < log.size(); i++) t.addRow(i + 1, h, fil::cells(log[i])); t.finish(log.size()); };
    auto print = [&](const fil::Spool& s, float grams) { Job a; a.grams = grams; a.printing = 9000; strcpy(a.result, "finished"); a.mix.add(s, 1000); log.push_back(a.row(1798000000 + log.size() * 86400, 0)); count(); };
    auto edit = [&](const fil::Edit& e) { int n = 0; for (size_t i = 0; i < log.size(); i++) { std::string x = t.apply(e, i + 1, h, log[i]); if (!x.empty()) { log[i] = x; n++; } } if (e.end.empty() && e.name.empty()) t.moveStart(e.from, e.to, e.whole); count(); return n; };
    auto out = [&](uint32_t id, const char* k) { JsonDocument d; t.status(d.to<JsonObject>()); for (const char* l : {"filament", "shelf"}) for (JsonVariantConst x : d[l].as<JsonArrayConst>()) if (x["id"].as<uint32_t>() == id) return !strcmp(k, "shelf") ? (l[0] == 's' ? 1.0 : 0.0) : x[k].as<double>(); return -1.0; };
    auto same = [&]() { JsonDocument d, x, y; t.save(d); fil::Totals z; bool good = z.load(d); z.begin(); for (size_t i = 0; i < log.size(); i++) z.addRow(i + 1, h, fil::cells(log[i])); z.finish(log.size()); t.status(x.to<JsonObject>()); z.status(y.to<JsonObject>()); std::string p, q; serializeJson(x, p); serializeJson(y, q); return good && p == q; };
    count(); uint32_t a = t.newReel(rep, w, 1000, 1000); CHECK(a == 1 && t.real(rep) == w); print(w, 100); CHECK(out(a, "left_g") == 900 && same());
    uint32_t b = t.newReel(rep, w, 500, 500, true); CHECK(b == 2 && t.kept.size() == 1 && out(a, "shelf") == 1 && out(a, "left_g") == 900 && out(b, "left_g") == 500 && same());
    print(w, 50); print(w, 30); CHECK(out(b, "left_g") == 420 && out(a, "left_g") == 900 && out(a, "prints") == 1 && same());
    CHECK(t.pick(rep, a) && out(a, "shelf") == 0 && out(b, "shelf") == 1 && out(a, "left_g") == 900 && out(b, "left_g") == 420 && same());
    print(w, 200); CHECK(out(a, "left_g") == 700 && out(a, "grams") == 300 && out(a, "prints") == 2 && out(b, "left_g") == 420 && same());
    CHECK(t.pick(rep, a) && out(a, "left_g") == 700);                                                 // it is already on
    CHECK(t.pick(rep, b) && t.pick(rep, a) && t.pick(rep, b) && out(a, "left_g") == 700 && out(b, "left_g") == 420 && same()); print(w, 20); CHECK(out(b, "left_g") == 400 && out(a, "left_g") == 700);
    CHECK(!t.pick(rep, 9) && !t.pick(fil::Spool(), a) && !t.removeReel(b) && !t.removeReel(9));
    { fil::Totals m = t; std::vector<std::string> l = log;                // the one in use was really gray: its earlier times too, the shelf stays
      fil::Edit e; e.from = w; e.to = g; CHECK(edit(e) == 3 && out(b, "left_g") == 400 && out(a, "left_g") == 700 && t.reel(g) == b && !t.reel(w) && same());
      e.from = w; e.to = g; e.whole = true; CHECK(edit(e) == 2 && t.keptReel(a)->spool == g && out(a, "left_g") == 700 && out(b, "left_g") == 400 && same()); t = m; log = l; count(); }
    { fil::Totals m = t; std::vector<std::string> l = log;                // corrected into a filament that has a reel of its own
      uint32_t c = t.newReel(g, g, 1000, 1000); fil::Edit e; e.from = w; e.to = g; CHECK(edit(e) == 3 && t.reel(g) == c && out(b, "left_g") == -1 && same()); t = m; log = l; count(); }
    { fil::Totals m = t; CHECK(t.newReel(rep, w, 750, 750) == 3 && !t.keptReel(b) && t.keptReel(a) && same()); t = m; }          // the old one was empty
    { fil::Totals m = t; CHECK(t.reset(w) && !t.keptReel(b) && t.keptReel(a) && t.reel(w) == 3); t = m; }
    { fil::Totals m = t; CHECK(t.removeReel(a) && out(a, "left_g") == -1 && gramsOf(t.whole, w) == 400); t = m; }
    { fil::Totals m = t; t.finish(0); CHECK(t.kept.empty()); t = m; t.resetAll(); CHECK(t.kept.empty() && t.shown().empty()); t = m; }
    { fil::Totals m = t; uint32_t c = t.newReel(g, g, 1000, 1000); CHECK(t.pick(rep, a) && t.real(rep) == w && t.reel(g) == c); t = m; }   // another filament's reel stays as it is
    { fil::Totals m = t; bool fit = true; for (int i = 0; i < 40; i++) fit = t.newReel(rep, w, 100, 100, true) && fit; CHECK(!fit && t.kept.size() == fil::Totals::MAX && t.keptReel(a) && t.reel(w)); t = m; }   // full: refused, nothing lost
    { fil::Totals q; q.begin(); for (size_t i = 0; i < log.size(); i++) q.addRow(i + 1, h, fil::cells(log[i])); q.finish(log.size()); CHECK(q.shelve(w) && q.kept[0].n == 1 && q.kept[0].sum.grams == 400 && !q.shelve(w)); }   // a counter without a word gets one
    { JsonDocument d; t.save(d); d["kept"][0][5] = true; d["kept"][1][2] = d["kept"][0][2]; fil::Totals z; CHECK(z.load(d) && z.kept.size() == 1); d["kept"] = "x"; CHECK(z.load(d) && z.kept.empty()); }
  }
  std::cout << ok << " passed, " << bad << " failed\n";
  return bad != 0;
}
