// One MQTT-over-TLS connection to the printer, in its own task so a slow connect
// never blocks the web pages. Publishes two status queries (pushall, get_version) and,
// when enabled in Settings, the few commands in core::checkCommand(), and moves of the axes from core::Mover.
#include <PubSubClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include "app.h"
#include "cam_stream.h"
#include "move_core.h"
#include "history_core.h"

static const uint16_t MQTT_BUFFER = 49152;           // goes to PSRAM; AMS setups send ~33 KB
static const uint32_t PUSHALL_EVERY = 5 * 60 * 1000; // deltas keep the state current in between
static const uint32_t SILENCE_LIMIT = 90 * 1000;

static WiFiClientSecure tls;
static PubSubClient mqtt(tls);
static SemaphoreHandle_t mtx = xSemaphoreCreateMutex();
static JsonDocument* state;
extern const uint8_t errors_start[] asm("_binary__pio_errors_bin_start"), errors_end[] asm("_binary__pio_errors_bin_end");
static const core::ErrorTable errorTable(errors_start, errors_end - errors_start);
static core::Watch watch;
static core::PauseClock pauseClock;
static core::PlateGuard plate;
static core::PauseAt pauseAt;
static core::LanGate gate;
static core::Mode lanOnly = core::MODE_UNKNOWN, devMode = core::MODE_UNKNOWN;     // last known
static volatile bool reconfigure = true;
static volatile LinkState linkState = LINK_UNCONFIGURED;
static core::Mover mover;                                // the axes; see move_core.h for its rules
static uint32_t endedAt = 0; static bool printWas = false; // when the last print ended, for the lock in front of moves
static uint32_t lastMsg = 0, messages = 0, badMessages = 0, reconnects = 0, connectedAt = 0;

static const int MAX_EVENTS = 40;
struct Event { uint32_t at; char text[core::EVENT_TEXT]; };
static Event* events;                                // in PSRAM
static int evHead = 0, evCount = 0;

static void addEvent(const char* t) {                // caller holds mtx
  historyEvent(t);
  if (!events) return;
  events[evHead].at = millis();
  strlcpy(events[evHead].text, t, sizeof(events[evHead].text));
  evHead = (evHead + 1) % MAX_EVENTS;
  if (evCount < MAX_EVENTS) evCount++;
}

void printerNote(const char* text) { Lock l(mtx); addEvent(text); }

// One command at a time. The web task queues it; only the printer task sends it, once.
static const uint32_t QUEUE_MS = 3000, ANSWER_MS = 8000, SHOW_MS = 30000;
static struct {
  bool queued = false, waiting = false, ok = false, hasResult = false;
  bool refusalBefore = false;                        // the refusal message was already up when we sent
  char action[8] = "";
  int value = 0;
  uint32_t seq = 0, at = 0;
  char text[140] = "";
} ctl;

static void finish(bool ok, const char* text) {      // caller holds mtx
  ctl.queued = ctl.waiting = false;
  ctl.hasResult = true;
  ctl.ok = ok;
  ctl.at = millis();
  strlcpy(ctl.text, text, sizeof(ctl.text));
  addEvent(text);
}

static void finishOk() {
  char t[48];
  snprintf(t, sizeof(t), "Printer accepted: %s", ctl.action);
  finish(true, t);
}

static void finishRefused() {
  char t[80];
  snprintf(t, sizeof(t), "Printer refused %s: it needs Developer Mode", ctl.action);
  finish(false, t);
}

static void setLink(LinkState s) {
  if (linkState == s) return;
  bool was = linkState == LINK_ONLINE;
  linkState = s;
  if (s == LINK_ONLINE || was) {
    Lock l(mtx);
    addEvent(s == LINK_ONLINE ? "Printer connected" : "Printer connection lost");
    if (ctl.queued) finish(false, "Not sent: the printer connection was lost");
    else if (ctl.waiting) finish(false, "Connection lost before the printer answered. Check the printer");
    if (mover.busy()) { mover.halt("the connection to the printer was lost", millis()); addEvent(mover.text); }
    mover.homing.forget();
  }
}

