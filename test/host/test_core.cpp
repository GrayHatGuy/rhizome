#include <assert.h>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include "core.h"
using namespace core;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL line " << __LINE__ << ": " #x "\n"; bad++; } else ok++; } while (0)
static int ok = 0, bad = 0;

static bool weakOk() {
  using core::weakPassword;
  return weakPassword("") && weakPassword("fifteen letters") && !weakPassword("sixteen letters!") && !weakPassword("four words in a row") && weakPassword("aaaaaaaaaaaaaaaaaaaa") &&
         weakPassword("abcabcabcabcabcabc") && !weakPassword("abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijkl") && weakPassword("abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklm");
}
int main(int argc, char** argv) {
  {                                                                        // joins the Wi-Fi again by itself, for ever, whatever the reason was
    Rejoin r; int n = 0;
    for (uint32_t t = 0; t < 600000; t += 50) n += r.due(false, false, false, t);
    CHECK(n == 19 && r.tries == 19); CHECK(!r.due(true, false, false, 600000) && r.tries == 0);
    CHECK(!r.due(false, false, false, 629999)); CHECK(r.due(false, false, false, 630000));
    n = 0; for (uint32_t t = 630000; t < 900000; t += 50) { n += r.due(false, true, false, t); n += r.due(false, false, true, t); }   // a phone is on the hub's network, or someone sets it up
    CHECK(n == 0 && r.due(false, false, false, 930000));
    Rejoin w; w.at = UINT32_MAX - 10000; CHECK(!w.due(false, false, false, 10000)); CHECK(w.due(false, false, false, 20001));   // after 49 days
    CHECK(strstr(wifiReason(202), "refused") && strstr(wifiReason(210), "reach") && wifiReason(77)[0]);
  }
  CHECK(weakOk());
  CHECK(validIp("192.168.1.50")); CHECK(!validIp("192.168.1")); CHECK(!validIp("1.2.3.4.5"));
  CHECK(!validIp("256.1.1.1")); CHECK(!validIp("1..2.3")); CHECK(!validIp("")); CHECK(!validIp("1.2.3.4 "));
  CHECK(validSerial("0300AA000000000")); CHECK(!validSerial("03/#")); CHECK(!validSerial("0300AA00000/#+"));
  CHECK(validCode("12345678")); CHECK(!validCode("12 45678")); CHECK(!validCode(""));

  char ip[16]; uint16_t port;
  CHECK(parseCamHost("192.168.1.60", ip, port) && port == 80 && !strcmp(ip, "192.168.1.60"));
  CHECK(parseCamHost("255.255.255.255:65535", ip, port) && port == 65535);
  for (const char* h : {"", "cam.local", "1.2.3.4:", "1.2.3.4:0", "1.2.3.4:65536", "1.2.3.4:80/x", "1.2.3.4/x", ":80", "1.2.3.4:-1", "111.111.111.1111"})
    CHECK(!parseCamHost(h, ip, port));
  uint8_t j[200] = {0xFF, 0xD8, 0xFF};
  CHECK(!looksLikeJpeg(j, 200));                                  // cut off: no end marker
  j[150] = 0xFF; j[151] = 0xD9;
  CHECK(looksLikeJpeg(j, 200)); CHECK(looksLikeJpeg(j, 152)); CHECK(!looksLikeJpeg(j, 151)); CHECK(!looksLikeJpeg(j, 50)); j[1] = 0; CHECK(!looksLikeJpeg(j, 200));

  {
    JsonDocument st, r; char b[256], why[64];
    auto set = [&](const char* g) { st["print"]["gcode_state"] = g; };
    CHECK(checkCommand("light", 1, st));                          // no data yet
    set("RUNNING"); st["print"]["spd_lvl"] = 2; st["print"]["lights_report"][0]["node"] = "chamber_light"; st["print"]["lights_report"][0]["mode"] = "on";
    CHECK(!checkCommand("pause", -1, st)); CHECK(checkCommand("resume", -1, st)); CHECK(!checkCommand("stop", -1, st));
    CHECK(!checkCommand("speed", 4, st)); CHECK(checkCommand("speed", 5, st)); CHECK(checkCommand("speed", 0, st)); CHECK(checkCommand("light", 2, st));
    for (const char* a : {"", "gcode_line", "project_file", "PAUSE", "pause\"}"}) CHECK(checkCommand(a, 1, st));
    set("PAUSE"); CHECK(checkCommand("pause", -1, st)); CHECK(!checkCommand("resume", -1, st)); CHECK(!checkCommand("stop", -1, st));
    for (const char* g : {"IDLE", "FINISH", "FAILED"}) { set(g); CHECK(checkCommand("stop", -1, st)); CHECK(checkCommand("pause", -1, st)); CHECK(!checkCommand("light", 0, st)); }
    for (const char* a : {"pause", "resume", "stop", "speed", "light"}) {
      CHECK(buildCommand(a, 1, 4294967295u, b, sizeof(b))); CHECK(!deserializeJson(r, b));
      JsonVariantConst c = r[!strcmp(a, "light") ? "system" : "print"];
      CHECK(c["command"] == wireName(a)); CHECK(c["sequence_id"] == "4294967295");
      CHECK(commandReply(r, a, 4294967295u, why, sizeof(why)) == REPLY_NONE);        // our own words are no answer
      std::string ans = std::string("{\"") + (!strcmp(a, "light") ? "system" : "print") + "\":{\"command\":\"" + wireName(a) + "\",\"sequence_id\":\"7\",\"result\":\"";
      deserializeJson(r, ans + "success\"}}"); CHECK(commandReply(r, a, 7, why, sizeof(why)) == REPLY_OK); CHECK(commandReply(r, a, 8, why, sizeof(why)) == REPLY_NONE);
      deserializeJson(r, ans + "failed\",\"reason\":\"mqtt message verify failed\"}}"); CHECK(commandReply(r, a, 7, why, sizeof(why)) == REPLY_REFUSED); CHECK(strstr(why, "verif"));
    }
    CHECK(!buildCommand("light", 1, 1, b, 20));
    set("RUNNING"); CHECK(!commandDone("pause", -1, st)); CHECK(commandDone("resume", -1, st)); CHECK(!commandDone("stop", -1, st));
    CHECK(commandDone("speed", 2, st)); CHECK(commandDone("light", 1, st)); CHECK(!commandDone("light", 0, st));
    set("PAUSE"); CHECK(commandDone("pause", -1, st)); set("FAILED"); CHECK(commandDone("stop", -1, st));
  }
  uint8_t hi[80]; printerCamHello("12345678", hi);
  CHECK(hi[0] == 0x40 && hi[4] == 0 && hi[5] == 0x30 && !memcmp(hi + 16, "bblp\0", 5) && !memcmp(hi + 48, "12345678\0", 9) && hi[79] == 0);
  uint8_t hd[16] = {0x4e, 0x0a, 0x02, 0}; CHECK(printerCamSize(hd) == 133710);
  hd[3] = 1; CHECK(!printerCamSize(hd)); uint8_t z[16] = {}; CHECK(!printerCamSize(z));
  {
    JsonDocument s2, m2, o2; Watch w2; std::vector<std::string> e2; auto a2 = [&](const char* t) { e2.push_back(t); };
    auto hms = [&](const char* h) { deserializeJson(m2, std::string(R"({"print":{"command":"push_status","gcode_state":"IDLE","hms":)") + h + "}}");
      applyReport(s2, m2); o2.clear(); buildSummary(s2, o2.to<JsonObject>()); watchEvents(w2, s2, a2); };
    const char* N = R"([{"attr":83887360,"code":65585}])";
    hms("[]"); size_t base = e2.size();
    hms(N); CHECK(o2["errors"].size() == 0); CHECK(o2["notices"][0] == "0500-0500-0001-0031"); CHECK(e2.size() == base + 1);
    for (int i = 0; i < 5; i++) { hms("[]"); hms(N); }
    CHECK(e2.size() == base + 1);                                 // flicker is listed once
    hms(R"([{"attr":83887360,"code":65585},{"attr":50331904,"code":65543}])");
    CHECK(o2["errors"].size() == 1); CHECK(o2["errors"][0] == "0300-0100-0001-0007"); CHECK(!e2.back().find("Health message 0300-0100-0001-0007: "));
    hms(N); CHECK(e2.back() == "Health message cleared"); CHECK(o2["errors"].size() == 0);
  }
  {
  for (int i = 0; i < NET_CAMS; i++) CHECK(netSlot(netCam(i)) == i);
    { char w[33]; CHECK(basicPassword("Basic Y2FtOnNlY3JldDEyMw==", w, sizeof(w)) && !strcmp(w, "secret123")); CHECK(!basicPassword("Basic Y2Ft", w, sizeof(w)));
      CHECK(basicPassword("Basic cmhpem9tZTowMTIzNDU2Nzg5YWJjZGVmMDEyMzQ1Njc4OWFiY2RlZg==", w, sizeof(w)) && !strcmp(w, "0123456789abcdef0123456789abcdef"));
      CHECK(!basicPassword("Bearer x", w, sizeof(w)) && !basicPassword("Basic Y2F!", w, sizeof(w)) && !basicPassword("Basic AAAA", w, sizeof(w)) && !basicPassword("Basic Y2FtOnNlY3JldDEyMw==", w, 9));
      CHECK(!basicPassword(("Basic " + std::string(400, 'Y')).c_str(), w, sizeof(w)) && !basicPassword("Basic ", w, sizeof(w))); }
    {                                                   // network cameras' passwords stay with their address
      char was[NET_CAMS][22] = {"192.168.1.60", "192.168.1.9", "", ""}, now[NET_CAMS][22] = {"192.168.1.9", "192.168.1.50", "192.168.1.60", ""};
      CamPasswords old = {{"first one", "second one", "", ""}}, none = {{"", "", "", ""}}, typed = {{"", "new here", "changed", "no address"}};
      CamPasswords r = camPasswords(was, old, now, none);
      CHECK(!strcmp(r.p[0], "second one") && !r.p[1][0] && !strcmp(r.p[2], "first one") && !r.p[3][0]);
      r = camPasswords(was, old, now, typed);
      CHECK(!strcmp(r.p[0], "second one") && !strcmp(r.p[1], "new here") && !strcmp(r.p[2], "changed") && !r.p[3][0]);
    }
    for (int c : {0, 1, 3, 7, -1}) CHECK(netSlot(c) == -1);
    SnapPlan p; bool on[CAM_IDS] = {false, true, true, true, false, false, false};
    int n[CAM_IDS] = {0}; uint32_t t = 0xFFFFF000u;                 // across the clock wrap
    for (int i = 0; i < 600; i++, t += 100) { int c = p.pick(on, t); if (c > 0) { n[c]++; p.done(c, t, c != 2); } }   // one minute
    CHECK(n[1] == 6); CHECK(n[3] == 3); CHECK(n[2] == 2); CHECK(!n[4]);
    bool none[CAM_IDS] = {false}; CHECK(p.pick(none, t) == -1);
    CHECK(SnapPlan().pick(on, t + 30u * 86400000u) > 0);                                  // 30 days later, with a fresh plan
  }
  {
    CHECK(!strcmp(wifiWhy(201), "not_found") && !strcmp(wifiWhy(15), "password") && !strcmp(wifiWhy(202), "password") && !*wifiWhy(8) && !*wifiWhy(0));
    CHECK(!needsCode("01S00A", "192.168.1.50", "01S00A", "192.168.1.50", "12345678") && needsCode("01S00A", "192.168.1.60", "01S00A", "192.168.1.50", "12345678"));
    CHECK(needsCode("01S00B", "192.168.1.50", "01S00A", "192.168.1.50", "12345678") && needsCode("01S00A", "192.168.1.50", "01S00A", "192.168.1.50", ""));
    JsonDocument s; s["print"]["subtask_name"] = "Owl"; CHECK(samePrint("Owl", s) && samePrint("", s) && !samePrint("Clip", s)); s.clear(); CHECK(samePrint("Owl", s));
    JsonDocument a, o; deserializeJson(a, R"x({"print":{"gcode_state":"IDLE"},"info":{"module":[{"name":"esp32","product_name":""},{"name":"ota","product_name":"Bambu Lab A1 mini"},{"name":"ams_f1/0","product_name":"AMS Lite (1)"}]}})x");
    buildSummary(a, o.to<JsonObject>()); CHECK(o["model"] == "Bambu Lab A1 mini"); a["info"]["module"][1]["product_name"] = ""; o.clear(); buildSummary(a, o.to<JsonObject>()); CHECK(o["model"].isNull());
  }
  {
    JsonDocument s3, m3, o3; Watch w3; std::vector<std::string> e3;
    deserializeJson(m3, R"({"print":{"command":"push_status","gcode_state":"RUNNING","hms":[{"attr":83887360,"code":65543}]}})");
    CHECK(!refusalShown(s3)); applyReport(s3, m3); CHECK(refusalShown(s3)); buildSummary(s3, o3.to<JsonObject>()); CHECK(o3["errors"].size() == 0);
    watchEvents(w3, s3, [&](const char* t) { e3.push_back(t); }); CHECK(e3.size() == 1);
  }
  LongPress lp; bool fired = false;
  for (uint32_t t = 0; t < 60000; t += 5) fired |= lp.update(true, t, 8000);
  CHECK(!fired);                                                  // stuck low from power-up
  for (uint32_t t = 0; t < 2000; t++) { lp.update(false, t, 8000); fired |= lp.update(true, t, 8000); }
  CHECK(!fired);                                                  // short glitches, odd and even times
  uint32_t t0 = 0xFFFFF000u; lp.update(false, t0, 8000); lp.update(true, t0, 8000);
  CHECK(!lp.update(true, t0 + 7999, 8000)); CHECK(lp.update(true, t0 + 8000, 8000));   // clock wrap
  CHECK(!lp.update(true, t0 + 20000, 8000));                      // once per press

  std::string n = "NOTIFY * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nLocation: 192.168.1.50\r\n"
    "NT: urn:bambulab-com:device:3dprinter:1\r\nUSN: 0300AA000000000\r\nDevModel.bambu.com: N1\r\n"
    "DevName.bambu.com: My:Printer\r\nDevSignal.bambu.com: -50\r\nDevVersion.bambu.com: 01.09.00.00\r\n\r\n";
  Announcement a;
  CHECK(parseAnnouncement(n.data(), n.size(), a));
  CHECK(!strcmp(a.ip, "192.168.1.50")); CHECK(!strcmp(a.name, "My:Printer")); CHECK(a.signal == -50);
  for (size_t i = 0; i < n.size(); i++) parseAnnouncement(n.data(), i, a);      // truncated packets
  std::string longv = "NT: bambulab\nUSN: " + std::string(5000, 'A') + "\nLocation: 1.2.3.4\n";
  parseAnnouncement(longv.data(), longv.size(), a);
  CHECK(strlen(a.serial) == 20);
  std::string other = "NT: upnp:rootdevice\r\nUSN: 0300AA000000000\r\nLocation: 1.2.3.4\r\n";
  CHECK(!parseAnnouncement(other.data(), other.size(), a));

  JsonDocument s, m;
  deserializeJson(m, R"({"print":{"command":"push_status","gcode_state":"RUNNING","stg_cur":54,"nozzle_temper":219.97,
    "chamber_temper":5,"cooling_fan_speed":"15","wifi_signal":"-50dBm","lights_report":[{"node":"chamber_light","mode":"on"}],
    "ams":{"tray_now":"1","ams":[{"id":"0","tray":[{"id":"0","tray_type":"PLA"},{"id":"1","tray_type":"PETG"}]}]}}})");
  CHECK(applyReport(s, m));
  deserializeJson(m, R"({"print":{"command":"push_status","msg":1,"nozzle_temper":221,"print_error":50364419,
    "hms":[{"attr":50331904,"code":65543}],"ams":{"ams":[{"id":"0","tray":[{"id":"1","tray_type":"ABS"}]}]}}})");
  CHECK(applyReport(s, m));
  CHECK(s["print"]["gcode_state"] == "RUNNING");
  CHECK(s["print"]["ams"]["ams"][0]["tray"].size() == 2);
  CHECK(s["print"]["ams"]["ams"][0]["tray"][0]["tray_type"] == "PLA");
  CHECK(s["print"]["ams"]["ams"][0]["tray"][1]["tray_type"] == "ABS");
  JsonDocument o; buildSummary(s, o.to<JsonObject>());
  CHECK(o["stage"] == "Stage 54"); CHECK(o["fans"]["part"] == 100); CHECK(o["wifi_dbm"] == -50);
  CHECK(o["temps"]["chamber"].isNull()); CHECK(o["light"] == "on"); CHECK(o["errors"].size() == 2);
  CHECK(o["errors"][0] == "0300-8003"); CHECK(o["errors"][1] == "0300-0100-0001-0007");
  Watch w; std::vector<std::string> ev; auto add = [&](const char* t) { ev.push_back(t); };
  watchEvents(w, s, add); size_t first = ev.size(); CHECK(first == 4);
  watchEvents(w, s, add); CHECK(ev.size() == first);
  deserializeJson(m, R"({"print":{"command":"push_status","hms":[]}})"); applyReport(s, m);
  CHECK(s["print"]["hms"].size() == 0);
  deserializeJson(m, R"({"print":{"command":"gcode_line","nozzle_temper":1}})"); CHECK(!applyReport(s, m));
  JsonDocument e, eo; buildSummary(e, eo.to<JsonObject>()); CHECK(eo.size() == 0);
  deserializeJson(m, R"({"print":"x","info":[1]})"); CHECK(!applyReport(e, m));

  if (argc > 1) {                                  // optional: replay a probe capture
    std::ifstream f(argv[1]); std::string line; JsonDocument st; Watch rw; int used = 0, total = 0;
    while (std::getline(f, line)) {
      JsonDocument rec, msg; deserializeJson(rec, line);
      if (deserializeJson(msg, rec["payload"].as<const char*>())) { bad++; continue; }
      total++; used += applyReport(st, msg);
      watchEvents(rw, st, [](const char* t) { std::cerr << "event: " << t << "\n"; });
    }
    JsonDocument so; buildSummary(st, so.to<JsonObject>());
    CHECK(used == total); CHECK(so["layers"].as<int>() > 0); CHECK(so["modules"].size() > 0);
    if (argc > 2) { std::ofstream(argv[2]) << [&]{ std::string x; JsonDocument d; d["summary"]=so; d["raw"]=st; serializeJson(d,x); return x; }(); }
    std::cerr << "replayed " << total << " messages, summary " << measureJson(so) << " bytes, raw " << measureJson(st) << "\n";
  }
  {
    // table: two health codes sharing a text, two error codes
    std::string d = "BRE1"; auto u = [&](uint32_t v) { for (int i = 0; i < 4; i++) d += (char)(v >> 8 * i); };
    u(2); u(2);
    u(0x05000500); u(0x00010002); u(0); u(0x07FF2000); u(0x00020001); u(5);
    u(0x03004000); u(0); u(0x07FF8011); u(5);
    d += std::string("Oops\0No filament, load some\0", 28);
    ErrorTable tb(d.data(), d.size()), none, cut(d.data(), d.size() - 1), small(d.data(), 20), junk("XXXXXXXXXXXXXXXX", 16);
    CHECK(tb.count() == 4 && !none.count() && !cut.count() && !small.count() && !junk.count());
    CHECK(!strcmp(tb.error(0x07FF8011), "No filament, load some") && !strcmp(tb.health(0x07FF2000, 0x00020001), "No filament, load some"));
    CHECK(!strcmp(tb.error(0x03004000), "Oops") && !tb.error(0x07FF8012) && !tb.error(0) && !tb.health(0x07FF2000, 0x00020002) && !tb.health(0xFFFFFFFF, 1));
    CHECK(strstr(describeError(nullptr, 0x07FF8011), "out of filament")); CHECK(strstr(describeError(&tb, 0x07001234), "Filament or AMS")); CHECK(strstr(describeHealth(&none, 0x99000000, 1), "No description"));
    JsonDocument s, o, m; std::vector<std::string> ev; Watch w; auto add = [&](const char* x) { ev.push_back(x); };
    s["print"]["gcode_state"] = "PAUSE"; s["print"]["print_error"] = 0x07FF8011;
    s["print"]["hms"][0]["attr"] = 0x07FF2000; s["print"]["hms"][0]["code"] = 0x00020001;
    s["print"]["hms"][1]["attr"] = 0x05000500; s["print"]["hms"][1]["code"] = 0x00010031;
    buildSummary(s, o.to<JsonObject>(), &tb);
    CHECK(o["errors"].size() == 2 && o["faults"].size() == 2 && o["notices"].size() == 1);
    CHECK(o["faults"][0]["code"] == "07FF-8011" && o["faults"][1]["code"] == "07FF-2000-0002-0001" && o["faults"][0]["text"] == "No filament, load some");
    watchEvents(w, s, add, &tb); auto has = [&](const char* x) { int n = 0; for (auto& e : ev) n += e == x; return n; };
    CHECK(has("Error 07FF-8011: No filament, load some") == 1 && has("Health message 07FF-2000-0002-0001: No filament, load some") == 1);
    size_t n = ev.size(); watchEvents(w, s, add, &tb); CHECK(ev.size() == n);
    s["print"]["hms"][2]["attr"] = 0x05000500; s["print"]["hms"][2]["code"] = 0x00010002;          // a second one is reported too
    watchEvents(w, s, add, &tb); CHECK(ev.size() == n + 1 && has("Health message 0500-0500-0001-0002: Oops") == 1);
    for (int i = 0; i < 20; i++) { s["print"]["hms"][i]["attr"] = 0x0C000000 + i; s["print"]["hms"][i]["code"] = 1; }
    watchEvents(w, s, add, &tb); CHECK(ev.size() == n + 9);                                        // bounded
    s["print"].remove("hms"); s["print"]["print_error"] = 0; watchEvents(w, s, add, &tb);
    CHECK(has("Health message cleared") == 1 && has("Error cleared") == 1);
  }
  {
    PauseClock p; p.update("", 0); CHECK(!p.primed);
    p.update("RUNNING", 1000); p.update("PAUSE", 5000); p.update("PAUSE", 9000);
    CHECK(p.paused && p.fromStart && p.count == 1 && p.seconds(65000) == 60);
    p.update("RUNNING", 70000); CHECK(!p.paused && p.seconds(80000) == 0);
    p.update("PAUSE", 0xFFFFFC18u); CHECK(p.count == 2 && p.seconds(2000) == 3);             // millis() wraps
    p.update("RUNNING", 3000); p.update("FINISH", 4000); p.update("PREPARE", 5000); p.update("PAUSE", 6000); CHECK(p.count == 1);
    PauseClock q; q.update("PAUSE", 100); CHECK(q.paused && !q.fromStart && q.count == 1);
  }
  {
    { PlateGuard e; e.update("IDLE", 0); e.dirty = true; e.looksEmpty(); CHECK(!e.dirty && !e.clean && e.seenEmpty); e.markClean(); CHECK(e.clean && !e.seenEmpty);   // the camera never says "clean"
      e.dirty = true; e.clean = false; e.looksEmpty(); e.update("PREPARE", 0); CHECK(!e.seenEmpty && !e.clean); e.looksEmpty(); CHECK(!e.seenEmpty); }
    typedef PlateGuard G; G g;
    CHECK(g.update("", 0) == G::NONE && !g.primed); CHECK(g.update("IDLE", 0) == G::NONE);
    CHECK(g.update("RUNNING", 0) == G::NONE); CHECK(g.update("FINISH", 0) == G::NONE && !g.dirty);      // calibration
    g.update("PREPARE", 0); g.update("RUNNING", 1); g.update("PAUSE", 1); g.update("RUNNING", 90); CHECK(!g.dirty);
    CHECK(g.update("FINISH", 90) == G::FINISHED && g.dirty); CHECK(g.update("FINISH", 90) == G::NONE); CHECK(g.update("IDLE", 90) == G::NONE && g.dirty);
    CHECK(g.update("RUNNING", 90) == G::STARTED_DIRTY && g.dirty);                                      // still the old layer number
    CHECK(g.update("RUNNING", 90) == G::NONE && g.dirty); CHECK(g.update("RUNNING", 0) == G::NONE && g.dirty);
    CHECK(g.update("RUNNING", 1) == G::NONE && g.dirty); CHECK(g.update("RUNNING", 2) == G::CLEARED && !g.dirty);
    CHECK(g.update("FAILED", 2) == G::FINISHED && g.dirty);
    g.dirty = false; CHECK(g.update("PREPARE", 2) == G::NONE); g.update("RUNNING", 0); CHECK(g.update("FAILED", 0) == G::NONE && !g.dirty);   // stopped before layer 1
    g.update("RUNNING", 0); g.update("RUNNING", 1); CHECK(g.update("IDLE", 1) == G::FINISHED);
    G h; h.update("RUNNING", 50); CHECK(h.update("FINISH", 50) == G::FINISHED);                         // hub started during the print
    G k; k.dirty = true; CHECK(k.update("FINISH", 50) == G::NONE && k.dirty); CHECK(k.update("PREPARE", 0) == G::STARTED_DIRTY);
    G c; c.markClean(); CHECK(!c.clean); c.seen(1000); c.update("IDLE", 0); CHECK(!c.clean); c.markClean(); CHECK(c.clean);      // unknown until someone says so
    c.seen(180900); c.update("IDLE", 0); CHECK(c.clean); c.seen(361000); CHECK(!c.clean);                 // a print may have been missed
    c.markClean(); CHECK(c.update("PREPARE", 0) == G::NONE && !c.clean); c.markClean(); CHECK(!c.clean);
    c.update("FAILED", 0); CHECK(!c.clean && !c.dirty);                                                  // stopped before layer 1: look at the plate
    c.markClean(); CHECK(c.clean); c.update("RUNNING", 0); c.update("RUNNING", 1); c.update("RUNNING", 9); c.update("FINISH", 9); CHECK(c.dirty && !c.clean);
    c.markClean(); CHECK(c.clean && !c.dirty); c.seen(0xFFFFFFF0u); c.markClean(); c.seen(100); CHECK(c.clean);
  }
  {
    JsonDocument s, o; s["print"]["gcode_state"] = "RUNNING"; s["print"]["subtask_name"] = "auto_cali_for_user_param.gcode";
    const char* e = checkCommand("pause", -1, s); CHECK(e && strstr(e, "calibrating"));
    CHECK(checkCommand("stop", -1, s) && checkCommand("speed", 2, s)); CHECK(!checkCommand("light", 1, s));
    buildSummary(s, o.to<JsonObject>()); CHECK(o["calibrating"] == true);
    s["print"]["gcode_state"] = "PAUSE"; CHECK(!checkCommand("resume", -1, s));                       // a way out if it did pause
    // The printer paused itself and asks something: only its own screen answers. Stop still works.
    s["print"]["subtask_name"] = "Clip"; buildSummary(s, o.to<JsonObject>()); CHECK(o["asking"].isNull());
    s["print"]["print_error"] = 0x07FF8007; e = checkCommand("resume", -1, s); CHECK(e && strstr(e, "its screen"));
    CHECK(!checkCommand("stop", -1, s) && !checkCommand("light", 1, s)); buildSummary(s, o.to<JsonObject>()); CHECK(o["asking"] == true);
    s["print"]["print_error"] = 0; CHECK(!checkCommand("resume", -1, s));                             // cleared at the printer
    s["print"]["print_error"] = 0x07FF8007; s["print"]["gcode_state"] = "RUNNING"; buildSummary(s, o.to<JsonObject>()); CHECK(o["asking"].isNull());
    s["print"]["print_error"] = 0;
    s["print"]["gcode_state"] = "FINISH"; CHECK(!isCalibration(s));
    s["print"]["gcode_state"] = "RUNNING"; s["print"]["subtask_name"] = "Clip"; s["print"]["gcode_file"] = "Clip.gcode.3mf";
    CHECK(!checkCommand("pause", -1, s) && !checkCommand("stop", -1, s)); buildSummary(s, o.to<JsonObject>()); CHECK(o["calibrating"].isNull());
  }
  {
    CHECK(lanOnlyMode("lan") == MODE_ON && lanOnlyMode("LAN") == MODE_ON && lanOnlyMode("farm") == MODE_ON && lanOnlyMode("cloud") == MODE_OFF);
    CHECK(lanOnlyMode("") == MODE_UNKNOWN && lanOnlyMode("other") == MODE_UNKNOWN);
    LanGate g; g.update(MODE_UNKNOWN, false, 0); CHECK(!g.blocked); g.update(MODE_ON, false, 1); CHECK(!g.blocked);
    g.update(MODE_OFF, true, 1000); g.update(MODE_OFF, true, 8999); CHECK(!g.blocked); g.update(MODE_OFF, true, 9000); CHECK(g.blocked);
    g.update(MODE_UNKNOWN, false, 99999); CHECK(g.blocked); g.update(MODE_ON, false, 100000); CHECK(!g.blocked);
    g.update(MODE_OFF, true, 0xFFFFF000u); g.update(MODE_ON, true, 0xFFFFF800u); g.update(MODE_OFF, true, 0xFFFFFF00u); g.update(MODE_OFF, true, 5000); CHECK(!g.blocked);
    g.update(MODE_OFF, true, 8000); CHECK(g.blocked); LanGate h; h.update(MODE_OFF, false, 5); CHECK(h.blocked);
    JsonDocument s; CHECK(developerMode(s) == MODE_UNKNOWN);
    s["print"]["flag3"] = 1794719; CHECK(developerMode(s) == MODE_OFF); s["print"]["flag3"] = 1794703; CHECK(developerMode(s) == MODE_ON);   // A1 mini, both seen
    s["print"]["fun"] = "3EC1AFFF9CFF"; CHECK(developerMode(s) == MODE_OFF);                          // "fun" decides when it is there
    s["print"]["flag3"] = 1794719; s["print"]["fun"] = "3EC18FFF9CFF"; CHECK(developerMode(s) == MODE_ON);
    s["print"]["fun"] = "xyz"; CHECK(developerMode(s) == MODE_OFF); s["print"]["fun"] = ""; CHECK(developerMode(s) == MODE_OFF);
    s["print"]["flag3"] = "text"; CHECK(developerMode(s) == MODE_UNKNOWN);
  }
  {                                                                        // plate warning: gone a minute into the first layer
    PlateGuard g; g.dirty = true; g.update("FINISH", 60, PlateGuard::OTHER, 1000);
    CHECK(g.update("RUNNING", 60, PlateGuard::OTHER, 2000) == PlateGuard::STARTED_DIRTY); CHECK(g.update("RUNNING", 60, PlateGuard::PRINTING, 3000) == PlateGuard::NONE);
    CHECK(g.update("RUNNING", 60, PlateGuard::PRINTING, 90000) == PlateGuard::NONE && g.dirty);              // the last print's layer number doesn't count
    CHECK(g.update("RUNNING", 0, PlateGuard::OTHER, 400000) == PlateGuard::NONE && g.dirty); CHECK(g.update("RUNNING", 1, PlateGuard::OTHER, 410000) == PlateGuard::NONE && g.dirty);
    CHECK(g.update("RUNNING", 1, PlateGuard::PRINTING, 420000) == PlateGuard::NONE && g.dirty); CHECK(g.update("RUNNING", 1, PlateGuard::PRINTING, 479000) == PlateGuard::NONE && g.dirty);
    CHECK(g.update("RUNNING", 1, PlateGuard::PRINTING, 480001) == PlateGuard::CLEARED && !g.dirty); CHECK(g.update("FAILED", 1, PlateGuard::OTHER, 500000) == PlateGuard::FINISHED && g.dirty);
    CHECK(g.update("RUNNING", 1, PlateGuard::OTHER, 600000) == PlateGuard::STARTED_DIRTY); CHECK(g.update("FAILED", 1, PlateGuard::OTHER, 700000) == PlateGuard::NONE && g.dirty);   // failed while leveling: still not clean
    typedef PlateGuard G; const G::Phase O = G::OTHER, L = G::LEVELING, P = G::PRINTING;
    G h; h.dirty = true; h.update("FINISH", 60, O, 1); h.update("RUNNING", 60, O, 1000); h.update("RUNNING", 60, L, 200000); CHECK(h.update("RUNNING", 60, L, 290000) == G::NONE && h.dirty);
    CHECK(h.update("RUNNING", 60, O, 300000) == G::NONE); CHECK(h.update("RUNNING", 60, O, 314000) == G::NONE && h.dirty); CHECK(h.update("RUNNING", 60, O, 315001) == G::CLEARED && !h.dirty);   // past leveling
    CHECK(h.update("FAILED", 0, O, 320000) == G::NONE && !h.dirty && !h.clean);                                // nothing printed: look at the plate
    G k; k.dirty = true; k.update("FINISH", 60, O, 1); k.update("RUNNING", 60, O, 1000); k.update("RUNNING", 60, L, 200000); k.update("RUNNING", 60, O, 260000);
    CHECK(k.update("FAILED", 60, O, 262000) == G::NONE && k.dirty); CHECK(k.update("FAILED", 60, O, 900000) == G::NONE && k.dirty);       // leveling failed: the 23 December crash
    k.update("RUNNING", 60, O, 910000); CHECK(k.update("RUNNING", 60, O, 990000) == G::NONE && k.dirty);       // the next print starts from the beginning
    JsonDocument q; q["print"]["gcode_state"] = "RUNNING"; q["print"]["stg_cur"] = 1; CHECK(G::phase(q) == L); q["print"]["stg_cur"] = 0; CHECK(G::phase(q) == P); q["print"]["stg_cur"] = 14; CHECK(G::phase(q) == O);
    q["print"]["stg_cur"] = 1; q["print"]["subtask_name"] = "auto_cali_for_user_param.gcode"; q["print"]["gcode_file"] = "auto_cali_for_user_param.gcode"; CHECK(G::phase(q) == O);
  }
  {                                                                        // pause at a layer
    JsonDocument s; JsonObject p = s["print"].to<JsonObject>(); PauseAt a;
    auto at = [&](const char* st, int stage, int layer) { p["gcode_state"] = st; p["stg_cur"] = stage; p["layer_num"] = layer; };
    p["subtask_name"] = "Owl"; p["total_layer_num"] = 100; at("IDLE", 0, 0); CHECK(a.set(50, s)); CHECK(a.update(s, 1) == PauseAt::NONE);
    at("RUNNING", 0, 10); CHECK(a.set(10, s) && a.set(101, s) && a.set(1, s) && a.set(0, s) && !a.layer); CHECK(!a.set(50, s));
    CHECK(a.update(s, 1) == PauseAt::NONE); at("RUNNING", 0, 49); CHECK(a.update(s, 2) == PauseAt::NONE); at("PAUSE", 0, 50); CHECK(a.update(s, 3) == PauseAt::NONE);
    at("RUNNING", 0, 50); CHECK(a.update(s, 4) == PauseAt::SEND); at("RUNNING", 0, 51); CHECK(a.update(s, 4) == PauseAt::SEND);
    at("RUNNING", 0, 60); CHECK(a.update(s, 5) == PauseAt::MISSED);                        // never late
    at("FINISH", 0, 60); CHECK(a.update(s, 6) == PauseAt::OVER); a.clear(); CHECK(a.update(s, 7) == PauseAt::NONE);
    at("RUNNING", 2, 180); CHECK(!a.set(50, s) && !a.below);                                // heating: 180 is the last print's
    CHECK(a.update(s, 1000) == PauseAt::NONE); at("RUNNING", 0, 180); CHECK(a.update(s, 2000) == PauseAt::NONE); at("RUNNING", 0, 1); CHECK(a.update(s, 3000) == PauseAt::NONE);
    at("RUNNING", 0, 50); CHECK(a.update(s, 4000) == PauseAt::SEND);
    PauseAt b; b.layer = 50; strcpy(b.job, "Owl"); at("RUNNING", 0, 50); CHECK(b.update(s, 1000) == PauseAt::NONE); CHECK(b.update(s, 32000) == PauseAt::MISSED);   // hub restarted, layer went by
    PauseAt c; c.layer = 50; strcpy(c.job, "Owl"); at("RUNNING", 0, 48); c.update(s, 1); at("RUNNING", 0, 50); CHECK(c.update(s, 2) == PauseAt::SEND);
    p["subtask_name"] = "Next"; CHECK(c.update(s, 3) == PauseAt::OVER); p["subtask_name"] = "auto_cali_for_user_param.gcode"; at("RUNNING", 0, 0); PauseAt d; CHECK(d.set(5, s));
    // After a gap in the reports, or a hub restart: never late, and never another print of the same name.
    p["subtask_name"] = "Owl"; const uint32_t M20 = 1200000;
    auto now = [&](PauseAt& x, const char* st, int layer, uint32_t t) { at(st, 0, layer); return x.update(s, t); };
    { PauseAt x; at("RUNNING", 0, 48); CHECK(!x.set(50, s)); CHECK(now(x, "RUNNING", 49, 1000) == PauseAt::NONE); CHECK(now(x, "RUNNING", 51, M20) == PauseAt::MISSED); }
    { PauseAt x; at("RUNNING", 0, 48); CHECK(!x.set(50, s)); CHECK(now(x, "RUNNING", 49, 1000) == PauseAt::NONE); CHECK(now(x, "RUNNING", 50, 9000) == PauseAt::SEND); }        // 8 s between reports is normal
    { PauseAt x; at("RUNNING", 0, 30); CHECK(!x.set(50, s) && x.low == 30); CHECK(now(x, "RUNNING", 30, 1000) == PauseAt::NONE); CHECK(now(x, "RUNNING", 5, M20) == PauseAt::OVER); }
    { PauseAt x; at("RUNNING", 0, 30); CHECK(!x.set(50, s)); CHECK(now(x, "RUNNING", 31, 1000) == PauseAt::NONE); CHECK(now(x, "PREPARE", 31, M20) == PauseAt::OVER); }
    auto saved = [&](int low) { PauseAt x; x.layer = 50; x.low = low; strcpy(x.job, "Owl"); return x; };
    { PauseAt x = saved(30); CHECK(now(x, "RUNNING", 5, 1000) == PauseAt::OVER); }
    { PauseAt x = saved(2); CHECK(now(x, "RUNNING", 2, 1000) == PauseAt::NONE); CHECK(now(x, "RUNNING", 3, 2000) == PauseAt::NONE); CHECK(now(x, "RUNNING", 50, 3000) == PauseAt::SEND); }
    { PauseAt x = saved(30); p.remove("subtask_name"); CHECK(now(x, "RUNNING", 0, 1000) == PauseAt::NONE && x.layer == 50); p["subtask_name"] = "Owl"; CHECK(now(x, "RUNNING", 31, 2000) == PauseAt::NONE); }   // a first report without the name
  }
  std::cout << ok << " passed, " << bad << " failed\n";
  return bad != 0;
}
