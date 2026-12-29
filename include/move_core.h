// May the hub move the printer now, and if not, why. The printer comes first: its own report decides, then the person, then
// the hub. Nothing here sends anything by itself. Portable, tested in test/host.
#pragma once
#include "core.h"

namespace core {

struct MoveLock {
  static const uint32_t STALE_MS = 5000, SETTLE_MS = 10000;
  static const int MAX = 6;
  const char* why[MAX];                              // the most important one first; none = free
  int n = 0;
  bool byPrinter = false;                            // the printer itself is the reason: the position isn't known afterwards
  bool free() const { return !n; }
  void add(const char* t) { if (n < MAX) why[n++] = t; }
};

// What it is asked for: a move; homing, which doesn't need the axes homed; or going on while the printer homes for the hub.
enum MoveFor { FOR_MOVE, FOR_HOME, WHILE_HOMING };

// ageMs: since the printer's last report. endedMs: since the last print ended, UINT32_MAX = none seen.
inline MoveLock moveLock(JsonVariantConst state, bool online, uint32_t ageMs, uint32_t endedMs, bool plateClean, bool homed, MoveFor what = FOR_MOVE) {
  MoveLock l;
  JsonVariantConst p = state["print"];
  const char* st = p["gcode_state"] | "";
  if (!online || !*st || ageMs > MoveLock::STALE_MS) {   // in doubt: no
    l.byPrinter = true;
    l.add("No fresh data from the printer");
    return l;
  }
  const uint32_t err = p["print_error"].as<uint32_t>();
  const bool paused = !strcmp(st, "PAUSE");
  if (isCalibration(state)) l.add("The printer is calibrating");
  else if (isAsking(state)) l.add("The printer asks something. Answer it on its screen");
  else if (paused) l.add("A print is paused. Resume or stop it first");
  else if (isActive(st)) l.add("A print is running");
  else if (strcmp(st, "IDLE") && strcmp(st, "FINISH") && strcmp(st, "FAILED")) l.add("The printer is busy");   // a state this version doesn't know
  if (err == 0x0300400C) l.add("The print was stopped. The printer is finishing up");
  else if (err && !paused) l.add("The printer reports an error. Clear it there");
  for (JsonVariantConst m : p["hms"].as<JsonArrayConst>())
    if (!isNotice(m["attr"].as<uint32_t>(), m["code"].as<uint32_t>())) { l.add("The printer shows a health message"); break; }
  // Homing from the printer's own screen changes neither the state nor the stage, only this (seen on an A1 mini, 2026-12-28).
  const bool moving = !isActive(st) && p["mc_print_sub_stage"].as<int>() != 0;
  if (moving && what != WHILE_HOMING) l.add("The printer is moving by itself");
  if (!isActive(st)) {
    const int s = p["stg_cur"].isNull() ? -1 : p["stg_cur"].as<int>();
    if (s > 0 && s != 255) l.add("The printer is busy");  // homing, loading filament and the like, without a print
    else if (endedMs < MoveLock::SETTLE_MS) l.add("The print just ended. The printer is finishing up");
  }
  l.byPrinter = l.n > 0;
  if (!plateClean) l.add("The plate isn't marked clean");
  // One bit for each axis that is homed. All three, or the printer doesn't know where it is.
  const bool axes = p["home_flag"].isNull() || (p["home_flag"].as<long long>() & 7) == 7;
  if (what != FOR_MOVE) return l;
  if (!axes) l.byPrinter = true;                     // a position the hub remembered is gone
  if (!homed || l.byPrinter) l.add("Not homed");
  return l;
}

// Where the nozzle may go on an A1 mini, in tenths of a millimeter: its 180 mm cube with a margin all around, and never close
// to the plate (owner, 2026-12-28). A target outside is refused, not moved to the edge: then something is wrong.
struct Spot { int x, y, z; };
struct MoveRoom {
  static const int MIN_XY = 50, MAX_ANY = 1750, MIN_Z = 100;   // 5 to 175 mm, and at least 10 mm above the plate
};

// Null, or why the hub doesn't send the nozzle from one spot to the other.
inline const char* moveProblem(const Spot& from, const Spot& to) {
  if (to.z < MoveRoom::MIN_Z) return "Too close to the plate: at least 10 mm above it";
  if (to.x < MoveRoom::MIN_XY || to.x > MoveRoom::MAX_ANY || to.y < MoveRoom::MIN_XY || to.y > MoveRoom::MAX_ANY || to.z > MoveRoom::MAX_ANY)
    return "Too close to the end of the axis: 5 mm are kept free";
  if (from.z < MoveRoom::MIN_Z && (to.x != from.x || to.y != from.y)) return "Up first: at least 10 mm above the plate";   // after homing
  return nullptr;
}

// Whether the nozzle's place is known. Only homing through the hub makes it known; anything else that can move it ends that.
struct Homing {
  bool known = false;
  void homedByHub() { known = true; }
  void forget() { known = false; }
  void look(const MoveLock& l) { if (l.byPrinter) known = false; }
  // The printer repeats commands from other programs in its messages. seq: the hub's own last one.
  // True: it was such a command.
  bool message(JsonVariantConst msg, uint32_t seq) {
    JsonVariantConst p = msg["print"];
    const char* c = p["command"] | "";
    for (const char* k : {"gcode_line", "gcode_file", "project_file", "calibration", "ams_change_filament", "unload_filament", "extrusion_cali"})
      if (!strcmp(c, k) && p["sequence_id"].as<uint32_t>() != seq) { known = false; return true; }
    return false;
  }
};

inline bool axesHomed(JsonVariantConst state) { return (state["print"]["home_flag"].as<long long>() & 7) == 7; }

// Moves the axes for someone at the page, one command at a time. The caller sends what gcode() gives when tick() says so, and passes on
// the printer's answer. Whatever is not as expected halts it: what wasn't sent is dropped, and nothing is tried again.
// Home is three steps, as tried on a real A1 mini: the printer's own homing, up to 50 mm, and to the middle. Then the place is known.
struct Mover {
  enum Step { REST, FRESH, ANSWER, DOING };          // FRESH: hear from the printer first. DOING: it was accepted and takes a while
  enum Phase { MOVE, HOMING, UP, MIDDLE };
  enum Act { NOTHING, ASK, SEND };
  static const uint32_t FRESH_MS = 3000, FRESH_WAIT_MS = 6000, ANSWER_MS = 8000, BEGIN_MS = 12000, HOME_MS = 120000, SETTLE_MS = 1500;
  static const int UP_Z = 500, MID = 900;
  Step step = REST;
  Phase phase = MOVE;
  Homing homing;
  Spot at = {0, 0, 0}, to = {0, 0, 0};
  uint32_t since = 0, takes = 0, seq = 0;
  bool asked = false, began = false;
  bool hasResult = false, ok = false;
  uint32_t resultAt = 0;
  char text[160] = "";