static const char* queueCommand(const char* action, int value) {   // caller holds mtx
  if (linkState != LINK_ONLINE) return "The printer is not connected";
  if (ctl.queued || ctl.waiting || mover.waiting()) return "Still waiting for the last command";
  if (const char* e = core::checkCommand(action, value, state->as<JsonVariantConst>())) return e;
  strlcpy(ctl.action, action, sizeof(ctl.action));
  ctl.value = value;
  ctl.seq = 20000 + (esp_random() % 1000000000);
  ctl.at = millis();
  ctl.hasResult = false;
  ctl.queued = true;
  return nullptr;
}

// After a connection the old print is forgotten, and the first reports can hold only a part of the new one. Judging
// that would take a missing name or layer for another print. Caller holds mtx.
static bool allThere() {
  JsonVariantConst p = (*state)["print"];
  if (p["gcode_state"].isNull()) return false;
  return millis() - connectedAt > 30000 ||
         !(p["subtask_name"].isNull() || p["layer_num"].isNull() || p["mc_percent"].isNull());
}

static void pauseAtTick() {                          // caller holds mtx
  core::PauseAt::Act a = pauseAt.update(state->as<JsonVariantConst>(), millis());
  if (a == core::PauseAt::NONE) return;
  if (a == core::PauseAt::SEND && (ctl.queued || ctl.waiting)) return;     // another command first, then this one
  char t[90];
  const char* e = nullptr;
  if (a == core::PauseAt::SEND) e = controlsGet() ? queueCommand("pause", -1) : "printer controls are off";
  if (a == core::PauseAt::MISSED) snprintf(t, sizeof(t), "Layer %d went by unseen, so the print was not paused", pauseAt.layer);
  else if (a == core::PauseAt::OVER) snprintf(t, sizeof(t), "Pause at layer %d dropped: that print is over", pauseAt.layer);
  else if (e) snprintf(t, sizeof(t), "Not paused at layer %d: %s", pauseAt.layer, e);
  else snprintf(t, sizeof(t), "Layer %d reached, pausing the print", pauseAt.layer);
  addEvent(t);
  pauseAt.clear();
  pauseAtSave(0, "", 0);
}

static void onMessage(char*, uint8_t* data, unsigned int len) {
  JsonDocument msg(PsramAllocator::get());
  DeserializationError e = deserializeJson(msg, (const char*)data, len, DeserializationOption::NestingLimit(16));
  Lock l(mtx);
  lastMsg = millis();
  if (e) { badMessages++; return; }
  messages++;
  if (ctl.waiting) {
    char why[64] = "", t[140];
    core::Reply r = core::commandReply(msg.as<JsonVariantConst>(), ctl.action, ctl.seq, why, sizeof(why));
    if (r == core::REPLY_OK) finishOk();
    else if (r == core::REPLY_REFUSED) {
      bool verify = strstr(why, "verif") != nullptr;
      if (verify) finishRefused();
      else { snprintf(t, sizeof(t), "Printer refused %s: %s", ctl.action, why); finish(false, t); }
    }
  }
  const bool moving = mover.busy();
  mover.message(msg.as<JsonVariantConst>(), millis());
  if (moving && !mover.busy() && mover.hasResult) addEvent(mover.text);   // refused, or another program
  if (core::applyReport(*state, msg.as<JsonVariantConst>())) {
    if (!allThere()) return;
    const bool printing = core::isActive((*state)["print"]["gcode_state"] | "");
    if (printWas && !printing) endedAt = millis() ? millis() : 1;
    printWas = printing;
    pauseClock.update((*state)["print"]["gcode_state"] | "", millis());
    plate.seen(millis());
    core::PlateGuard::Change ch = plate.update((*state)["print"]["gcode_state"] | "", (*state)["print"]["layer_num"].as<int>(),
                                                    core::PlateGuard::phase(state->as<JsonVariantConst>()), millis());
    if (ch == core::PlateGuard::FINISHED || ch == core::PlateGuard::CLEARED) plateSave(plate.dirty);
    if (ch == core::PlateGuard::STARTED_DIRTY) addEvent("New print started, but the plate was not marked clean");
    pauseAtTick();
    core::watchEvents(watch, state->as<JsonVariantConst>(), addEvent, &errorTable);
    // An A1 mini does not answer a refused command; it only shows this health message.
    if (ctl.waiting && !ctl.refusalBefore && core::refusalShown(state->as<JsonVariantConst>())) finishRefused();
  }
}

