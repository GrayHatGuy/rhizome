// Print statistics and log formatting. Portable: tested on a PC in test/host.
#pragma once
#include <ArduinoJson.h>
#include <time.h>
#include <string>
#include "core.h"
#include "filament_core.h"

namespace hist {

struct Metrics {
  bool online = false;
  char state[16] = "", name[128] = "", file[96] = "";
  int stage = -1, layer = 0, layers = 0, progress = 0, remaining = 0, speed = 0, rssi = 0;
  float nozzle = 0, nozzleT = 0, bed = 0, bedT = 0, chamber = NAN;   // NAN = no sensor
  float fan[4] = {0, 0, 0, 0};                                       // part, aux, chamber, heatbreak, in %
  uint32_t error = 0;
  fil::Spool spool;                                                  // the one it prints from
  bool single = false;                                               // no AMS: there is only the spool holder
};
static const char* const FAN[4] = {"part", "aux", "chamber", "heatbreak"};

inline void readMetrics(JsonVariantConst state, Metrics& m) {
  JsonVariantConst p = state["print"];
  snprintf(m.state, sizeof(m.state), "%s", p["gcode_state"] | "");
  snprintf(m.name, sizeof(m.name), "%s", p["subtask_name"] | "");
  snprintf(m.name, sizeof(m.name), "%s", fil::whole(m.name).c_str());
  snprintf(m.file, sizeof(m.file), "%s", p["gcode_file"] | "");
  m.stage = p["stg_cur"].isNull() ? -1 : p["stg_cur"].as<int>();
  m.layer = p["layer_num"].as<int>();
  m.layers = p["total_layer_num"].as<int>();
  m.progress = p["mc_percent"].as<int>();
  m.remaining = p["mc_remaining_time"].as<int>();
  m.speed = p["spd_lvl"].as<int>();
  m.rssi = atoi(p["wifi_signal"] | "0");
  m.nozzle = p["nozzle_temper"].as<float>();
  m.nozzleT = p["nozzle_target_temper"].as<float>();
  m.bed = p["bed_temper"].as<float>();
  m.bedT = p["bed_target_temper"].as<float>();
  float c = p["chamber_temper"].isNull() ? 5.0f : p["chamber_temper"].as<float>();
  m.chamber = c == 5.0f ? NAN : c;
  m.fan[0] = core::fanPct(p["cooling_fan_speed"]);
  m.fan[1] = core::fanPct(p["big_fan1_speed"]);
  m.fan[2] = core::fanPct(p["big_fan2_speed"]);
  m.fan[3] = core::fanPct(p["heatbreak_fan_speed"]);
  fil::active(p, m.spool);
  m.single = p["ams"]["ams"].size() == 0;
  m.error = p["print_error"].as<uint32_t>();
  if (!m.error)
    for (JsonVariantConst h : p["hms"].as<JsonArrayConst>()) {
      uint32_t a = h["attr"].as<uint32_t>(), k = h["code"].as<uint32_t>();
      if (!core::isNotice(a, k)) { m.error = a ^ k ^ 0x80000000u; if (!m.error) m.error = 1; break; }
    }
}

// Time-weighted min / average / max, and the share of time at 0 and 100 (for fans).
struct Stat {
  float mn = 0, mx = 0;
  double sum = 0;
  uint32_t ms = 0, ms0 = 0, ms100 = 0;
  void add(float v, uint32_t dt) {
    if (isnan(v) || !dt) return;
    if (!ms || v < mn) mn = v;
    if (!ms || v > mx) mx = v;
    sum += (double)v * dt;
    ms += dt;
    if (v <= 0) ms0 += dt;
    if (v >= 100) ms100 += dt;
  }
  float avg() const { return ms ? (float)(sum / ms) : NAN; }
  void save(JsonArray a) const { a.add(mn); a.add(mx); a.add(sum); a.add(ms); a.add(ms0); a.add(ms100); }
  void load(JsonVariantConst a) { mn = a[0]; mx = a[1]; sum = a[2]; ms = a[3]; ms0 = a[4]; ms100 = a[5]; }
};

// Largest distance from the target, and the share of time more than 5 degrees off.
struct Dev {
  float mx = 0;
  uint32_t ms = 0, off = 0;
  void add(float v, float target, uint32_t dt) {
    if (target <= 0) return;
    float d = fabsf(v - target);
    if (d > mx) mx = d;
    ms += dt;
    if (d > 5) off += dt;
  }
  void save(JsonArray a) const { a.add(mx); a.add(ms); a.add(off); }
  void load(JsonVariantConst a) { mx = a[0]; ms = a[1]; off = a[2]; }
};

inline bool logSafeName(const char* s) {           // "jobs.csv", "prints/20261222_203400.csv"
  if (!s) return false;
  if (!strncmp(s, "prints/", 7)) s += 7;
  size_t n = strlen(s);
  if (n < 5 || n > 40 || s[0] == '.' || strcmp(s + n - 4, ".csv")) return false;
  for (; *s; s++) if (!isalnum((unsigned char)*s) && *s != '_' && *s != '-' && *s != '.') return false;
  return true;
}

// Text as one CSV cell. Cells that a spreadsheet would run as a formula get an apostrophe.
inline void csvText(std::string& o, const char* s) {
  o += '"';
  while (*s && (unsigned char)*s < 32) s++;          // left out below, so what comes after them is the first letter
  if (strchr("=+-@", *s) && *s) o += '\'';
  for (; *s; s++) {
    if ((unsigned char)*s < 32) continue;
    if (*s == '"') o += '"';
    o += *s;
  }
  o += '"';
}
inline void csvNum(std::string& o, double v, int dec) {
  char b[24];
  o += ',';
  if (isnan(v)) return;
  snprintf(b, sizeof(b), "%.*f", dec, v);
  o += b;
}

inline bool clockOk(time_t t) { return t > 1700000000; }
inline std::string localTime(time_t t, int tzMin, const char* fmt = "%Y-%m-%d %H:%M:%S") {
  if (!clockOk(t)) return "";
  t += tzMin * 60;
  struct tm g;
  gmtime_r(&t, &g);
  char b[32];
  strftime(b, sizeof(b), fmt, &g);
  return b;
}

inline const char* eventType(const char* t) {
  auto is = [&](const char* p) { return !strncmp(t, p, strlen(p)); };
  if (is("Error") || is("Health message")) return "error";
  if (is("Software notice")) return "notice";
  if (is("Stage:")) return "stage";
  if (is("Printer connect") || is("Wi-Fi") || is("Connection lost") || is("LAN Only") || is("Developer Mode") || is("Not connected")) return "connection";
  if (is("Hub") || is("Updat") || is("Filament") || is("The update")) return "hub";
  if (is("Sent:") || is("Printer accepted") || is("Printer refused") || is("Not sent") || is("The printer did not") || is("Could not")) return "control";
  return "print";
}

// Events from before the hub knew the time. They get theirs as soon as it does.
struct Undated {
  struct Item { uint32_t ms; std::string text; };
  std::vector<Item> list;
  static std::string row(const std::string& time, const std::string& text) {
    std::string r = time + "," + eventType(text.c_str()) + ",";
    csvText(r, text.c_str());
    return r + "\r\n";
  }
  void add(uint32_t ms, const char* text) { if (list.size() < 60) list.push_back(Item{ms, text}); }
  // The finished rows, or nothing while it is worth waiting for the clock.
  std::string take(uint32_t ms, time_t now, int tz, bool giveUp) {
    std::string o;
    if (!clockOk(now) && !giveUp) return o;
    for (const Item& i : list) o += row(clockOk(now) ? localTime(now - (ms - i.ms) / 1000, tz) : "", i.text);
    list.clear();
    return o;
  }
};

struct Job {
  enum Event { NONE, STARTED, ENDED };
  bool active = false, partial = false;
  char name[128] = "", id[24] = "", result[20] = "";
  uint32_t total = 0, printing = 0, heatup = 0, paused = 0, offline = 0;   // ms
  int pauses = 0, errors = 0, speedChanges = 0, layer = 0, layers = 0, progress = 0, speed = 0;
  uint32_t estimateS = 0;                         // from the print file; 0 = unknown
  float grams = 0, metres = 0;
  fil::Mix mix;
  bool wasPaused = false;
  uint32_t lastError = 0;
  Stat nozzle, bed, chamber, fan[4];
  Dev nozzleDev, bedDev;

