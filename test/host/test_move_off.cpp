// Home, and the switch "Also move the axes" is turned off somewhere on the way: the real functions of src/printer.cpp, with a made-up
// printer. run.sh cuts them out into move_part.inc. After the switch nothing may be sent any more.
#include <math.h>
#include <iostream>
#include <string>
#include <vector>
#include "move_core.h"
using namespace core;
static uint32_t clockMs = 100000;
static uint32_t millis() { return clockMs; }
static uint32_t esp_random() { static uint32_t r = 1; return r = r * 1103515245u + 12345u; }
static int mtx;
struct Lock { explicit Lock(int&) {} ~Lock() {} };
enum LinkState { LINK_ONLINE, LINK_CONNECTING };
static LinkState linkState = LINK_ONLINE;
static JsonDocument doc, *state = &doc;
static struct { bool queued = false, waiting = false; } ctl;
static struct { bool clean = true; } plate;
static Mover mover;
static uint32_t endedAt = 0, lastMsg = 0;
static core::Mode devMode = core::MODE_ON;
static bool controls = true, moves = true;
static bool movesGet() { return controls && moves; }
static bool allThere() { return true; }
static std::vector<std::string> sent, events;
static void addEvent(const char* t) { events.push_back(t); }
struct Mqtt { bool publish(const char*, const char* body) { sent.push_back(body); return true; } } mqtt;
#include "move_part.inc"
static void askStatus(const char*) { lastMsg = clockMs; }

// offAt: ms after Home; how: 0 the switch, 1 all controls, 2 Developer Mode. Gives how many commands went out after it.
static int home(uint32_t offAt, int how, int& before) {
  clockMs += 1000000; sent.clear(); events.clear(); mover = Mover(); controls = moves = true; devMode = core::MODE_ON;
  doc.clear(); doc["print"]["gcode_state"] = "FINISH"; doc["print"]["mc_print_sub_stage"] = 0; doc["print"]["home_flag"] = 863977879;
  JsonObject a = doc["info"]["module"].add<JsonObject>(), b = doc["info"]["module"].add<JsonObject>();
  a["name"] = "ota"; a["sw_ver"] = "01.09.00.00"; b["product_name"] = "Bambu Lab A1 mini";
  const uint32_t t0 = lastMsg = clockMs;
  uint32_t homeAt = 0, answerAt = 0;
  size_t seen = 0;
  bool off = false;
  before = 0;
  if (printerMove(nullptr, nullptr)) return -1;
  for (; clockMs - t0 < 70000; clockMs += 10) {
    if (!off && clockMs - t0 >= offAt) { off = true; before = (int)sent.size(); if (how == 0) moves = false; else if (how == 1) controls = false; else devMode = core::MODE_OFF; }
    runMoves("x");
    if (sent.size() > seen) { seen = sent.size(); answerAt = clockMs + 200; if (sent.back().find("G28") != std::string::npos) homeAt = clockMs; }
    if (answerAt && clockMs >= answerAt) {
      answerAt = 0;
      JsonDocument j; j["print"]["command"] = "gcode_line"; j["print"]["sequence_id"] = std::to_string(mover.seq); j["print"]["result"] = "success";
      mover.message(j.as<JsonVariantConst>(), clockMs); lastMsg = clockMs;
    }
    if (homeAt && clockMs == homeAt + 2000) { doc["print"]["mc_print_sub_stage"] = 1; doc["print"]["home_flag"] = 863977875; lastMsg = clockMs; }
    if (homeAt && clockMs == homeAt + 20000) { doc["print"]["mc_print_sub_stage"] = 0; doc["print"]["home_flag"] = 863977879; lastMsg = clockMs; }
  }
  return (int)sent.size() - before;
}

int main() {
  int ok = 0, bad = 0, before;
  auto check = [&](bool x, const std::string& t) { if (x) ok++; else { bad++; std::cout << "FAIL " << t << "\n"; } };
  check(home(1000000, 0, before) == 3 && mover.homing.known && sent[0].find("G28") != std::string::npos && sent[1].find("Z50.0") != std::string::npos && sent[2].find("X90.0") != std::string::npos,
        "left on: homing, up, middle");
  int inHoming = 0;
  for (int how = 0; how < 3; how++)
    for (uint32_t t = 0; t <= 42000; t += 130) {
      const int after = home(t, how, before);
      const std::string at = "off after " + std::to_string(t) + " ms, way " + std::to_string(how);
      check(after == 0, at + ": " + std::to_string(after) + " more commands");
      if (before < 3) { check(!mover.busy() && !mover.homing.known && !mover.ok, at + ": not halted"); check(events.size() == 2 && events[1].find(how == 2 ? "Developer Mode" : "is off") != std::string::npos, at + ": no reason"); }
      if (before == 1 && t < 20000) inHoming++;
      controls = moves = true; devMode = core::MODE_ON;                         // on again: Home first
      const double from[3] = {90, 90, 50}, to[3] = {100, 90, 50};
      if (before < 3) check(printerMove(from, to) != nullptr, at + ": moved without homing again");
    }
  check(inHoming > 300, "too few of them while homing");
  std::cout << ok << " passed, " << bad << " failed\n";
  return bad ? 1 : 0;
}