static void ask(const char* serial, const char* body) {
  char topic[48];
  snprintf(topic, sizeof(topic), "device/%s/request", serial);
  mqtt.publish(topic, body);
}

const char* printerCommand(const char* action, int value, const char* job) {
  if (!controlsGet()) return "Printer controls are off. Turn them on in Settings";
  Lock l(mtx);
  if (!core::samePrint(job, state->as<JsonVariantConst>())) return "Another print is running now. Look at the page again";
  if (strcmp(action, "pause_at")) return queueCommand(action, value);
  // Not sent to the printer now: the hub waits for the layer. 0 = forget it.
  char t[60];
  if (!value) {
    if (!pauseAt.layer) return nullptr;
    snprintf(t, sizeof(t), "Pause at layer %d canceled", pauseAt.layer);
    pauseAt.clear();
  } else {
    if (linkState != LINK_ONLINE) return "The printer is not connected";
    if (devMode == core::MODE_OFF) return "Pausing needs Developer Mode on the printer";
    if (const char* e = pauseAt.set(value, state->as<JsonVariantConst>())) return e;
    snprintf(t, sizeof(t), "Pause at layer %d set", pauseAt.layer);
  }
  pauseAtSave(pauseAt.layer, pauseAt.job, pauseAt.low);
  addEvent(t);
  return nullptr;
}

static void runCommands(const char* serial) {        // printer task, connected
  char body[256] = "";
  {
    Lock l(mtx);
    uint32_t age = millis() - ctl.at;
    if (ctl.waiting && age > ANSWER_MS) {
      if (core::commandDone(ctl.action, ctl.value, state->as<JsonVariantConst>())) finishOk();
      else if (core::refusalShown(state->as<JsonVariantConst>())) finishRefused();
      else finish(false, "The printer did not answer. Check the printer, and that Developer Mode is on");
    }
    if (!ctl.queued) return;
    if (age > QUEUE_MS) { finish(false, "Not sent: the hub was busy. Try again"); return; }
    // The state may have changed since the button was pressed.
    if (const char* e = core::checkCommand(ctl.action, ctl.value, state->as<JsonVariantConst>())) { finish(false, e); return; }
    if (!core::buildCommand(ctl.action, ctl.value, ctl.seq, body, sizeof(body))) { finish(false, "Could not build the command"); return; }
    ctl.queued = false;
    ctl.waiting = true;
    ctl.refusalBefore = core::refusalShown(state->as<JsonVariantConst>());
    ctl.at = millis();
    char t[32];
    snprintf(t, sizeof(t), "Sent: %s", ctl.action);
    addEvent(t);
  }
  char topic[48];
  snprintf(topic, sizeof(topic), "device/%s/request", serial);
  if (!mqtt.publish(topic, body)) { Lock l(mtx); if (ctl.waiting) finish(false, "Could not send the command"); }
}

static core::MoveLock moveLockNow(core::MoveFor what) {   // caller holds mtx. How old the data is, the mover checks by itself
  return core::moveLock(state->as<JsonVariantConst>(), linkState == LINK_ONLINE && allThere(), 0,
                        endedAt ? millis() - endedAt : UINT32_MAX, plate.clean, mover.homing.known, what);
}

// What has to be so at all, whatever the printer does right now. Caller holds mtx.
static const char* moveNever() {
  if (!movesGet()) return "Moving the axes is off. Turn it on in Settings, under Controls";
  if (linkState != LINK_ONLINE || !allThere()) return "The printer is not connected";
  if (const char* e = core::moveModel(state->as<JsonVariantConst>())) return e;
  if (devMode != core::MODE_ON) return "Moving needs Developer Mode on the printer";
  return nullptr;
}

