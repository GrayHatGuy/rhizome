// Draws the screen's pages from example data and checks what must fit. With a folder as argument it writes them as pictures (PPM).
#include <fstream>
#include <iostream>
#include <vector>
#include "screen_core.h"
using namespace scr;
static int ok = 0, bad = 0;
#define CHECK(x) do { if (x) ok++; else { bad++; std::cout << "FAILED line " << __LINE__ << ": " #x "\n"; } } while (0)

struct Shot {
  std::vector<uint8_t> px;
  Grid g;
  Shot(int w, int h) : px(w * h + 64, 0xAA), g{px.data(), w, h} {}
  int count(uint8_t c) { int n = 0; for (int i = 0; i < g.w * g.h; i++) n += px[i] == c; return n; }
  bool inside() { for (int i = 0; i < 64; i++) if (px[g.w * g.h + i] != 0xAA) return false; return true; }
  // Is this text there, in any colour, at normal size?
  bool shows(const std::string& s) {
    std::vector<uint8_t> t(CW * s.size() * CH); Grid k{t.data(), (int)(CW * s.size()), CH}; k.clear(); k.text(0, 0, s, 1);
    for (int y = 0; y + CH <= g.h; y++) for (int x = 0; x + k.w <= g.w; x++) {
      bool same = true;
      for (int j = 0; same && j < CH; j++) for (int i = 0; same && i < k.w; i++) { uint8_t c = px[(y + j) * g.w + x + i]; same = (c != BLACK && c != EMPTY) == (t[j * k.w + i] != 0); }
      if (same) return true;
    }
    return false;
  }
  void save(const std::string& path, int scale) {
    static const uint8_t C[COLORS][3] = {{0, 0, 0}, {207, 218, 211}, {138, 155, 145}, {95, 215, 135}, {255, 179, 92}, {255, 122, 112}, {43, 58, 50}};
    std::ofstream f(path, std::ios::binary); f << "P6\n" << g.w * scale << " " << g.h * scale << "\n255\n";
    for (int y = 0; y < g.h * scale; y++) for (int x = 0; x < g.w * scale; x++) f.write((const char*)C[px[y / scale * g.w + x / scale]], 3);
  }
};

