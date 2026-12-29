// Portable logic: no Arduino or ESP-IDF calls, so test/host can run it on a PC.
#pragma once
#include <ArduinoJson.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "error_core.h"

namespace core {

// ---------- Input checks ----------
inline bool validSerial(const char* s) {
  size_t n = s ? strlen(s) : 0;
  if (n < 8 || n > 20) return false;
  for (; *s; s++) if (!isalnum((unsigned char)*s)) return false;
  return true;
}

// Why the hub could not join a Wi-Fi, from the driver's reason number, for the setup page. "" = can't say.
inline const char* wifiWhy(int reason) {
  if (reason == 201) return "not_found";             // no network of this name was seen
  if (reason == 15 || reason == 202 || reason == 204) return "password";   // the handshake or the sign-in failed
  return "";
}

// The saved access code only goes to the printer it was entered for. Another address needs it again.
inline bool needsCode(const char* serial, const char* ip, const char* oldSerial, const char* oldIp, const char* oldCode) {
  return !*oldCode || strcmp(serial, oldSerial) || strcmp(ip, oldIp);
}

inline bool validIp(const char* s) {
  if (!s || !*s) return false;
  int parts = 0;
  while (true) {
    int v = 0, d = 0;
    while (isdigit((unsigned char)*s)) { v = v * 10 + (*s++ - '0'); if (++d > 3) return false; }
    if (!d || v > 255) return false;
    parts++;
    if (*s == '\0') return parts == 4;
    if (*s++ != '.' || parts == 4) return false;
  }
}

inline bool validCode(const char* s) {
  size_t n = s ? strlen(s) : 0;
  if (n < 4 || n > 31) return false;
  for (; *s; s++) if (!isgraph((unsigned char)*s)) return false;
  return true;
}

// Network camera address: IPv4 with an optional port. Splits it when ip/port are given.
inline bool parseCamHost(const char* s, char ip[16], uint16_t& port) {
  const char* c = s ? strchr(s, ':') : nullptr;
  size_t n = !s ? 0 : c ? (size_t)(c - s) : strlen(s);
  if (n == 0 || n > 15) return false;
  memcpy(ip, s, n);
  ip[n] = 0;
  port = 80;
  if (c) {
    char* end;
    if (!isdigit((unsigned char)c[1])) return false;
    long p = strtol(c + 1, &end, 10);
    if (*end || p < 1 || p > 65535) return false;
    port = (uint16_t)p;
  }
  return validIp(ip);
}

// null if it may be a new hub password. Older, shorter ones still log in.
inline const char* weakPassword(const char* pw) {
  size_t n = strlen(pw), kinds = 0;
  for (size_t i = 0; i < n; i++) kinds += strchr(pw, pw[i]) == pw + i;      // different characters
  if (n > 64) return "The hub password can have up to 64 characters";
  if (n < 16) return "The hub password needs at least 16 characters. A few words are easiest";
  return kinds < 6 ? "The hub password has too few different characters" : nullptr;
}

// Complete JPEG: start marker first, end marker in the last bytes (some cameras pad after it).
// Camera numbers, as stored and used in URLs: 1 hub, 3 printer, and 2, 4, 5, 6 the four
// network cameras. (2 and 3 were in use before there was more than one network camera.)
static const int CAM_IDS = 7, NET_CAMS = 4;
inline int netSlot(int cam) { return cam == 2 ? 0 : cam >= 4 && cam <= 6 ? cam - 3 : -1; }
inline int netCam(int slot) { return slot == 0 ? 2 : slot + 3; }

// The password in "Basic <base64 of name:password>", as the hub sends it to a network camera. False if it isn't one.
inline bool basicPassword(const char* header, char* out, size_t cap) {
  if (strncmp(header, "Basic ", 6)) return false;
  static const char B[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  char plain[80];
  size_t n = 0;
  uint32_t bits = 0;
  int have = 0;
  for (const char* p = header + 6; *p && *p != '='; p++) {
    const char* at = strchr(B, *p);
    if (!at) return false;
    bits = bits << 6 | (uint32_t)(at - B);
    if ((have += 6) < 8) continue;
    have -= 8;
    if (n + 1 >= sizeof(plain) || !(plain[n++] = (char)(bits >> have & 0xFF))) return false;
  }
  plain[n] = 0;
  const char* colon = strchr(plain, ':');
  if (!colon || strlen(colon + 1) >= cap) return false;
  strcpy(out, colon + 1);
  return true;
}

// Access tokens (or passwords) of the network cameras, in the order of their list. One belongs to an address: it moves with it to
// another place in the list, and is never sent to a different address.
struct CamPasswords { char p[NET_CAMS][33]; };
inline CamPasswords camPasswords(const char oldHost[NET_CAMS][22], const CamPasswords& old, const char host[NET_CAMS][22], const CamPasswords& entered) {
  CamPasswords n;
  memset(&n, 0, sizeof(n));
  for (int i = 0; i < NET_CAMS; i++) {
    if (!host[i][0]) continue;
    if (entered.p[i][0]) { memcpy(n.p[i], entered.p[i], sizeof(n.p[i])); continue; }
    for (int k = 0; k < NET_CAMS; k++) if (!strcmp(oldHost[k], host[i])) memcpy(n.p[i], old.p[k], sizeof(n.p[i]));
  }
  return n;
}

// Which camera's snapshot is due next, or -1. One at a time, longest overdue first.
struct SnapPlan {
  uint32_t next[CAM_IDS] = {0};
  bool seen[CAM_IDS] = {false};
  int pick(const bool on[CAM_IDS], uint32_t now) const {
    int best = -1;
    int32_t late = -1;
    for (int i = 1; i < CAM_IDS; i++) {
      if (!on[i]) continue;
      int32_t l = seen[i] ? (int32_t)(now - next[i]) : 0x7fffffff;
      if (l >= 0 && l > late) { late = l; best = i; }
    }
    return best;
  }
  void done(int cam, uint32_t now, bool ok) {
    // The printer needs a new encrypted connection each time, so it is asked less often.
    seen[cam] = true;
    next[cam] = now + (!ok ? 30000 : cam == 3 ? 20000 : 10000);
  }
};

inline bool looksLikeJpeg(const uint8_t* b, size_t n) {
  if (n <= 100 || b[0] != 0xFF || b[1] != 0xD8 || b[2] != 0xFF) return false;
  for (size_t i = n - 1; i > n - 64; i--)
    if (b[i] == 0xD9 && b[i - 1] == 0xFF) return true;
  return false;
}

// Printer camera: login message, and the picture size from the 16-byte header (0 = not valid).
inline void printerCamHello(const char* code, uint8_t out[80]) {
  memset(out, 0, 80);
  out[0] = 0x40;                                   // two little-endian numbers: 0x40, 0x3000
  out[5] = 0x30;
  memcpy(out + 16, "bblp", 4);
  size_t n = strlen(code);
  memcpy(out + 48, code, n < 32 ? n : 32);
}

inline size_t printerCamSize(const uint8_t h[16]) {
  uint32_t n = h[0] | (uint32_t)h[1] << 8 | (uint32_t)h[2] << 16 | (uint32_t)h[3] << 24;
  return n > 100 && n <= 512 * 1024 ? n : 0;
}

// ---------- Printer modes ----------
enum Mode : int8_t { MODE_UNKNOWN = -1, MODE_OFF = 0, MODE_ON = 1 };

// From the printer's own broadcast, the way Bambu Studio tells the two apart.
inline Mode lanOnlyMode(const char* connect) {
  if (!strcasecmp(connect, "lan") || !strcasecmp(connect, "farm")) return MODE_ON;
  return !strcasecmp(connect, "cloud") ? MODE_OFF : MODE_UNKNOWN;
}

// The hub only connects to a printer in LAN Only mode.
struct LanGate {
  static const uint32_t DROP_MS = 8000;            // more than one broadcast, before a working connection is dropped
  static const uint32_t LISTEN_MS = 12000;         // how long to wait for the first broadcast before connecting
  bool blocked = false, counting = false;
  uint32_t offSince = 0;
  void update(Mode m, bool connected, uint32_t now) {
    if (m != MODE_OFF) {
      counting = false;
      if (m == MODE_ON) blocked = false;           // unknown changes nothing: once blocked, only "lan" opens it
      return;
    }
    if (!connected) blocked = true;                // never send the access code to it
    else if (!counting) { counting = true; offSince = now; }
    else if (now - offSince >= DROP_MS) blocked = true;
  }
};

// While Developer Mode is off, the printer asks for signed commands: bit 29 of "fun" (hex text), or
// bit 4 of "flag3" where "fun" is missing. Not documented by Bambu Lab; flag3 checked on an A1 mini.
inline Mode developerMode(JsonVariantConst state) {
  JsonVariantConst p = state["print"];
  const char* fun = p["fun"] | "";
  if (*fun) {
    char* end;
    unsigned long long v = strtoull(fun, &end, 16);
    if (!*end) return v & 0x20000000ull ? MODE_OFF : MODE_ON;
  }
  if (p["flag3"].is<uint32_t>()) return p["flag3"].as<uint32_t>() & 0x10 ? MODE_OFF : MODE_ON;
  return MODE_UNKNOWN;
}

// ---------- Printer announcement (UDP 2021) ----------
struct Announcement {
  char ip[16], serial[21], model[16], name[40], version[20], connect[12], bind[12];
  int signal;
};

inline bool parseAnnouncement(const char* data, size_t len, Announcement& a) {
  memset(&a, 0, sizeof(a));
  const char *p = data, *end = data + len;
  bool bambu = false;
  while (p < end) {
    const char* eol = (const char*)memchr(p, '\n', end - p);
    if (!eol) eol = end;
    const char* colon = (const char*)memchr(p, ':', eol - p);
    if (colon) {
      const char *v = colon + 1, *ve = eol;
      while (v < ve && (*v == ' ' || *v == '\t')) v++;
      while (ve > v && (ve[-1] == '\r' || ve[-1] == ' ')) ve--;
      size_t kn = colon - p, vn = ve - v;
      auto key = [&](const char* k) { return strlen(k) == kn && strncasecmp(p, k, kn) == 0; };
      auto put = [&](char* dst, size_t cap) {
        size_t n = vn < cap - 1 ? vn : cap - 1;
        for (size_t i = 0; i < n; i++) dst[i] = (unsigned char)v[i] < 32 ? ' ' : v[i];
        dst[n] = 0;
      };
      if (key("NT")) { char t[64]; put(t, sizeof(t)); bambu = strstr(t, "bambulab") != nullptr; }
      else if (key("Location")) put(a.ip, sizeof(a.ip));
      else if (key("USN")) put(a.serial, sizeof(a.serial));
      else if (key("DevModel.bambu.com")) put(a.model, sizeof(a.model));
      else if (key("DevName.bambu.com")) put(a.name, sizeof(a.name));
      else if (key("DevVersion.bambu.com")) put(a.version, sizeof(a.version));
      else if (key("DevConnect.bambu.com")) put(a.connect, sizeof(a.connect));
      else if (key("DevBind.bambu.com")) put(a.bind, sizeof(a.bind));
      else if (key("DevSignal.bambu.com")) { char t[12]; put(t, sizeof(t)); a.signal = atoi(t); }
    }
    p = eol + 1;
  }
  return bambu && validSerial(a.serial) && validIp(a.ip);
}

// When to join the home Wi-Fi again. The Arduino core gives up for good after some kinds of failure, such as a login that the
// access point refused once. guest: a phone is on the hub's own network, which a new try would disturb.
struct Rejoin {
  static const uint32_t EVERY_MS = 30000;
  uint32_t at = 0;
  int tries = 0;
  bool due(bool up, bool guest, bool settingUp, uint32_t now) {
    if (up) { at = now; tries = 0; return false; }
    if (guest || settingUp) { at = now; return false; }
    if (now - at < EVERY_MS) return false;
    at = now;
    tries++;
    return true;
  }
};

// Why the Wi-Fi couldn't be joined, for people. The numbers are Espressif's.
inline const char* wifiReason(int r) {
  switch (r) {
    case 0: return "no answer yet";
    case 201: case 210: case 211: case 212: return "that network isn't in reach. Check the antenna, and that it is a 2.4 GHz network";
    case 2: case 15: case 202: case 204: return "it was found but refused the login. If the password is right, this passes by itself";
    case 200: return "the signal was lost";
    default: return "the access point ended it";
  }
}

// ---------- Long button press ----------
// True once when the button has been down for holdMs. Ignored until it has been seen
// released, so a pin that reads low from power-up can never trigger it.
struct LongPress {
  bool armed = false, down = false;
  uint32_t since = 0;
  bool update(bool pressed, uint32_t now, uint32_t holdMs) {
    if (!pressed) { armed = true; down = false; return false; }
    if (!armed) return false;
    if (!down) { down = true; since = now; return false; }
    if (now - since < holdMs) return false;
    armed = false;
    return true;
  }
};

// ---------- Status merging ----------
// Element identity inside arrays such as ams.ams[], tray[] and lights_report[].
inline bool sameItem(JsonVariantConst a, JsonVariantConst b) {
  for (const char* k : {"id", "node", "name"}) {
    if (!a[k].isNull() && !b[k].isNull()) return a[k] == b[k];
  }
  return false;
}

inline bool keyed(JsonArrayConst a) {
  if (a.size() == 0) return false;
  for (JsonVariantConst v : a) {
    if (!v.is<JsonObjectConst>() || (v["id"].isNull() && v["node"].isNull() && v["name"].isNull())) return false;
  }
  return true;
}

inline void merge(JsonVariant dst, JsonVariantConst src) {
  if (src.is<JsonObjectConst>() && dst.is<JsonObject>()) {
    for (JsonPairConst kv : src.as<JsonObjectConst>()) {
      JsonVariant d = dst[kv.key()];
      bool nested = (kv.value().is<JsonObjectConst>() && d.is<JsonObject>()) ||
                    (kv.value().is<JsonArrayConst>() && d.is<JsonArray>());
      if (nested) merge(d, kv.value());
      else dst[kv.key()].set(kv.value());
    }
    return;
  }
  if (src.is<JsonArrayConst>() && dst.is<JsonArray>() &&
      keyed(src.as<JsonArrayConst>()) && keyed(dst.as<JsonArrayConst>())) {
    for (JsonVariantConst s : src.as<JsonArrayConst>()) {
      bool found = false;
      for (JsonVariant d : dst.as<JsonArray>()) {
        if (sameItem(d, s)) { merge(d, s); found = true; break; }
      }
      if (!found) dst.add(s);
    }
    return;
  }
  dst.set(src);
}

// Apply one MQTT report to the kept state. Returns true if it was used.
// A full status (pushall answer) replaces "print", so removed items disappear;
// everything else only updates the fields it carries.
inline bool applyReport(JsonDocument& state, JsonVariantConst msg) {
  JsonVariantConst p = msg["print"];
  bool used = false;
  if (p.is<JsonObjectConst>()) {
    const char* cmd = p["command"] | "";
    if (strcmp(cmd, "push_status") == 0) {
      bool full = !p["msg"].isNull() && p["msg"].as<int>() == 0 &&
                  !p["gcode_state"].isNull() && !p["nozzle_temper"].isNull() && p.size() > 30;
      if (full || !state["print"].is<JsonObject>()) state["print"].set(p);
      else merge(state["print"], p);
      used = true;
    }
  }
  JsonVariantConst i = msg["info"];
  if (i.is<JsonObjectConst>() && strcmp(i["command"] | "", "get_version") == 0) {
    state["info"].set(i);
    used = true;
  }
  return used;
}

// ---------- Decoding ----------
// Community-documented stage numbers; unknown ones are shown by number.
inline const char* stageName(int s) {
  static const char* const N[] = {
    "Printing", "Leveling bed", "Preheating bed", "Vibration compensation", "Changing filament",
    "Paused (M400)", "Paused: filament ran out", "Heating nozzle", "Calibrating extrusion",
    "Scanning bed", "Inspecting first layer", "Identifying build plate", "Calibrating lidar",
    "Homing toolhead", "Cleaning nozzle", "Checking nozzle temperature", "Paused by user",
    "Paused: front cover off", "Calibrating lidar", "Calibrating flow",
    "Paused: nozzle temperature fault", "Paused: bed temperature fault", "Unloading filament",
    "Paused: skipped step", "Loading filament", "Calibrating motor noise", "Paused: AMS lost",
    "Paused: heatbreak fan slow", "Paused: chamber temperature fault", "Cooling chamber",
    "Paused by G-code", "Motor noise demo", "Paused: nozzle covered in filament",
    "Paused: cutter fault", "Paused: first layer fault", "Paused: nozzle clog"};
  return (s >= 0 && s < (int)(sizeof(N) / sizeof(N[0]))) ? N[s] : nullptr;
}

inline const char* speedName(int l) {
  static const char* const N[] = {"", "Silent", "Standard", "Sport", "Ludicrous"};
  return (l >= 1 && l <= 4) ? N[l] : "";
}

inline int fanPct(JsonVariantConst v) {     // reported as 0-15
  int x = v.as<int>();
  if (x < 0) x = 0;
  if (x > 15) x = 15;
  return (x * 100 + 7) / 15;
}

inline float round1(float x) { return roundf(x * 10) / 10; }

inline bool isActive(const char* st) {
  return !strcmp(st, "RUNNING") || !strcmp(st, "PAUSE") || !strcmp(st, "PREPARE");
}

inline void errorText(uint32_t e, char* out, size_t n) {
  snprintf(out, n, "%04X-%04X", (unsigned)(e >> 16), (unsigned)(e & 0xFFFF));
}

inline void hmsText(uint32_t attr, uint32_t code, char* out, size_t n) {
  snprintf(out, n, "%04X-%04X-%04X-%04X", (unsigned)(attr >> 16), (unsigned)(attr & 0xFFFF),
           (unsigned)(code >> 16), (unsigned)(code & 0xFFFF));
}

// Health messages that are about connected software, not the printer or the print.
// 0500-0500-0001-0031: "Studio / Suite is not compatible with this device". Comes and goes.
// 0500-0500-0001-0007: the printer refused a command because Developer Mode is off.
inline bool isRefusal(uint32_t attr, uint32_t code) { return attr == 0x05000500 && code == 0x00010007; }
inline bool isNotice(uint32_t attr, uint32_t code) {
  return (attr == 0x05000500 && code == 0x00010031) || isRefusal(attr, code);
}
inline bool refusalShown(JsonVariantConst state) {
  for (JsonVariantConst m : state["print"]["hms"].as<JsonArrayConst>())
    if (isRefusal(m["attr"].as<uint32_t>(), m["code"].as<uint32_t>())) return true;
  return false;
}

inline void addSpool(JsonVariantConst t, JsonObject o) {
  o["id"] = t["id"];
  o["type"] = t["tray_type"];
  o["brand"] = t["tray_sub_brands"];
  o["color"] = t["tray_color"];
  o["remain"] = t["remain"];
  o["preset"] = t["tray_info_idx"];
  o["temp_min"] = t["nozzle_temp_min"].as<int>();
  o["temp_max"] = t["nozzle_temp_max"].as<int>();
  o["k"] = t["k"];
}

// The printer's own calibration runs as a job named "auto_cali...". With Developer
// Mode on, an A1 mini accepts a pause during it and may then not complete the calibration.
inline bool isCalibration(JsonVariantConst state) {
  JsonVariantConst p = state["print"];
  return isActive(p["gcode_state"] | "") &&
         (strstr(p["subtask_name"] | "", "auto_cali") || strstr(p["gcode_file"] | "", "auto_cali"));
}

// The printer paused itself with an error or a question, such as 07FF-8007 "select Done or Retry". A pause by a person has
// no error code. Resuming from the hub would answer for the person at the printer, so it waits until the code is gone.
inline bool isAsking(JsonVariantConst state) {
  return !strcmp(state["print"]["gcode_state"] | "", "PAUSE") && state["print"]["print_error"].as<uint32_t>();
}

// Tidy view for the dashboard and small clients. The complete data stays in the raw state.
inline void buildSummary(JsonVariantConst state, JsonObject o, const ErrorTable* table = nullptr) {
  JsonVariantConst p = state["print"];
  if (!p.is<JsonObjectConst>()) return;
  char buf[40];
  const char* st = p["gcode_state"] | "UNKNOWN";
  o["state"] = st;
  if (isActive(st) && !p["stg_cur"].isNull()) {
    int s = p["stg_cur"].as<int>();
    o["stage_id"] = s;
    if (const char* n = stageName(s)) o["stage"] = n;
    else if (s >= 0 && s != 255) { snprintf(buf, sizeof(buf), "Stage %d", s); o["stage"] = buf; }
  }
  o["progress"] = p["mc_percent"].as<int>();
  o["remaining_min"] = p["mc_remaining_time"].as<int>();
  o["layer"] = p["layer_num"].as<int>();
  o["layers"] = p["total_layer_num"].as<int>();
  o["job"] = p["subtask_name"];
  o["file"] = p["gcode_file"];
  o["print_type"] = p["print_type"];
  if (isCalibration(state)) o["calibrating"] = true;
  if (isAsking(state)) o["asking"] = true;
  o["prepare_pct"] = p["gcode_file_prepare_percent"].as<int>();
  o["queue_position"] = p["queue_number"].as<int>();
  o["queue_total"] = p["queue_total"].as<int>();

  JsonObject t = o["temps"].to<JsonObject>();
  t["nozzle"] = round1(p["nozzle_temper"].as<float>());
  t["nozzle_target"] = round1(p["nozzle_target_temper"].as<float>());
  t["bed"] = round1(p["bed_temper"].as<float>());
  t["bed_target"] = round1(p["bed_target_temper"].as<float>());
  // Printers without a chamber sensor report a constant 5.
  if (!p["chamber_temper"].isNull() && p["chamber_temper"].as<float>() != 5.0f)
    t["chamber"] = round1(p["chamber_temper"].as<float>());

  JsonObject f = o["fans"].to<JsonObject>();
  f["part"] = fanPct(p["cooling_fan_speed"]);
  f["aux"] = fanPct(p["big_fan1_speed"]);
  f["chamber"] = fanPct(p["big_fan2_speed"]);
  f["heatbreak"] = fanPct(p["heatbreak_fan_speed"]);

  JsonObject sp = o["speed"].to<JsonObject>();
  sp["level"] = p["spd_lvl"].as<int>();
  sp["name"] = speedName(p["spd_lvl"].as<int>());
  sp["percent"] = p["spd_mag"].as<int>();

  o["wifi_dbm"] = atoi(p["wifi_signal"] | "0");
  JsonObject h = o["hardware"].to<JsonObject>();
  h["nozzle_diameter"] = p["nozzle_diameter"];
  h["nozzle_type"] = p["nozzle_type"];
  h["storage"] = p["sdcard"];
  h["filament_switch"] = p["hw_switch_state"];
  h["plate_detection"] = p["xcam"]["buildplate_marker_detector"];

  JsonObject c = o["camera"].to<JsonObject>();
  c["recording"] = p["ipcam"]["ipcam_record"];
  c["timelapse"] = p["ipcam"]["timelapse"];
  c["resolution"] = p["ipcam"]["resolution"];
  for (JsonVariantConst l : p["lights_report"].as<JsonArrayConst>())
    if (!strcmp(l["node"] | "", "chamber_light")) o["light"] = l["mode"];

  JsonArray errs = o["errors"].to<JsonArray>();
  JsonArray notices = o["notices"].to<JsonArray>();
  JsonArray faults = o["faults"].to<JsonArray>();      // the same errors with what they mean
  auto fault = [&](char* code, const char* text) {     // code is copied
    JsonObject f = faults.add<JsonObject>();
    f["code"] = code;
    f["text"] = text;
  };
  uint32_t pe = p["print_error"].as<uint32_t>();
  if (pe) { errorText(pe, buf, sizeof(buf)); errs.add(buf); fault(buf, describeError(table, pe)); }
  for (JsonVariantConst m : p["hms"].as<JsonArrayConst>()) {
    uint32_t a = m["attr"].as<uint32_t>(), c = m["code"].as<uint32_t>();
    hmsText(a, c, buf, sizeof(buf));
    (isNotice(a, c) ? notices : errs).add(buf);
    if (!isNotice(a, c)) fault(buf, describeHealth(table, a, c));
  }

  JsonObject fil = o["filament"].to<JsonObject>();
  fil["active"] = p["ams"]["tray_now"];
  if (p["vt_tray"].is<JsonObjectConst>()) addSpool(p["vt_tray"], fil["external"].to<JsonObject>());
  JsonArray units = fil["ams"].to<JsonArray>();
  for (JsonVariantConst u : p["ams"]["ams"].as<JsonArrayConst>()) {
    JsonObject uo = units.add<JsonObject>();
    uo["id"] = u["id"];
    uo["humidity"] = u["humidity"];
    uo["temp"] = u["temp"];
    JsonArray trays = uo["trays"].to<JsonArray>();
    for (JsonVariantConst tr : u["tray"].as<JsonArrayConst>()) addSpool(tr, trays.add<JsonObject>());
  }

  bool own = false;                                  // "ota" is the printer itself; an AMS has a product name too
  JsonArray mods = o["modules"].to<JsonArray>();
  for (JsonVariantConst m : state["info"]["module"].as<JsonArrayConst>()) {
    JsonObject mo = mods.add<JsonObject>();
    mo["name"] = m["name"];
    mo["sw"] = m["sw_ver"];
    mo["hw"] = m["hw_ver"];
    if (!strlen(m["product_name"] | "") || strstr(m["product_name"] | "", "AMS")) continue;
    if (o["model"].isNull() || (!own && !strcmp(m["name"] | "", "ota"))) {
      o["model"] = m["product_name"];
      own = !strcmp(m["name"] | "", "ota");
    }
  }
  o["update"] = p["upgrade_state"]["status"];
}

// ---------- Printer controls ----------
// A page can be older than the print it shows: "stop" names the print it means. Empty = not named.
inline bool samePrint(const char* job, JsonVariantConst state) {
  const char* now = state["print"]["subtask_name"] | "";
  return !*job || !*now || !strcmp(job, now);
}

// The only commands the hub can send. Returns null if allowed now, else why not.
inline const char* checkCommand(const char* action, int value, JsonVariantConst state) {
  JsonVariantConst p = state["print"];
  const char* st = p["gcode_state"] | "";
  if (!*st) return "Waiting for printer data";
  if ((!strcmp(action, "pause") || !strcmp(action, "stop") || !strcmp(action, "speed")) && isCalibration(state))
    return "The printer is calibrating. Use its own screen";
  if (!strcmp(action, "pause")) return !strcmp(st, "RUNNING") || !strcmp(st, "PREPARE") ? nullptr : "Nothing is printing";
  if (!strcmp(action, "resume")) {
    if (isAsking(state)) return "The printer reports an error. Answer it on its screen";
    return !strcmp(st, "PAUSE") ? nullptr : "The print is not paused";
  }
  if (!strcmp(action, "stop")) return isActive(st) ? nullptr : "Nothing is printing";
  if (!strcmp(action, "speed")) {
    if (value < 1 || value > 4) return "Unknown speed";
    return isActive(st) ? nullptr : "Nothing is printing";
  }
  if (!strcmp(action, "light")) return value == 0 || value == 1 ? nullptr : "Unknown light setting";
  return "Unknown command";
}

// Name the printer uses for an action.
inline const char* wireName(const char* action) {
  return !strcmp(action, "speed") ? "print_speed" : !strcmp(action, "light") ? "ledctrl" : action;
}

// The caller has passed checkCommand(), so action is one of the known words.
inline bool buildCommand(const char* action, int value, uint32_t seq, char* out, size_t n) {
  int w;
  if (!strcmp(action, "light"))
    w = snprintf(out, n, "{\"system\":{\"sequence_id\":\"%u\",\"command\":\"ledctrl\",\"led_node\":\"chamber_light\","
                 "\"led_mode\":\"%s\",\"led_on_time\":500,\"led_off_time\":500,\"loop_times\":0,\"interval_time\":0}}",
                 (unsigned)seq, value ? "on" : "off");
  else if (!strcmp(action, "speed"))
    w = snprintf(out, n, "{\"print\":{\"sequence_id\":\"%u\",\"command\":\"print_speed\",\"param\":\"%d\"}}", (unsigned)seq, value);
  else
    w = snprintf(out, n, "{\"print\":{\"sequence_id\":\"%u\",\"command\":\"%s\",\"param\":\"\"}}", (unsigned)seq, action);
  return w > 0 && (size_t)w < n;
}

enum Reply { REPLY_NONE, REPLY_OK, REPLY_REFUSED };

// Is this message the printer's answer to our command?
inline Reply commandReply(JsonVariantConst msg, const char* action, uint32_t seq, char* reason, size_t n) {
  JsonVariantConst r = msg[!strcmp(action, "light") ? "system" : "print"];
  if (strcmp(r["command"] | "", wireName(action)) || r["sequence_id"].isNull() ||
      r["sequence_id"].as<uint32_t>() != seq || r["result"].isNull()) return REPLY_NONE;
  if (!strcasecmp(r["result"] | "", "success")) return REPLY_OK;
  snprintf(reason, n, "%s", r["reason"] | "no reason given");
  return REPLY_REFUSED;
}

// Does the printer's own status show that the command took effect?
inline bool commandDone(const char* action, int value, JsonVariantConst state) {
  JsonVariantConst p = state["print"];
  const char* st = p["gcode_state"] | "";
  if (!strcmp(action, "pause")) return !strcmp(st, "PAUSE");
  if (!strcmp(action, "resume")) return !strcmp(st, "RUNNING") || !strcmp(st, "PREPARE");
  if (!strcmp(action, "stop")) return *st && !isActive(st);
  if (!strcmp(action, "speed")) return p["spd_lvl"].as<int>() == value;
  for (JsonVariantConst l : p["lights_report"].as<JsonArrayConst>())
    if (!strcmp(l["node"] | "", "chamber_light")) return !strcmp(l["mode"] | "", value ? "on" : "off");
  return false;
}

// ---------- Event list ----------
struct Watch {
  bool primed = false;
  char state[16] = "";
  int stage = -1;
  uint32_t error = 0;
  static const int MAX_HMS = 8;
  uint64_t hms[MAX_HMS] = {0};                     // active health messages that are not notices
  int hmsCount = 0;
  bool noticed = false;                            // a notice is listed once, not each time it returns
};

// How long the print has been paused, and how many times.
struct PauseClock {
  bool primed = false, active = false, paused = false;
  bool fromStart = false;                          // false: it was already paused when the hub first looked
  uint32_t since = 0;
  int count = 0;
  void update(const char* st, uint32_t now) {
    if (!*st) return;
    bool p = !strcmp(st, "PAUSE"), a = isActive(st);
    if (a && !active) count = 0;                   // a new print
    if (p && !paused) { since = now; fromStart = primed; count++; }
    primed = true; active = a; paused = p;
  }
  uint32_t seconds(uint32_t now) const { return paused ? (now - since) / 1000 : 0; }
};

// Is the last print still on the plate? The printer can't tell, so someone has to say so.
struct PlateGuard {
  enum Change { NONE, FINISHED, STARTED_DIRTY, CLEARED };
  bool dirty = false;                              // a print ended and nobody has marked the plate clean
  // Someone marked the plate clean, and nothing can have been printed since. Never saved: after a
  // hub restart or a gap in the printer's reports, a print may have been missed.
  bool clean = false;
  bool seenEmpty = false;                          // the camera saw it empty; only a hint for the person who decides
  static const uint32_t MISSED_MS = 180000;
  uint32_t lastSeen = 0;
  bool primed = false, active = false, printed = false;
  int firstLayer = 0;
  void seen(uint32_t now) {                        // with every report from the printer
    if (lastSeen && now - lastSeen > MISSED_MS) clean = seenEmpty = false;
    lastSeen = now ? now : 1;
  }
  void markClean() { dirty = seenEmpty = false; clean = primed && !active; }
  void looksEmpty() { if (dirty) { dirty = false; seenEmpty = primed && !active; } }
  // An old print is hit while the bed is leveled at the latest (seen: cleaning the nozzle went fine, leveling
  // failed). So a print that is past leveling proves the plate was clean. Not leveled: a minute into layer 1.
  enum Phase { OTHER, LEVELING, PRINTING };
  static const uint32_t FIRST_MS = 60000, LEVEL_MS = 15000;    // the report of a failure can come a little after the stage ends
  uint32_t firstAt = 0, leveledAt = 0;
  bool leveling = false;
  static Phase phase(JsonVariantConst state) {
    JsonVariantConst p = state["print"];
    if (isCalibration(state) || strcmp(p["gcode_state"] | "", "RUNNING") || p["print_error"].as<uint32_t>()) return OTHER;
    int s = p["stg_cur"].isNull() ? 0 : p["stg_cur"].as<int>();
    return s == 1 ? LEVELING : s <= 0 || s == 255 ? PRINTING : OTHER;
  }
  Change update(const char* st, int layer, Phase ph = OTHER, uint32_t now = 0) {
    if (!*st) return NONE;
    bool a = isActive(st), was = active;
    Change c = NONE;
    if (a) clean = seenEmpty = false;              // also for a print that stops before its first layer
    if (a && !was) {
      firstAt = leveledAt = 0;
      leveling = false;
      firstLayer = layer;                          // can still be the last print's number
      printed = !primed && layer >= 1;             // the hub started during a print
      if (primed && dirty) c = STARTED_DIRTY;
    } else if (a) {
      if (layer >= 1 && layer != firstLayer) printed = true;
      if (layer != firstLayer && layer < firstLayer) firstLayer = 0;
      if (ph == PRINTING && printed && layer >= 1 && !firstAt) firstAt = now ? now : 1;
      if (ph == LEVELING) { leveling = true; leveledAt = 0; }
      else if (leveling && !leveledAt) leveledAt = now ? now : 1;
      bool leveled = leveledAt && now - leveledAt >= LEVEL_MS && !strcmp(st, "RUNNING");
      bool while1 = firstAt && now - firstAt >= FIRST_MS;                                          // a minute into the first layer
      if (dirty && (leveled || (printed && (while1 || (layer >= 2 && layer != firstLayer))))) { dirty = false; c = CLEARED; }   // it was clean
    } else if (was && printed) {                   // calibration has no layers, so it doesn't count
      dirty = true;
      c = FINISHED;
    }
    primed = true;
    active = a;
    return c;
  }
};

// Pauses a print by itself when it reaches a layer. The hub does this, not the printer: it needs the
// connection at that moment. Never pauses late, when the layer has already gone by unseen.
struct PauseAt {
  enum Act { NONE, SEND, MISSED, OVER };
  static const uint32_t LATE_MS = 30000, GAP_MS = 15000;
  int layer = 0;                                   // 0 = not set
  char job[128] = "";
  bool below = false;                              // a lower layer of this print has been seen
  uint32_t lateAt = 0, lastAt = 0;                 // lastAt: the last report
  int low = 0;                                     // highest layer of this print seen so far; saved when set
  bool gapped = true;                              // no reports for a while, or the hub restarted: it may be another print

  static bool printing(JsonVariantConst p) {
    int s = p["stg_cur"].isNull() ? 0 : p["stg_cur"].as<int>();
    return !strcmp(p["gcode_state"] | "", "RUNNING") && (s <= 0 || s == 255);
  }
  void clear() { layer = low = 0; job[0] = 0; below = false; lateAt = lastAt = 0; gapped = true; }
  // Null if set, else why not.
  const char* set(int n, JsonVariantConst state) {
    JsonVariantConst p = state["print"];
    if (!isActive(p["gcode_state"] | "")) return "Nothing is printing";
    if (isCalibration(state)) return "The printer is calibrating. Use its own screen";
    if (n < 2) return "Enter a layer from 2 on";
    bool now = printing(p) || !strcmp(p["gcode_state"] | "", "PAUSE");   // before that, the numbers can be the last print's
    int at = p["layer_num"].as<int>(), all = p["total_layer_num"].as<int>();
    if (now && all > 0 && n > all) return "This print doesn't have that many layers";
    if (now && n <= at) return "That layer has already started";
    clear();
    layer = n;
    snprintf(job, sizeof(job), "%s", p["subtask_name"] | "");
    below = now;
    low = now ? at : 0;
    gapped = false;
    return nullptr;
  }
  Act update(JsonVariantConst state, uint32_t t) {
    if (!layer) return NONE;
    JsonVariantConst p = state["print"];
    const char* st = p["gcode_state"] | "";
    if (!*st || p["subtask_name"].isNull()) return NONE;   // not all there yet after a reconnect
    bool gap = lastAt && t - lastAt > GAP_MS;
    lastAt = t ? t : 1;
    gapped |= gap;
    if (!isActive(st) || (job[0] && strncmp(job, p["subtask_name"] | "", sizeof(job) - 1))) return OVER;
    if (gapped && low > 0 && !strcmp(st, "PREPARE")) return OVER;    // the same file was started again
    if (!printing(p)) return NONE;
    int at = p["layer_num"].as<int>();
    if (gapped && at + 1 < low) return OVER;
    bool late = gapped;
    gapped = false;
    if (at < layer) { if (at > low) low = at; below = true; lateAt = 0; return NONE; }
    if (below && late) return MISSED;
    if (below && at <= layer + 1) return SEND;
    if (!lateAt) lateAt = t ? t : 1;               // give a leftover number from the last print time to go
    return below || t - lateAt > LATE_MS ? MISSED : NONE;
  }
};

static const size_t EVENT_TEXT = 400;              // the longest description has about 340 characters

// Calls add(text) for each notable change since the last call.
template <typename F>
void watchEvents(Watch& w, JsonVariantConst state, F add, const ErrorTable* table = nullptr) {
  JsonVariantConst p = state["print"];
  if (p["gcode_state"].isNull()) return;
  const char* st = p["gcode_state"] | "";
  int stage = p["stg_cur"].isNull() ? -1 : p["stg_cur"].as<int>();
  uint32_t err = p["print_error"].as<uint32_t>();
  uint64_t hms[Watch::MAX_HMS];
  int n = 0;
  bool notice = false;
  for (JsonVariantConst m : p["hms"].as<JsonArrayConst>()) {
    uint32_t a = m["attr"].as<uint32_t>(), c = m["code"].as<uint32_t>();
    if (isRefusal(a, c)) {}                         // the command's own result is listed instead
    else if (isNotice(a, c)) notice = true;
    else if (n < Watch::MAX_HMS) hms[n++] = (uint64_t)a << 32 | c;
  }
  char b[EVENT_TEXT];
  if (!w.primed || strcmp(st, w.state)) {
    const char* job = p["subtask_name"] | "";
    snprintf(b, sizeof(b), "%s%s%.70s", st, *job ? ": " : "", job);
    add(b);
  }
  if (isActive(st) && stage != w.stage && stage >= 0 && stage != 255) {
    const char* n = stageName(stage);
    if (n) snprintf(b, sizeof(b), "Stage: %s", n); else snprintf(b, sizeof(b), "Stage: %d", stage);
    add(b);
  }
  if (err != w.error) {
    char e[12];
    errorText(err, e, sizeof(e));
    if (err) snprintf(b, sizeof(b), "Error %s: %s", e, describeError(table, err));
    else snprintf(b, sizeof(b), "Error cleared");
    add(b);
  }
  if (notice && !w.noticed) { w.noticed = true; add("Software notice 0500-0500-0001-0031"); }
  for (int i = 0; i < n; i++) {
    bool known = false;
    for (int k = 0; k < w.hmsCount; k++) if (w.hms[k] == hms[i]) known = true;
    if (known) continue;
    uint32_t a = (uint32_t)(hms[i] >> 32), c = (uint32_t)hms[i];
    char h[24];
    hmsText(a, c, h, sizeof(h));
    snprintf(b, sizeof(b), "Health message %s: %s", h, describeHealth(table, a, c));
    add(b);
  }
  if (!n && w.hmsCount) add("Health message cleared");
  w.primed = true;
  snprintf(w.state, sizeof(w.state), "%s", st);
  w.stage = stage; w.error = err;
  memcpy(w.hms, hms, n * sizeof(hms[0]));
  w.hmsCount = n;
}

}  // namespace core
