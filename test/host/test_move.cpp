// The lock in front of every move, act by act.
#include <iostream>
#include <string>
#include <vector>
#include "move_core.h"
using namespace core;
static int ok = 0, bad = 0;
#define CHECK(x) do { if (x) ok++; else { bad++; std::cout << "FAIL line " << __LINE__ << ": " #x "\n"; } } while (0)

int main() {
  JsonDocument s;
  auto lock = [&](bool clean = true, bool homed = true, uint32_t age = 100, bool online = true, uint32_t ended = UINT32_MAX) { return moveLock(s, online, age, ended, clean, homed); };
  auto set = [&](const char* st, uint32_t err = 0, int stage = -1) { s.clear(); s["print"]["gcode_state"] = st; s["print"]["print_error"] = err; s["print"]["stg_cur"] = stage; };
  auto says = [](const MoveLock& l, const char* t) { return l.n && strstr(l.why[0], t); };
  CHECK(says(lock(), "No fresh data"));                                        // nothing heard yet
  for (const char* st : {"IDLE", "FINISH", "FAILED"}) { set(st); CHECK(lock().free()); set(st, 0, 255); CHECK(lock().free()); set(st, 0, 0); CHECK(lock().free()); }
  set("IDLE"); CHECK(!lock(true, true, 5001).free() && lock(true, true, 5000).free() && !lock(true, true, 100, false).free());
  { MoveLock l = lock(false, false); CHECK(l.n == 2 && says(l, "plate") && !l.byPrinter); l = lock(true, false); CHECK(l.n == 1 && says(l, "homed") && !l.byPrinter); }
  for (const char* st : {"RUNNING", "PREPARE", "PAUSE", "SLICING", "SOMETHING_NEW"}) { set(st); MoveLock l = lock(); CHECK(!l.free() && l.byPrinter); }
  set("PAUSE"); CHECK(says(lock(), "paused"));
  set("PAUSE", 0x07FF8007); CHECK(says(lock(), "asks something"));
  set("IDLE", 0x07FF8007); CHECK(says(lock(), "reports an error"));            // 2026-12-27, 19:35: a question while loading, no print
  set("FINISH", 0x07FF8007); CHECK(!lock().free());
  set("FAILED", 0x0300400C); CHECK(says(lock(), "was stopped"));
  set("FAILED"); CHECK(says(lock(true, true, 100, true, 9999), "just ended") && lock(true, true, 100, true, 10000).free());
  set("IDLE", 0, 13); CHECK(says(lock(), "busy")); set("IDLE", 0, 24); CHECK(!lock().free());                // homing, loading filament
  set("RUNNING"); s["print"]["subtask_name"] = "auto_cali_for_user_param.gcode"; CHECK(says(lock(), "calibrating"));
  s["print"]["gcode_state"] = "PAUSE"; CHECK(says(lock(), "calibrating"));
  set("IDLE"); s["print"]["hms"][0]["attr"] = 0x03001800; s["print"]["hms"][0]["code"] = 0x00010003; CHECK(says(lock(), "health"));
  s["print"]["hms"][0]["attr"] = 0x05000500; s["print"]["hms"][0]["code"] = 0x00010031; CHECK(lock().free());    // the LAN notice an A1 mini always shows
  { set("IDLE", 0x03004000, 13); s["print"]["hms"][0]["attr"] = 1; MoveLock l = lock(false, false); CHECK(l.n == 5 && l.n <= MoveLock::MAX && says(l, "error")); }

  Homing h; set("IDLE"); CHECK(!h.known); h.homedByHub(); h.look(lock()); CHECK(h.known); h.look(lock(false)); CHECK(h.known);   // a dirty plate moves nothing
  for (int i = 0; i < 5; i++) {                                                // anything the printer does by itself ends it, also once it is over
    h.homedByHub();
    if (i == 0) set("RUNNING"); if (i == 1) set("PAUSE", 0x07FF8007); if (i == 2) set("FAILED", 0x0300400C); if (i == 3) set("IDLE", 0, 13); if (i == 4) set("IDLE");
    h.look(i == 4 ? lock(true, true, 6000) : lock()); CHECK(!h.known); set("IDLE"); h.look(lock()); CHECK(!h.known && !lock(true, h.known).free());
  }
  // Homing from the printer's own screen, as an A1 mini reported it on 2026-12-28: sub stage and home_flag, nothing else.
  set("FINISH"); s["print"]["mc_print_sub_stage"] = 0; s["print"]["home_flag"] = 863977879; CHECK(lock().free()); h.homedByHub(); h.look(lock()); CHECK(h.known);
  for (uint32_t f : {863977879u, 863977874u, 863977875u, 863977879u}) { s["print"]["mc_print_sub_stage"] = 1; s["print"]["home_flag"] = f; CHECK(says(lock(), "moving by itself") && lock().byPrinter); h.look(lock()); CHECK(!h.known); }
  s["print"]["mc_print_sub_stage"] = 0; CHECK(lock().free() && !lock(true, h.known).free());
  h.homedByHub(); s["print"]["home_flag"] = 863977872; CHECK(says(lock(), "Not homed")); h.look(lock()); CHECK(!h.known);   // the printer forgot it, after being off for one
  JsonDocument m; m["print"]["command"] = "gcode_line"; m["print"]["sequence_id"] = "20001";
  h.homedByHub(); h.message(m, 20001); CHECK(h.known); h.message(m, 5); CHECK(!h.known);                      // the hub's own, then another program's
  h.homedByHub(); m["print"]["command"] = "push_status"; h.message(m, 5); CHECK(h.known); m["print"]["command"] = "project_file"; h.message(m, 5); CHECK(!h.known);
  // Room to move: 5 mm from every end, 10 mm above the plate, and up before sideways.
  const Spot mid = {900, 900, 500};
  auto why = [&](Spot to, Spot from) { const char* w = moveProblem(from, to); return std::string(w ? w : ""); };
  for (Spot t : {Spot{50, 50, 100}, Spot{1750, 1750, 1750}, Spot{900, 900, 100}}) CHECK(why(t, mid).empty());
  for (Spot t : {Spot{49, 900, 500}, Spot{1751, 900, 500}, Spot{900, 49, 500}, Spot{900, 1751, 500}, Spot{900, 900, 1751}, Spot{-900, 900, 500}, Spot{2147483647, 900, 500}})
    CHECK(why(t, mid).find("end of the axis") != std::string::npos);
  for (int z : {99, 50, 0, -1, -2147483647}) CHECK(why({900, 900, z}, mid).find("close to the plate") != std::string::npos);
  { Spot low = {900, 900, 20}; CHECK(why({900, 900, 500}, low).empty()); CHECK(why({1000, 900, 500}, low).find("Up first") == 0); CHECK(why({900, 910, 100}, low).find("Up first") == 0); }
  // The mover with a made-up printer that behaves like the A1 mini of 2026-12-28.
  struct Sim {
    JsonDocument st; Mover m; uint32_t now = 1000, last = 1000, homeAt = 0; bool online = true, clean = true, answers = true, homes = true; const char* result = "success";
    std::vector<std::string> sent; int asks = 0; uint32_t answerAt = 0, seq = 7;
    Sim() { st["print"]["gcode_state"] = "FINISH"; st["print"]["mc_print_sub_stage"] = 0; st["print"]["home_flag"] = 863977879; }
    MoveLock lock(MoveFor f) { return moveLock(st, online, 0, UINT32_MAX, clean, m.homing.known, f); }
    bool moving() { return st["print"]["mc_print_sub_stage"].as<int>() != 0; }
    const char* home() { return m.home(lock(FOR_HOME), now); }
    const char* go(int x, int y, int z) { return m.go(m.at, {x, y, z}, lock(FOR_MOVE), now); }
    void say(const char* cmd, uint32_t s, const char* res) { JsonDocument j; j["print"]["command"] = cmd; j["print"]["sequence_id"] = std::to_string(s); if (res) j["print"]["result"] = res; j["print"]["reason"] = "no"; last = now; m.message(j, now); }
    void run(uint32_t ms) {
      for (uint32_t e = now + ms; now < e; now += 50) {
        Mover::Act a = m.tick(lock(m.wants()), online, now - last, moving(), axesHomed(st), now);
        if (a == Mover::ASK) { asks++; if (answers) last = now; }
        if (a == Mover::SEND) { char g[120]; m.gcode(g, sizeof(g)); sent.push_back(g); m.seq = ++seq; answerAt = now + 200; if (!strncmp(g, "G28", 3) && homes) homeAt = now; }
        if (answerAt && now >= answerAt) { answerAt = 0; if (answers) say("gcode_line", seq, result); }
        if (homeAt && now >= homeAt + 2000) { st["print"]["mc_print_sub_stage"] = 1; st["print"]["home_flag"] = 863977875; last = now; }
        if (homeAt && now >= homeAt + 20000) { st["print"]["mc_print_sub_stage"] = 0; st["print"]["home_flag"] = 863977879; homeAt = 0; last = now; }
      }
    }
    bool txt(const char* t) { return strstr(m.text, t) != nullptr; }
  };
  auto homed = [&](Sim& p) { CHECK(!p.home()); p.run(45000); CHECK(!p.m.busy() && p.m.homing.known && p.m.ok); p.sent.clear(); };
  { Sim p; CHECK(p.go(900, 900, 500) && !strcmp(p.go(900, 900, 500), "Not homed"));                       // home first
    CHECK(!p.home()); CHECK(p.home() && p.m.busy()); p.run(19000); CHECK(p.sent.size() == 1 && p.sent[0] == "G28\\n" && p.m.busy());
    p.run(26000); CHECK(p.sent.size() == 3 && p.sent[1] == "G90\\nG1 Z50.0 F600\\n" && p.sent[2] == "G90\\nG1 Z50.0 F600\\nG1 X90.0 Y90.0 F3000\\n");
    CHECK(!p.m.busy() && p.m.ok && p.m.homing.known && p.m.at.x == 900 && p.m.at.y == 900 && p.m.at.z == 500); p.sent.clear();
    // home once, then as many moves as you like, also after a long break
    for (int i = 1; i <= 8; i++) { CHECK(!p.go(900 + i * 100, 900, 500)); CHECK(p.go(0, 0, 0)); p.run(3000); CHECK(!p.m.busy() && p.m.at.x == 900 + i * 100); }
    CHECK(p.sent.size() == 8 && p.sent[7] == "G90\\nG1 Z50.0 F600\\nG1 X170.0 Y90.0 F3000\\n");
    p.run(3600000); CHECK(p.m.homing.known); p.asks = 0; CHECK(!p.go(1700, 901, 500)); p.run(4000); CHECK(p.asks == 1 && p.m.at.y == 901 && p.sent.back() == "G90\\nG1 Z50.0 F600\\nG1 X170.0 Y90.1 F3000\\n");
    CHECK(!p.go(1700, 901, 100)); p.run(500); CHECK(p.m.busy()); p.run(8000); CHECK(!p.m.busy() && p.m.at.z == 100 && p.sent.back() == "G90\\nG1 Z10.0 F600\\n");
    size_t n = p.sent.size(); CHECK(p.go(1700, 901, 99) && p.go(1751, 901, 100) && p.go(1700, 901, 100)); CHECK(p.m.go({0, 0, 0}, {900, 900, 500}, p.lock(FOR_MOVE), p.now)); p.run(3000); CHECK(p.sent.size() == n); }
  { Sim p; p.clean = false; CHECK(p.home() && strstr(p.home(), "plate")); p.run(5000); CHECK(p.sent.empty()); }
  { Sim p; p.st["print"]["home_flag"] = 0; homed(p); }                                                       // just switched on: homing is allowed
  { Sim p; p.st["print"]["mc_print_sub_stage"] = 1; CHECK(p.home()); }                                       // it homes by itself right now
  { Sim p; p.answers = false; p.last = 0; p.now = 100000; CHECK(!p.home()); p.run(7000); CHECK(p.sent.empty() && p.asks == 1 && p.txt("Not sent") && p.txt("fresh")); }   // silent
  { Sim p; p.homes = false; CHECK(!p.home()); p.run(14000); CHECK(p.sent.size() == 1 && p.txt("didn't start") && !p.m.homing.known); }
  { Sim p; p.result = "failed"; CHECK(!p.home()); p.run(1000); CHECK(p.sent.size() == 1 && !p.m.busy() && p.txt("refused")); p.run(60000); CHECK(p.sent.size() == 1); }
  { Sim p; homed(p); p.answers = false; p.last = p.now; CHECK(!p.go(1000, 900, 500)); p.run(9000); CHECK(p.sent.size() == 1 && p.txt("didn't answer") && !p.m.homing.known && p.go(1000, 900, 500)); }   // never sent twice
  for (int i = 0; i < 6; i++) for (uint32_t at : {100u, 1000u, 10000u, 21000u, 24000u, 30000u}) {                 // whatever happens during Home, at any moment: nothing more is sent
    Sim p; CHECK(!p.home()); p.run(at); CHECK(p.m.busy()); size_t n = p.sent.size();
    if (i == 0) p.st["print"]["gcode_state"] = "PREPARE";
    if (i == 1) p.st["print"]["print_error"] = 0x07FF8007;
    if (i == 2) { p.st["print"]["hms"][0]["attr"] = 0x03001800; p.st["print"]["hms"][0]["code"] = 1; }
    if (i == 3) p.online = false;
    if (i == 4) p.clean = false;
    if (i == 5) p.say("gcode_line", 1, "success");                                                         // another program
    p.run(60000); CHECK(p.sent.size() == n && !p.m.busy() && !p.m.ok && !p.m.homing.known && p.txt("Halted")); CHECK(p.go(900, 900, 500));
  }
  { Sim p; homed(p); p.st["print"]["gcode_state"] = "RUNNING"; p.run(100); p.st["print"]["gcode_state"] = "FINISH"; p.run(100); CHECK(!p.m.homing.known && p.go(1000, 900, 500)); }     // a print in between
  { Sim p; homed(p); p.st["print"]["home_flag"] = 863977872; p.run(100); CHECK(!p.m.homing.known); }        // the motors were off
  { Sim p; homed(p); p.now = UINT32_MAX - 1000; p.last = p.now; CHECK(!p.go(1000, 900, 500)); p.run(900); p.now = 0; p.last = 0; p.run(3000); CHECK(!p.m.busy() && p.m.at.x == 1000); }   // the clock starts over after 49 days
  { JsonDocument v; CHECK(moveModel(v)); v["info"]["module"][0]["name"] = "ota"; v["info"]["module"][0]["product_name"] = "Bambu Lab A1 mini"; v["info"]["module"][0]["sw_ver"] = "01.09.00.00"; CHECK(!moveModel(v));
    v["info"]["module"][0]["sw_ver"] = "01.10.00.00"; CHECK(moveModel(v) && strstr(moveModel(v), "firmware")); v["info"]["module"][0]["product_name"] = "Bambu Lab A1"; CHECK(strstr(moveModel(v), "A1 mini")); }
  std::cout << ok << " passed, " << bad << " failed\n";
  return bad != 0;
}