  Event tick(const Metrics& m, uint32_t dt) {
    if (!m.online || !m.state[0]) {                 // keep the print open through a lost connection
      if (active) { total += dt; offline += dt; }
      return NONE;
    }
    bool on = core::isActive(m.state);
    if (!active) {
      if (!on) return NONE;
      *this = Job();
      active = true;
      partial = m.layer > 1 || m.progress > 1;      // the hub joined after the start
      snprintf(name, sizeof(name), "%s", m.name);
      layer = m.layer; progress = m.progress; speed = m.speed; lastError = m.error;
      return STARTED;
    }
    bool other = on && ((m.name[0] && name[0] && strcmp(m.name, name)) ||
                        (m.layer + 1 < layer && m.progress + 5 < progress));
    if (!on || other) {
      const char* r = other ? "unknown" : !strcmp(m.state, "FINISH") ? "finished" :
                      !strcmp(m.state, "FAILED") ? "stopped or failed" : "ended";
      snprintf(result, sizeof(result), "%s", r);
      if (!strcmp(r, "finished")) { progress = 100; if (m.layer) layer = m.layer; }
      active = false;
      return ENDED;
    }
    if (!name[0]) snprintf(name, sizeof(name), "%s", m.name);
    total += dt;
    layer = m.layer; layers = m.layers; progress = m.progress;
    if (m.speed && speed && m.speed != speed) speedChanges++;
    if (m.speed) speed = m.speed;
    if (m.error && m.error != lastError) errors++;
    lastError = m.error;
    bool pause = !strcmp(m.state, "PAUSE");
    if (pause && !wasPaused) pauses++;
    wasPaused = pause;
    // Statistics cover actual printing: heating up, calibration and pauses are only timed.
    bool print = !strcmp(m.state, "RUNNING") && m.layer >= 1 && (m.stage <= 0 || m.stage == 255);
    if (pause) paused += dt;
    else if (!print) heatup += dt;
    else {
      printing += dt;
      mix.add(m.spool, dt);
      nozzle.add(m.nozzle, dt);
      bed.add(m.bed, dt);
      chamber.add(m.chamber, dt);
      for (int i = 0; i < 4; i++) fan[i].add(m.fan[i], dt);
      nozzleDev.add(m.nozzle, m.nozzleT, dt);
      bedDev.add(m.bed, m.bedT, dt);
    }
    return NONE;
  }