const char* printerMove(const double* from, const double* to) {
  core::Spot a = {0, 0, 0}, b = {0, 0, 0};
  if (from && to) {
    for (int i = 0; i < 3; i++) if (!(fabs(from[i]) < 1000 && fabs(to[i]) < 1000)) return "That isn't a place on the plate";
    a = {(int)lround(from[0] * 10), (int)lround(from[1] * 10), (int)lround(from[2] * 10)};
    b = {(int)lround(to[0] * 10), (int)lround(to[1] * 10), (int)lround(to[2] * 10)};
  }
  Lock l(mtx);
  if (const char* e = moveNever()) return e;
  if (ctl.queued || ctl.waiting) return "Still waiting for the last command";
  if (from && to) return mover.go(a, b, moveLockNow(core::FOR_MOVE), millis());
  const char* e = mover.home(moveLockNow(core::FOR_HOME), millis());
  if (!e) addEvent("Homing the axes");
  return e;
}

static void askStatus(const char* serial);

static void runMoves(const char* serial) {           // printer task, connected
  static uint32_t lookAt = 0;
  if (millis() - lookAt < 100) return;
  lookAt = millis();
  char code[120] = "", body[256];
  core::Mover::Act act;
  {
    Lock l(mtx);
    const bool was = mover.busy();
    JsonVariantConst s = state->as<JsonVariantConst>();
    const char* never = was ? moveNever() : nullptr;   // the switch in Settings, or Developer Mode, was turned off meanwhile
    if (never) act = mover.halt(never, millis());
    else act = mover.tick(moveLockNow(mover.wants()), linkState == LINK_ONLINE, millis() - lastMsg,
                          s["print"]["mc_print_sub_stage"].as<int>() != 0, core::axesHomed(s), millis());
    if (act == core::Mover::SEND) {
      mover.seq = 20000 + (esp_random() % 1000000000);
      mover.gcode(code, sizeof(code));
      snprintf(body, sizeof(body), "{\"print\":{\"sequence_id\":\"%u\",\"command\":\"gcode_line\",\"param\":\"%s\"}}", (unsigned)mover.seq, code);
    }
    if (was && !mover.busy() && mover.hasResult) addEvent(mover.text);
  }
  if (act == core::Mover::ASK) askStatus(serial);
  if (act != core::Mover::SEND) return;
  char topic[48];
  snprintf(topic, sizeof(topic), "device/%s/request", serial);
  if (!mqtt.publish(topic, body)) { Lock l(mtx); mover.halt("the hub couldn't send it", millis()); addEvent(mover.text); }
}

static void askStatus(const char* serial) {
  ask(serial, "{\"pushing\":{\"sequence_id\":\"1\",\"command\":\"pushall\"}}");
}

// Returns how long to wait before the next try, in ms.
static uint32_t connectPrinter(Settings& s) {
  setLink(LINK_CONNECTING);
  tls.stop();
  tls.setInsecure();                                 // printers use a private CA; pinned below
  tls.setHandshakeTimeout(15);
  if (!tls.connect(s.ip, 8883, 8000)) { setLink(LINK_UNREACHABLE); return 10000; }

  // Trust on first use: remember the certificate, and refuse a different one
  // before the access code is sent.
  uint8_t fp[32];
  if (!tls.getFingerprintSHA256(fp)) { tls.stop(); setLink(LINK_UNREACHABLE); return 10000; }
  if (s.hasPin && memcmp(fp, s.pin, 32)) { tls.stop(); setLink(LINK_CERT_CHANGED); return 60000; }

  char id[24];
  snprintf(id, sizeof(id), "rhizome-%06X", (unsigned)(ESP.getEfuseMac() >> 24) & 0xFFFFFF);
  if (!mqtt.connect(id, "bblp", s.code)) {
    int rc = mqtt.state();
    tls.stop();
    bool denied = rc == MQTT_CONNECT_BAD_CREDENTIALS || rc == MQTT_CONNECT_UNAUTHORIZED;
    setLink(denied ? LINK_BAD_CODE : LINK_MQTT_FAILED);
    return denied ? 60000 : 15000;
  }
  if (!s.hasPin) {
    Settings now = settingsGet();                    // do not overwrite newer changes
    if (!strcmp(now.serial, s.serial) && !strcmp(now.ip, s.ip)) {
      memcpy(now.pin, fp, 32);
      now.hasPin = true;
      settingsSave(now);
      s = now;
    }
  }
  char topic[48];
  snprintf(topic, sizeof(topic), "device/%s/report", s.serial);   // wildcards are refused by the printer
  mqtt.subscribe(topic);
  {
    Lock l(mtx);
    lastMsg = connectedAt = millis();
    reconnects++;
    (*state).remove("print");                        // what it said before the gap may be over
    if (millis() - plate.lastSeen > core::PlateGuard::MISSED_MS) plate.clean = plate.seenEmpty = false;
  }
  askStatus(s.serial);
  ask(s.serial, "{\"info\":{\"sequence_id\":\"2\",\"command\":\"get_version\"}}");
  if (!startPrinter) startPrinter = millis();
  setLink(LINK_ONLINE);
  streamPoke();                                      // it fetches the first camera picture after a start
  return 0;
}