  bool busy() const { return step != REST; }
  bool waiting() const { return step == FRESH || step == ANSWER; }

  // Null, or why not. l: the lock for this.
  const char* home(const MoveLock& l, uint32_t now) {
    if (busy()) return "The last move isn't done yet";
    if (!l.free()) return l.why[0];
    homing.forget();                                 // from here on, until it is done
    phase = HOMING;
    begin(now);
    return nullptr;
  }
  // from: where the page thinks the nozzle is. Not so: someone else moved it meanwhile, or the button was tapped twice.
  const char* go(const Spot& from, const Spot& target, const MoveLock& l, uint32_t now) {
    if (busy()) return "The last move isn't done yet";
    if (!l.free()) return l.why[0];
    if (!homing.known) return "Not homed";
    if (from.x != at.x || from.y != at.y || from.z != at.z) return "The nozzle has moved meanwhile. Look again";
    if (const char* e = moveProblem(at, target)) return e;
    if (target.x == at.x && target.y == at.y && target.z == at.z) return "The nozzle is already there";
    phase = MOVE;
    to = target;
    takes = dist(at.z, to.z) * 10 + (dist(at.x, to.x) + dist(at.y, to.y)) * 2 + SETTLE_MS;   // 10 mm/s up and down, 50 sideways
    begin(now);
    return nullptr;
  }

