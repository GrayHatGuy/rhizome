// Clean Plate Club and "Check plate now" (src/plate_cam.cpp) over time, with a made-up printer, light and camera.
// run.sh makes plate_cam_test.inc from it, with fakeLook() in place of the picture.
#define ARDUINO_XIAO_ESP32S3
#include <Arduino.h>
#include "plate_core.h"
static bool fakeLook(plate::Look&);
#include "plate_cam_test.inc"
#include <iostream>
uint32_t fakeMs = 1000;
FakeSerial Serial;
std::vector<std::function<void()>> fakeTasks;
void onDelay() {}
static PlateInfo P;
static bool bright = false, club, controls, marked, sawEmpty, pic, lightWant;   // marked: by a person
static int cmds;
static plate::See sees;
static uint32_t lightAtMs, busyFor = 0, lastCmd = 0, litAt = 0, settle = 0;   // settle: the camera is blind this long after the light goes on
void printerPlateInfo(PlateInfo& i) { i = P; }
bool plateCamGet() { return club; }
const char* printerCommand(const char*, int v, const char*) {
  if (!controls) return "off";
  if (!P.online) return "The printer is not connected";
  if (busyFor && lastCmd && fakeMs - lastCmd < busyFor) return "Still waiting for the last command";
  lastCmd = fakeMs; cmds++; lightWant = v; lightAtMs = fakeMs + 800;
  return nullptr;
}
void printerPlateClean() { marked = true; P.dirty = false; }
void printerPlateSeenEmpty() { sawEmpty = true; P.dirty = false; }
void streamPoke() {}
static bool fakeLook(plate::Look& k) { k.see = (P.lightOn || bright) && fakeMs - litAt >= settle ? sees : plate::CANT_TELL; return true; }

static int ok = 0, bad = 0;
#define CHECK(x) do { if (x) ok++; else { bad++; std::cout << "FAILED line " << __LINE__ << ": " #x "\n"; } } while (0)
static void look() { static uint8_t j[4]; plateCamLook(j, 4); }
static void run(uint32_t ms) {
  static uint32_t dueAt = 0;
  for (uint32_t e = fakeMs + ms; fakeMs < e; fakeMs += 50) {
    if (lightAtMs && fakeMs >= lightAtMs) { if (lightWant && !P.lightOn) litAt = fakeMs; P.lightOn = lightWant; lightAtMs = 0; }
    plateCamTick();
    if (!plateCamDue()) { dueAt = 0; continue; }
    if (!dueAt) dueAt = fakeMs;
    if (pic && fakeMs - dueAt > 1500) { look(); dueAt = 0; }
  }
}
static std::string st() { JsonDocument d; plateCamStatus(d.to<JsonObject>()); std::string s; serializeJson(d["plate_check"], s); return s; }
static bool kept_() { JsonDocument d; plateCamStatus(d.to<JsonObject>()); return d["plate_cam"]["kept"] | false; }
static bool has(const char* t) { return st().find(t) != std::string::npos; }
static bool is(const char* t) { return has((std::string("\"sees\":\"") + t + "\"").c_str()) && !has("\"why\"") && has("\"info\":\"edges"); }
static void fresh(bool lamp = true) {
  busyFor = 0; run(200000);
  P = PlateInfo(); P.online = P.finished = P.a1mini = true; P.lightOn = lamp; P.dirty = P.active = false;
  club = false; controls = true; marked = sawEmpty = false; cmds = 0; sees = plate::EMPTY; pic = true; lightAtMs = 0;
  run(130000);
}
static void clubOn() { club = true; P.dirty = true; }