// Reports the two modes once they are known, and each time they change.
static void checkModes(core::Mode lan) {
  Lock l(mtx);
  core::Mode dev = core::developerMode(state->as<JsonVariantConst>());
  if (lan != core::MODE_UNKNOWN && lan != lanOnly) {
    lanOnly = lan;
    addEvent(lan == core::MODE_ON ? "LAN Only mode is on" : "LAN Only mode is off");
  }
  if (dev != core::MODE_UNKNOWN && dev != devMode) {
    devMode = dev;
    addEvent(dev == core::MODE_ON ? "Developer Mode is on" : "Developer Mode is off");
  }
}

static volatile bool leaving = false, left = false;
void printerLeave() {
  leaving = true;
  for (int i = 0; i < 30 && !left; i++) delay(100);
}

static void task(void*) {
  Settings s = settingsGet();
  uint32_t nextTry = 0, lastAsk = 0, lastCheck = 0, listenSince = millis();
  core::Mode lan = core::MODE_UNKNOWN;
  char shown[21] = "";
  for (;;) {
    if (leaving) {
      if (!left) { mqtt.disconnect(); tls.stop(); left = true; }
      delay(100);
      continue;
    }
    if (reconfigure) {
      reconfigure = false;
      mqtt.disconnect();
      tls.stop();
      s = settingsGet();
      nextTry = listenSince = millis();
      lastCheck = millis() - 500;
      gate = core::LanGate();
      if (strcmp(shown, s.serial)) {                 // another printer: start clean
        Lock l(mtx);
        state->clear();
        ctl.queued = ctl.waiting = ctl.hasResult = false;
        mover = core::Mover();
        watch = core::Watch();
        pauseClock = core::PauseClock();
        lanOnly = devMode = core::MODE_UNKNOWN;
        evCount = evHead = 0;
        if (shown[0]) snapForget(CAM_PRINTER);       // that picture shows another printer
        if (shown[0] && pauseAt.layer) {             // not at the hub's own start: then it is still wanted
          pauseAt.clear();
          pauseAtSave(0, "", 0);
        }
        strlcpy(shown, s.serial, sizeof(shown));
      }
    }
    if (!s.printerReady() || camOnlyGet()) { setLink(LINK_UNCONFIGURED); delay(200); continue; }
    if (WiFi.status() != WL_CONNECTED) {
      if (mqtt.connected()) { mqtt.disconnect(); tls.stop(); }
      setLink(LINK_NO_WIFI);
      nextTry = listenSince = millis();
      delay(200);
      continue;
    }
    if (millis() - lastCheck >= 500) {
      lastCheck = millis();
      lan = discoveryLanOnly(s.serial, s.ip);
      if (!startHeard && lan != core::MODE_UNKNOWN) startHeard = millis();
      gate.update(lan, mqtt.connected(), millis());
      checkModes(lan);
    }
    if (gate.blocked) {
      if (linkState != LINK_LAN_OFF) {
        mqtt.disconnect();
        tls.stop();
        setLink(LINK_LAN_OFF);
        Lock l(mtx);
        state->clear();                              // nothing old on the page
        devMode = core::MODE_UNKNOWN;
        addEvent("Not connected to the printer: LAN Only mode is off");
      }
      nextTry = millis();
      delay(200);
      continue;
    }
    if (!mqtt.connected() && lan == core::MODE_UNKNOWN && millis() - listenSince < core::LanGate::LISTEN_MS) {
      setLink(LINK_CONNECTING);                      // hear which mode it is in before sending the access code
      delay(100);
      continue;
    }
    if (!mqtt.connected()) {
      if (linkState == LINK_ONLINE) { setLink(LINK_CONNECTING); nextTry = millis() + 2000; }
      if ((int32_t)(millis() - nextTry) < 0) { delay(100); continue; }
      nextTry = connectPrinter(s) + millis();
      lastAsk = millis();
      continue;
    }
    mqtt.loop();
    if (mqtt.connected()) { runCommands(s.serial); runMoves(s.serial); }
    uint32_t quiet;
    { Lock l(mtx); quiet = millis() - lastMsg; }
    if (quiet > SILENCE_LIMIT) { mqtt.disconnect(); tls.stop(); continue; }
    if (millis() - lastAsk > PUSHALL_EVERY) { lastAsk = millis(); askStatus(s.serial); }
    delay(10);
  }
}