  void save(JsonDocument& d) const {
    d["v"] = 1; d["name"] = name; d["id"] = id; d["partial"] = partial;
    d["est"] = estimateS; d["g"] = grams; d["m"] = metres;
    mix.save(d["mix"].to<JsonArray>());
    JsonArray t = d["t"].to<JsonArray>();
    for (uint32_t x : {total, printing, heatup, paused, offline}) t.add(x);
    JsonArray n = d["n"].to<JsonArray>();
    for (int x : {pauses, errors, speedChanges, layer, layers, progress, speed}) n.add(x);
    nozzle.save(d["nozzle"].to<JsonArray>()); bed.save(d["bed"].to<JsonArray>()); chamber.save(d["chamber"].to<JsonArray>());
    for (int i = 0; i < 4; i++) fan[i].save(d["fan"][i].to<JsonArray>());
    nozzleDev.save(d["nd"].to<JsonArray>()); bedDev.save(d["bd"].to<JsonArray>());
  }
  bool load(JsonVariantConst d) {
    if (d["v"].as<int>() != 1 || !d["t"].is<JsonArrayConst>()) return false;
    *this = Job();
    active = true;
    partial = d["partial"];
    snprintf(name, sizeof(name), "%s", d["name"] | "");
    snprintf(id, sizeof(id), "%s", d["id"] | "");
    estimateS = d["est"]; grams = d["g"]; metres = d["m"];
    mix.load(d["mix"]);
    total = d["t"][0]; printing = d["t"][1]; heatup = d["t"][2]; paused = d["t"][3]; offline = d["t"][4];
    pauses = d["n"][0]; errors = d["n"][1]; speedChanges = d["n"][2]; layer = d["n"][3]; layers = d["n"][4]; progress = d["n"][5]; speed = d["n"][6];
    nozzle.load(d["nozzle"]); bed.load(d["bed"]); chamber.load(d["chamber"]);
    for (int i = 0; i < 4; i++) fan[i].load(d["fan"][i]);
    nozzleDev.load(d["nd"]); bedDev.load(d["bd"]);
    return true;
  }