int main() {
  // "Check plate now" only reports.
  fresh(); CHECK(st() == "null"); CHECK(!plateCamCheck()); CHECK(st() == "{\"checking\":true}"); run(3000); CHECK(is("empty") && !marked && cmds == 0); run(125000); CHECK(st() == "null");
  fresh(); sees = plate::PRINT; plateCamCheck(); run(3000); CHECK(is("print") && !marked);
  fresh(false); plateCamCheck(); run(3000); CHECK(st() == "{\"checking\":true}" && P.lightOn); run(8000); CHECK(is("empty") && !P.lightOn && cmds == 2 && !marked);
  fresh(false); controls = false; plateCamCheck(); run(3000); CHECK(has("can't turn it on") && has("unknown") && has("light off") && cmds == 0);   // too dark
  fresh(false); controls = false; bright = true; sees = plate::PRINT; plateCamCheck(); run(3000); CHECK(is("print") && cmds == 0 && !marked);         // daylight is enough
  fresh(false); controls = false; sees = plate::EMPTY; plateCamCheck(); run(3000); CHECK(is("empty") && !marked); bright = false;
  fresh(); pic = false; plateCamCheck(); run(27000); CHECK(has("no picture") && !plateCamDue());
  fresh(false); pic = false; plateCamCheck(); run(30000); CHECK(has("no picture") && !P.lightOn);
  fresh(false); plateCamCheck(); run(1000); P.active = true; run(3000); CHECK(has("started to work") && !P.lightOn && !marked);
  fresh(); P.online = false; CHECK(plateCamCheck()); P.online = true; P.active = true; CHECK(plateCamCheck()); P.active = false; P.a1mini = false; CHECK(plateCamCheck()); CHECK(st() == "null");
  // The camera needs longer than usual after the light went on: the hub looks a second time before it answers.
  fresh(false); settle = 8000; sees = plate::PRINT; plateCamCheck(); run(22000); CHECK(is("print") && !P.lightOn && !marked); settle = 0;
  fresh(false); settle = 60000; sees = plate::PRINT; plateCamCheck(); run(24000); CHECK(!has("checking") && !has("print") && !P.lightOn); settle = 0;   // twice, not for ever
  fresh(); sees = plate::CANT_TELL; plateCamCheck(); run(3000); CHECK(!has("checking"));                                                              // the light was on anyway: one look
  // Together with Clean Plate Club.
  fresh(); clubOn(); run(1000); plateCamCheck(); run(3000); CHECK(is("empty") && !marked && P.dirty); run(200000); CHECK(!marked && !sawEmpty);     // never saw a print: the reminder stays
  fresh(); clubOn(); sees = plate::PRINT; run(1000); plateCamCheck(); run(3000); CHECK(!marked); sees = plate::EMPTY; run(120000); CHECK(!marked && sawEmpty);
  for (int at = 0; at < 60; at++) { fresh(false); clubOn(); sees = plate::PRINT; run(18000 + at * 200); plateCamCheck(); run(27000); CHECK(is("print")); CHECK(!P.lightOn && !marked && !sawEmpty); }   // pressed at any moment of a look of its own
  fresh(); clubOn(); run(40000); sees = plate::PRINT; run(30000); sees = plate::EMPTY; run(300000); CHECK(!sawEmpty && !marked);    // gold print, and a tool on the plate for one look
  fresh(); clubOn(); sees = plate::PRINT; run(30000); CHECK(plateCamAsk()); run(5000); CHECK(!marked && kept_()); run(60000); CHECK(kept_()); sees = plate::EMPTY; run(31000); CHECK(!kept_());   // "still there" stays until it isn't
  fresh(); clubOn(); run(1000); CHECK(plateCamAsk()); run(5000); CHECK(marked && !sawEmpty);                      // a person pressed "Plate is clean", and the camera agrees
  // The light the hub switched on goes off again, also if the printer is busy or away at that moment.
  for (uint32_t b : {0u, 8000u}) {
    fresh(false); busyFor = b; plateCamCheck(); run(60000); CHECK(!P.lightOn);
    fresh(false); clubOn(); busyFor = b; sees = plate::PRINT; run(90000); CHECK(!P.lightOn);
  }
  fresh(false); plateCamCheck(); run(3000); P.online = false; run(5000); P.online = true; run(60000); CHECK(!P.lightOn);
  fresh(false); clubOn(); run(1000); while (!cmds) run(50); run(200); P.dirty = false; run(60000); CHECK(!P.lightOn);              // marked clean just after it went on
  fresh(false); pic = false; plateCamCheck(); run(30000); plateCamCheck(); run(2000); look(); pic = true; run(60000); CHECK(!P.lightOn);  // a late picture
  fresh(false); clubOn(); run(1000); while (!cmds) run(50); run(6000); P.lightOn = false; int c = cmds; P.dirty = false; run(20000); CHECK(cmds <= c + 1);
  std::cout << ok << " passed, " << bad << " failed\n";
  return bad != 0;
}