void printerBegin() {
  state = new JsonDocument(PsramAllocator::get());
  plate.dirty = plateGet();
  pauseAt.layer = pauseAtGet(pauseAt.job, sizeof(pauseAt.job), pauseAt.low);
  if (!pauseAt.job[0]) pauseAt.clear();              // without a name it would fit any print
  events = (Event*)heap_caps_calloc(MAX_EVENTS, sizeof(Event), MALLOC_CAP_SPIRAM);
  Serial.printf("Error descriptions: %u\n", (unsigned)errorTable.count());
  mqtt.setBufferSize(MQTT_BUFFER);
  mqtt.setCallback(onMessage);
  mqtt.setKeepAlive(30);
  mqtt.setSocketTimeout(10);
  xTaskCreatePinnedToCore(task, "printer", 12288, nullptr, 2, nullptr, 1);
}

void printerPlateClean() {
  Lock l(mtx);
  bool was = plate.dirty, wasClean = plate.clean;
  plate.markClean();
  if (was) plateSave(false);
  if (was || plate.clean != wasClean) addEvent("Plate marked clean");
}

void printerPlateSeenEmpty() {
  Lock l(mtx);
  if (!plate.dirty) return;
  plate.looksEmpty();
  plateSave(false);
  addEvent("The camera sees an empty plate");
}

void printerPlateNotClean() {
  Lock l(mtx);
  if (!plate.clean && !plate.seenEmpty) return;
  plate.clean = plate.seenEmpty = false;
  addEvent("Plate marked not clean");
}

void printerReconfigure() {
  { Lock l(mtx); plate.clean = plate.seenEmpty = false; }              // it may be another printer
  reconfigure = true;
}
void printerPlateInfo(PlateInfo& i) {
  Lock l(mtx);
  JsonVariantConst p = (*state)["print"];
  i.online = linkState == LINK_ONLINE;
  i.dirty = plate.dirty && !plate.active;
  i.finished = !strcmp(p["gcode_state"] | "", "FINISH");   // after a stop the plate can be anywhere
  i.active = core::isActive(p["gcode_state"] | "");
  i.lightOn = false;
  for (JsonVariantConst l : p["lights_report"].as<JsonArrayConst>())
    if (!strcmp(l["node"] | "", "chamber_light")) i.lightOn = !strcmp(l["mode"] | "", "on");
  i.a1mini = false;
  for (JsonVariantConst m : (*state)["info"]["module"].as<JsonArrayConst>())
    if (strstr(m["product_name"] | "", "A1 mini")) i.a1mini = true;
}
int printerPauseAt() { Lock l(mtx); return pauseAt.layer; }
bool printerActive() {
  Lock l(mtx);
  if (linkState == LINK_ONLINE && !allThere()) return plate.active;            // just reconnected: as it was
  return core::isActive((*state)["print"]["gcode_state"] | "");
}
bool printerOnline() { return linkState == LINK_ONLINE; }
bool printerLanOff() { return linkState == LINK_LAN_OFF; }