  static const char* header() {
    return "end,start,name,result,partial,duration_s,printing_s,heatup_s,paused_s,offline_s,pauses,errors,speed_changes,"
           "layers,total_layers,progress,"
           "nozzle_min,nozzle_avg,nozzle_max,nozzle_max_dev,nozzle_pct_off5,"
           "bed_min,bed_avg,bed_max,bed_max_dev,bed_pct_off5,chamber_min,chamber_avg,chamber_max,"
           "fan_part_min,fan_part_avg,fan_part_max,fan_part_pct0,fan_part_pct100,"
           "fan_aux_min,fan_aux_avg,fan_aux_max,fan_aux_pct0,fan_aux_pct100,"
           "fan_chamber_min,fan_chamber_avg,fan_chamber_max,fan_chamber_pct0,fan_chamber_pct100,"
           "fan_heatbreak_min,fan_heatbreak_avg,fan_heatbreak_max,fan_heatbreak_pct0,fan_heatbreak_pct100,samples,estimated_s,filament_g,filament_m,filament_type,filament_color,filament_used_g\r\n";
  }
  std::string row(time_t now, int tz) const {
    std::string o;
    o += localTime(now, tz) + "," + (clockOk(now) ? localTime(now - total / 1000, tz) : "") + ",";
    csvText(o, name);
    o += std::string(",") + result + (partial ? ",yes" : ",no");
    for (uint32_t x : {total, printing, heatup, paused, offline}) csvNum(o, x / 1000, 0);
    for (int x : {pauses, errors, speedChanges, layer, layers, progress}) csvNum(o, x, 0);
    auto st = [&](const Stat& s) { csvNum(o, s.ms ? s.mn : NAN, 1); csvNum(o, s.avg(), 1); csvNum(o, s.ms ? s.mx : NAN, 1); };
    auto dv = [&](const Dev& d) { csvNum(o, d.ms ? d.mx : NAN, 1); csvNum(o, d.ms ? 100.0 * d.off / d.ms : NAN, 1); };
    st(nozzle); dv(nozzleDev); st(bed); dv(bedDev); st(chamber);
    for (const Stat& s : fan) { st(s); csvNum(o, s.ms ? 100.0 * s.ms0 / s.ms : NAN, 1); csvNum(o, s.ms ? 100.0 * s.ms100 / s.ms : NAN, 1); }
    o += ',';
    if (id[0]) o += std::string("prints/") + id + ".csv";
    csvNum(o, estimateS ? (double)estimateS : NAN, 0);
    csvNum(o, grams > 0 ? grams : NAN, 1);
    csvNum(o, metres > 0 ? metres : NAN, 1);
    std::string ty, co, us;                          // "PLA;PETG", "#9B9EA0;#FFFFFF", "12.3;4.5"
    double g = fil::usedGrams(grams, !strcmp(result, "finished"), progress, printing >= 1000);
    for (int i = 0; i < mix.n; i++) {
      char b[16];
      if (i) { ty += ';'; co += ';'; us += ';'; }
      ty += mix.spool[i].type;
      if (mix.spool[i].color[0]) co += std::string("#") + mix.spool[i].color;
      snprintf(b, sizeof(b), "%.1f", g * mix.share(i));
      if (g > 0) us += b;
    }
    if (!mix.n && g > 0) { char b[16]; snprintf(b, sizeof(b), "%.1f", g); us = b; }
    o += ',';
    if (!ty.empty()) csvText(o, ty.c_str());
    return o + "," + co + "," + us + "\r\n";
  }
};

inline const char* sampleHeader() {
  return "time,elapsed_s,state,stage,progress,layer,total_layers,remaining_min,nozzle,nozzle_target,bed,bed_target,chamber,"
         "fan_part,fan_aux,fan_chamber,fan_heatbreak,speed_level,printer_rssi\r\n";
}
inline std::string sampleRow(const Metrics& m, uint32_t elapsedS, time_t now, int tz) {
  std::string o = localTime(now, tz);
  csvNum(o, elapsedS, 0);
  o += std::string(",") + (m.online ? m.state : "OFFLINE");
  if (!m.online) return o + ",,,,,,,,,,,,,,,,\r\n";
  for (int x : {m.stage, m.progress, m.layer, m.layers, m.remaining}) csvNum(o, x, 0);
  for (float x : {m.nozzle, m.nozzleT, m.bed, m.bedT, m.chamber}) csvNum(o, x, 1);
  for (float x : m.fan) csvNum(o, x, 0);
  csvNum(o, m.speed, 0);
  csvNum(o, m.rssi, 0);
  return o + "\r\n";
}

}  // namespace hist