  // Often. ageMs: since the printer's last report. l: the lock for what wants(), with fresh data taken for granted.
  MoveFor wants() const {
    if (step == REST || phase == MOVE) return FOR_MOVE;
    return phase == HOMING && step != FRESH ? WHILE_HOMING : FOR_HOME;
  }
  Act tick(const MoveLock& l, bool online, uint32_t ageMs, bool moving, bool axes, uint32_t now) {
    if (step == REST) { homing.look(l); return NOTHING; }
    if (!online) return halt("the connection to the printer was lost", now);
    if (!l.free()) return halt(l.why[0], now);
    if (phase != HOMING && step == FRESH && !axes) return halt("the printer doesn't report all axes as homed", now);
    const uint32_t age = now - since;
    if (step == FRESH) {
      if (ageMs <= FRESH_MS) { step = ANSWER; since = now; return SEND; }
      if (!asked) { asked = true; return ASK; }
      return age > FRESH_WAIT_MS ? halt("the printer sent no fresh data", now) : NOTHING;
    }
    if (step == ANSWER) return age > ANSWER_MS ? halt("the printer didn't answer. Check that Developer Mode is on", now) : NOTHING;
    if (phase == HOMING) {                           // it shows about 2 s after the command, and when it is over
      if (moving) began = true;
      if (!began && age > BEGIN_MS) return halt("the printer didn't start homing", now);
      if (age > HOME_MS) return halt("homing took too long", now);
      if (!began || moving) return NOTHING;
      if (!axes) return halt("the printer doesn't report all axes as homed", now);
      return next(UP, now);
    }
    if (age < takes) return NOTHING;
    if (phase == UP) return next(MIDDLE, now);
    at = to;
    step = REST;
    if (phase == MIDDLE) { homing.homedByHub(); result(true, "Homed. The nozzle is over the middle, 50 mm up", now); }
    else hasResult = false;
    return NOTHING;
  }

  // The printer's messages. True: this one was the answer to the hub's own command.
  bool message(JsonVariantConst msg, uint32_t now) {
    if (homing.message(msg, seq)) { if (busy()) halt("another program sent the printer a command", now); return false; }
    JsonVariantConst p = msg["print"];
    if (step != ANSWER || strcmp(p["command"] | "", "gcode_line") || p["sequence_id"].as<uint32_t>() != seq || p["result"].isNull()) return false;
    if (strcasecmp(p["result"] | "", "success")) {
      char t[90];
      snprintf(t, sizeof(t), "the printer refused it: %s", p["reason"] | "no reason given");
      halt(t, now);
      return true;
    }
    step = DOING;
    since = now;
    began = false;
    return true;
  }

  Act halt(const char* why, uint32_t now) {
    char t[sizeof(text)];
    const bool sent = step != FRESH || phase > HOMING;
    snprintf(t, sizeof(t), "%s: %s%s", sent ? "Halted" : "Not sent", why, sent ? ". Home again before the next move" : "");
    if (sent) homing.forget();
    step = REST;
    result(false, t, now);
    return NOTHING;
  }

  // The command for this step, on one line with \n between the parts, ready for JSON. The height always comes first: it is already
  // right, or someone lowered the nozzle on the printer's own screen.
  void gcode(char* out, size_t n) const {
    if (phase == HOMING) { snprintf(out, n, "G28\\n"); return; }
    const int k = snprintf(out, n, "G90\\nG1 Z%d.%d F600\\n", to.z / 10, to.z % 10);
    if (phase == UP || (phase == MOVE && to.x == at.x && to.y == at.y)) return;
    snprintf(out + k, n - k, "G1 X%d.%d Y%d.%d F3000\\n", to.x / 10, to.x % 10, to.y / 10, to.y % 10);
  }

 private:
  static uint32_t dist(int a, int b) { return a > b ? a - b : b - a; }
  void begin(uint32_t now) { step = FRESH; since = now; asked = began = hasResult = false; }
  Act next(Phase p, uint32_t now) {
    phase = p;
    to = {MID, MID, UP_Z};
    takes = 7000;                                    // from an unknown place: enough for the longest way
    begin(now);
    return NOTHING;
  }
  void result(bool good, const char* t, uint32_t now) { hasResult = true; ok = good; resultAt = now; snprintf(text, sizeof(text), "%s", t); }
};

// Tried with moves over the network: only these, until another one was checked.
inline const char* moveModel(JsonVariantConst state) {
  bool mini = false, tested = false;
  for (JsonVariantConst m : state["info"]["module"].as<JsonArrayConst>()) {
    if (strstr(m["product_name"] | "", "A1 mini")) mini = true;
    if (!strcmp(m["name"] | "", "ota") && !strcmp(m["sw_ver"] | "", "01.09.00.00")) tested = true;
  }
  return !mini ? "Only for an A1 mini" : !tested ? "Not tried yet with this version of the printer's firmware. It was tried with 01.09.00.00" : nullptr;
}

}  // namespace core