void printerStatus(JsonObject out) {
  static const char* const NAMES[] = {"unconfigured", "no_wifi", "connecting", "online",
                                      "unreachable", "bad_code", "cert_changed", "mqtt_failed", "lan_off"};
  Lock l(mtx);
  JsonObject k = out["link"].to<JsonObject>();
  k["state"] = NAMES[linkState];
  k["messages"] = messages;
  k["bad_messages"] = badMessages;
  k["connects"] = reconnects;
  if (messages) k["data_age_s"] = (millis() - lastMsg) / 1000;
  core::buildSummary(state->as<JsonVariantConst>(), out["printer"].to<JsonObject>(), &errorTable);
  if (lanOnly != core::MODE_UNKNOWN) out["printer"]["lan_only"] = lanOnly == core::MODE_ON;
  if (devMode != core::MODE_UNKNOWN) out["printer"]["developer_mode"] = devMode == core::MODE_ON;
  if (plate.dirty && !plate.active) out["printer"]["plate"] = "dirty";      // nothing during a print: too late to help
  out["printer"]["plate_clean"] = plate.clean && allThere();
  if (plate.seenEmpty && allThere()) out["printer"]["plate_seen"] = "empty";
  if (pauseClock.paused) {
    JsonObject p = out["printer"]["pause"].to<JsonObject>();
    p["seconds"] = pauseClock.seconds(millis());
    p["count"] = pauseClock.count;
    p["from_start"] = pauseClock.fromStart;
  }
  JsonObject c = out["controls"].to<JsonObject>();
  c["enabled"] = controlsGet();
  c["pending"] = ctl.queued || ctl.waiting;
  if (pauseAt.layer) c["pause_at"] = pauseAt.layer;
  if (c["enabled"]) {
    JsonObject o = c["move"].to<JsonObject>();
    o["on"] = movesGet();
    if (movesGet()) {
      JsonArray w = o["wait"].to<JsonArray>();       // why Home can't be pressed now. Without homing first, nothing else can
      if (const char* e = moveNever()) w.add(e);
      else if (!mover.busy()) { core::MoveLock m = moveLockNow(core::FOR_HOME); for (int i = 0; i < m.n; i++) w.add(m.why[i]); }
      o["busy"] = mover.busy();
      if (mover.busy() && mover.phase != core::Mover::MOVE) o["homing"] = true;
      o["known"] = mover.homing.known;
      if (mover.homing.known) { JsonArray p = o["at"].to<JsonArray>(); p.add(mover.at.x / 10.0); p.add(mover.at.y / 10.0); p.add(mover.at.z / 10.0); }
      if (mover.hasResult && millis() - mover.resultAt < SHOW_MS) { o["ok"] = mover.ok; o["text"] = mover.text; }
    }
  }
  if (ctl.hasResult && millis() - ctl.at < SHOW_MS) { c["ok"] = ctl.ok; c["text"] = ctl.text; }
  JsonArray ev = out["events"].to<JsonArray>();
  for (int i = 1; i <= evCount; i++) {
    auto& e = events[(evHead - i + MAX_EVENTS) % MAX_EVENTS];
    JsonObject o = ev.add<JsonObject>();
    o["age_s"] = (millis() - e.at) / 1000;
    o["text"] = e.text;
  }
}

void printerMetrics(hist::Metrics& m) {
  Lock l(mtx);
  m.online = linkState == LINK_ONLINE;
  hist::readMetrics(state->as<JsonVariantConst>(), m);
  if (!allThere()) m.state[0] = 0;
}

void printerRaw(String& out) {
  Lock l(mtx);
  out.reserve(measureJson(*state) + 1);
  serializeJson(*state, out);
}