int main(int argc, char** argv) {
  std::string dir = argc > 1 ? argv[1] : "";
  auto run = [&](const char* name, const char* json, uint8_t page, std::vector<std::string> must, uint32_t step = 0) {
    JsonDocument d; CHECK(!deserializeJson(d, json));
    int sizes[][3] = {{120, 64, 4}, {160, 85, 3}, {160, 80, 3}, {120, 67, 4}, {160, 120, 2}};
    for (auto& z : sizes) {
      Shot s(z[0], z[1]); draw(s.g, d, page, step); CHECK(s.inside());
      if (z[1] < 80 && strcmp(name, "setup")) {      // the code may be in two colours, a line of text not
        // two-colour OLEDs: nothing lit crosses from the top band into the rest
        bool cut = false;
        for (int x = 0; x < z[0]; x++) { uint8_t u = s.px[(BAND - 1) * z[0] + x], v = s.px[BAND * z[0] + x]; cut |= u != BLACK && u != EMPTY && v != BLACK && v != EMPTY; }
        if (cut) std::cout << name << " " << z[0] << "x" << z[1] << " is cut by the colour band\n";
        CHECK(!cut);
      }
      for (auto& m : must) { bool there = s.shows(plain(m.c_str())); if (!there) std::cout << name << " " << z[0] << "x" << z[1] << " lacks \"" << m << "\"\n"; CHECK(there); }
      if (!dir.empty()) s.save(dir + "/" + name + "_" + std::to_string(z[0]) + "x" + std::to_string(z[1]) + ".ppm", z[2]);
    }
  };
#define HUBJ R"("hub":{"ip":"192.168.1.50","dbm":-51,"version":"1.5.0","board":"tdisplay_s3","uptime_min":1523,"heap_kb":165})"
#define ON R"({"link":{"state":"online"},)" HUBJ ","
  run("printing", ON R"("printer":{"state":"RUNNING","stage":"Printing","progress":42,"remaining_min":73,"layer":95,"layers":180,"job":"Passthrough_PC4-M10_Inside, Front"}})", STATUS,
      {"Connected", "-51dBm", "Printing", "Passthrough_PC4-M10", "1h13m left", "95/180", "192.168.1.50"});
  run("full", ON R"("printer":{"state":"RUNNING","stage":"Heatbed preheating","progress":100,"remaining_min":1439,"layer":1280,"layers":1280,"job":"x"}})", STATUS, {"Connected", "192.168.1.50", "23h59m", "1280/1280"});
  run("prepare", ON R"("printer":{"state":"PREPARE","stage":"Auto bed leveling","progress":0,"prepare_pct":40,"job":"Basket"}})", STATUS, {"File 40%", "Basket"});
  run("paused", ON R"("printer":{"state":"PAUSE","progress":61,"remaining_min":20,"layer":5,"layers":90,"job":"Basket","pause":{"seconds":3900}}})", STATUS, {"Paused", "1h05m", "20m left"});
  run("reconnected", ON R"("printer":{"plate_clean":true}})", STATUS, {"the plate"});            // nothing heard from the printer yet: not ready
  run("ready", ON R"("printer":{"state":"FINISH","progress":100,"plate_clean":true,"job":"chipmunks"}})", STATUS, {"to print", "Finished", "chipmunks"});
  run("plate", ON R"("printer":{"state":"FINISH","plate":"dirty","job":"chipmunks"}})", STATUS, {"not clean", "Finished"});
  run("check", ON R"("printer":{"state":"IDLE"}})", STATUS, {"the plate", "Idle"});
  run("error", ON R"("printer":{"state":"FAILED","faults":[{"code":"0300-4002","text":"The Z axis is blocked. Clean the plate."}]}})", STATUS, {"The Z axis is bloc", "Stopped"});
  run("errornumber", ON R"("printer":{"state":"RUNNING","progress":3,"faults":[{"code":"0300-4002","text":""}]}})", STATUS, {"0300-4002"});
  run("offline", R"({"link":{"state":"unreachable"},)" HUBJ "}", STATUS, {"Printer is off?", "Can't reach printer", "192.168.1.50"});
  run("lanoff", R"({"link":{"state":"lan_off"},)" HUBJ "}", STATUS, {"LAN Only is off", "Needs LAN Only mode"});
  run("nowifi", R"({"link":{"state":"no_wifi"},"hub":{"ip":""}})", STATUS, {"No Wi-Fi", "Looking for Wi-Fi", "No address"});
  run("noprinter", R"({"link":{"state":"unconfigured"},)" HUBJ "}", STATUS, {"No printer yet", "Open the page below"});
  run("camera", R"({"link":{"state":"camera"},)" HUBJ "}", STATUS, {"Camera only", "Open the page below"});
  run("setup", R"({"link":{"state":"unconfigured"},"hub":{"setup":{"ssid":"Rhizome-A1B2","password":"abcd2345efgh","ip":"192.168.4.1"}}})", STATUS, {"Rhizome-", "A1B2", "abcd23", "45efgh", "192.168.4"});
  run("setuplong", R"({"hub":{"setup":{"ssid":"Rhizome-A1B2","password":"abcd2345efghj","ip":"192.168.4.1"}}})", STATUS, {"Join this Wi-Fi:", "Rhizome-A1B2", "Password:", "192.168.4.1"});   // too long for the code
  { qr::Code q; CHECK(q.make("WIFI:S:Rhizome-A1B2;T:WPA;P:abcd2345efgh;;")); uint32_t h = 2166136261u; for (auto& r : q.dark) for (uint8_t c : r) { h ^= c; h *= 16777619u; } CHECK(h == 1450616078u);   // read back with zbar and the same as segno's
    CHECK(!q.make("1234567890123456789012345678901234567890123") && q.make("")); }
  run("temps", ON R"("printer":{"temps":{"nozzle":219.6,"nozzle_target":220,"bed":65,"bed_target":65},"fans":{"part":73},"speed":{"name":"Ludicrous"}}})", TEMPS, {"Nozzle", "220/220\xC2\xB0" "C", "65/65\xC2\xB0" "C", "73%", "Ludicrous"});
  run("hub", ON R"("printer":{}})", HUB, {"1.5.0", "1d 1h", "165KB", "tdisplay_s3"});
  run("longip", R"({"link":{"state":"online"},"hub":{"ip":"255.255.255.255","dbm":-100},"printer":{"state":"IDLE"}})", STATUS, {"255.255.255.255", "-100dBm"});   // the widest an address can be
  run("empty", "{}", STATUS, {"No address"});
  run("emptytemps", "{}", TEMPS, {"Nozzle"});

  CHECK(plain("Gr\xC3\xBC\xC3\x9F" "e") == "Gr\xFC\xDF" "e"); CHECK(plain("\xE7\xAB\xB9\xE6\xA0\xB9 v2") == "? v2"); CHECK(plain("a\xFF" "b") == "a?b"); CHECK(plain(nullptr) == ""); CHECK(plain("\xE7\xAB") == "?");
  CHECK(slide("abc", 5, 99) == "abc"); CHECK(slide("abcdefgh", 5, 0) == "abcde" && slide("abcdefgh", 5, 7) == "bcdef" && slide("abcdefgh", 5, 14) == "defgh" && slide("abcdefgh", 5, 15) == "abcde");
  std::string a, b; wrap("Heatbed preheating", 10, a, b); CHECK(a == "Heatbed" && b == "preheating"); wrap("Supercalifragilistic", 8, a, b); CHECK(a == "Supercal" && b == "ifragili");
  CHECK(duration(0) == "0m" && duration(59) == "59m" && duration(60) == "1h00m");
  { Shot s(120, 64); s.g.clear(); s.g.rect(0, 0, 1, 1, TEXT); s.g.rect(119, 63, 1, 1, RED); s.g.rect(5, 5, 1, 1, EMPTY); uint8_t o[1024]; toPages(s.g, 0, o); CHECK(o[0] == 1 && o[7 * 128 + 119] == 0x80 && o[5] == 0); toPages(s.g, 8, o); CHECK(o[8] == 1 && o[7 * 128 + 127] == 0x80 && o[0] == 0); }
  std::cout << ok << " passed, " << bad << " failed\n";
  return bad != 0;
}
