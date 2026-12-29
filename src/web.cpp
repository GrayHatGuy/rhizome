// Web interface and JSON API on ESP-IDF's HTTP server (own task, several clients).
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_http_server.h>
#include "app.h"
#include "filament_core.h"
#include "backup_core.h"
#include "signature.h"

#include "cam_stream.h"
#include <esp_sntp.h>

extern const char page_start[] asm("_binary_web_index_html_start");

static httpd_handle_t server;
static const int64_t SESSION_S = 7 * 24 * 3600;
static struct { char id[33]; int64_t since; } sessions[4];         // seconds since the start: millis() begins again after 49 days
static int64_t upSeconds() { return esp_timer_get_time() / 1000000; }
static int nextSession = 0;
static int failures = 0;
static uint32_t lockedAt = 0;

// ---------- Helpers (all handlers run in the one server task) ----------
static bool same(const char* a, const char* b, size_t n) {   // constant time
  uint8_t d = 0;
  for (size_t i = 0; i < n; i++) d |= a[i] ^ b[i];
  return d == 0;
}

static esp_err_t sendText(httpd_req_t* r, const char* status, const String& body) {
  httpd_resp_set_status(r, status);
  httpd_resp_set_type(r, "application/json");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  return httpd_resp_send(r, body.c_str(), body.length());
}

static esp_err_t sendJson(httpd_req_t* r, const JsonDocument& d) {
  String s;
  s.reserve(measureJson(d) + 1);
  serializeJson(d, s);
  return sendText(r, "200 OK", s);
}

static esp_err_t ok(httpd_req_t* r) { return sendText(r, "200 OK", "{\"ok\":true}"); }

static esp_err_t fail(httpd_req_t* r, const char* status, const char* msg) {
  JsonDocument d;
  d["error"] = msg;
  String s;
  serializeJson(d, s);
  return sendText(r, status, s);
}

static bool hasSession(httpd_req_t* r) {
  char id[40];
  size_t n = sizeof(id);
  if (httpd_req_get_cookie_val(r, "br", id, &n) != ESP_OK || strlen(id) != 32) return false;
  for (auto& s : sessions)
    if (s.id[0] && upSeconds() - s.since < SESSION_S && same(s.id, id, 32)) return true;
  return false;
}

static bool hasToken(httpd_req_t* r) {
  char h[80], w[33];
  if (httpd_req_get_hdr_value_str(r, "Authorization", h, sizeof(h)) != ESP_OK) return false;
  Settings s = settingsGet();
  if (core::basicPassword(h, w, sizeof(w))) return s.token[0] && strlen(w) == 32 && same(w, s.token, 32);   // another hub, for this board's camera
  return s.token[0] && strlen(h) == 39 && !strncmp(h, "Bearer ", 7) && same(h + 7, s.token, 32);
}

// JSON body. Requiring the JSON content type stops other web sites from posting here.
static bool readBody(httpd_req_t* r, JsonDocument& d, size_t most = 1024) {
  char type[40] = "";
  httpd_req_get_hdr_value_str(r, "Content-Type", type, sizeof(type));
  if (strncmp(type, "application/json", 16) || r->content_len > most) return false;
  char* buf = (char*)malloc(r->content_len + 1);
  if (!buf) return false;
  size_t got = 0;
  while (got < r->content_len) {
    int n = httpd_req_recv(r, buf + got, r->content_len - got);
    if (n <= 0) { free(buf); return false; }
    got += n;
  }
  bool good = !deserializeJson(d, (const char*)buf, got) && d.is<JsonObject>();
  free(buf);
  return good;
}

static bool copyField(JsonVariantConst v, char* dst, size_t cap) {
  const char* s = v | "";
  if (strlen(s) >= cap) return false;
  strlcpy(dst, s, cap);
  return true;
}

#define NEED_LOGIN(r) if (!hasSession(r)) return fail(r, "401 Unauthorized", "Log in first")
#define NEED_BODY(r, d) JsonDocument d; if (!readBody(r, d)) return fail(r, "400 Bad Request", "Bad request")

// ---------- Handlers ----------
static esp_err_t hPage(httpd_req_t* r) {
  httpd_resp_set_type(r, "text/html; charset=utf-8");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  httpd_resp_set_hdr(r, "X-Frame-Options", "DENY");
  httpd_resp_set_hdr(r, "Content-Security-Policy",
                     "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; "
                     "connect-src 'self'; img-src 'self' data:; frame-ancestors 'none'");
  return httpd_resp_send(r, page_start, strlen(page_start));
}

static esp_err_t hSession(httpd_req_t* r) {
  Settings s = settingsGet();
  JsonDocument d;
  d["version"] = BR_VERSION;
  d["setup"] = !s.hasAdmin;
  d["setup_network"] = wifiSetupActive();
  d["login"] = hasSession(r);
  d["camera_only"] = camOnlyGet();
  if (!s.hasAdmin) {                                 // the choice at setup needs a camera on the board
    char host[24];
    hostName(host, sizeof(host), true);
    d["camera_host"] = camConfigured(CAM_BOARD) ? host : "";
  }
  return sendJson(r, d);
}

static esp_err_t hScan(httpd_req_t* r) {
  if (!hasSession(r) && !(wifiSetupActive() && !settingsGet().hasAdmin))
    return fail(r, "401 Unauthorized", "Log in first");
  JsonDocument d;
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_FAILED) WiFi.scanNetworks(true);
  d["scanning"] = n < 0;
  JsonArray a = d["networks"].to<JsonArray>();
  for (int i = 0; i < n && i < 20; i++) {
    JsonObject o = a.add<JsonObject>();
    o["ssid"] = WiFi.SSID(i);
    o["signal"] = WiFi.RSSI(i);
  }
  if (n >= 0) WiFi.scanDelete();
  return sendJson(r, d);
}

static const char* setWifi(JsonVariantConst b, Settings& s) {
  if (!copyField(b["ssid"], s.ssid, sizeof(s.ssid)) || !s.ssid[0]) return "Enter a Wi-Fi name";
  if (!copyField(b["wifi_password"], s.wifiPass, sizeof(s.wifiPass))) return "Wi-Fi password is too long";
  if (s.wifiPass[0] && strlen(s.wifiPass) < 8) return "Wi-Fi password is too short";
  return nullptr;
}

static esp_err_t hSetup(httpd_req_t* r) {
  Settings s = settingsGet();
  if (s.hasAdmin || !wifiSetupActive()) return fail(r, "403 Forbidden", "Already set up");
  NEED_BODY(r, d);
  const char* pw = d["password"] | "";
  if (const char* e = core::weakPassword(pw)) return fail(r, "400 Bad Request", e);
  bool camOnly = !strcmp(d["role"] | "", "camera");
  if (camOnly && !camConfigured(CAM_BOARD)) return fail(r, "400 Bad Request", "No camera found on this board");
  if (const char* e = setWifi(d, s)) return fail(r, "400 Bad Request", e);
  newPassword(pw, s);
  if (!wifiJoinStart(s, camOnly)) return fail(r, "409 Conflict", "Still trying the last details. Wait a moment");
  return ok(r);                                      // saved once the Wi-Fi was joined: GET /api/setup tells
}

// How the try to join the home Wi-Fi went, for the setup page. Only on the setup network, and no secrets.
static esp_err_t hSetupState(httpd_req_t* r) {
  if (!wifiSetupActive()) return fail(r, "403 Forbidden", "Already set up");
  JsonDocument d;
  char ip[16] = "";
  int reason = 0;
  int st = wifiJoinState(ip, sizeof(ip), &reason);
  d["state"] = st == JOIN_TRYING ? "trying" : st == JOIN_DONE ? "joined" : st == JOIN_FAILED ? "failed" : "none";
  if (st == JOIN_DONE) d["ip"] = ip;
  if (st == JOIN_FAILED) { d["why"] = core::wifiWhy(reason); d["reason"] = reason; }
  return sendJson(r, d);
}

// null if it's the hub password. Shared by everything that asks for it, so tries add up.
static bool weakPw = false;                          // the last one that was right wouldn't be accepted as a new one
static const char* wrongPassword(const char* pw, const char*& status) {
  status = "401 Unauthorized";
  if (failures >= 5) {
    if (millis() - lockedAt < 30000) { status = "429 Too Many Requests"; return "Too many tries. Wait 30 seconds"; }
    failures = 4;                                   // one more try, then lock again
  }
  Settings s = settingsGet();
  uint8_t h[32];
  if (!s.hasAdmin || strlen(pw) > 64) return "Wrong password";
  uint32_t rounds = hashRounds(s);
  hashPassword(pw, s.salt, h, rounds);
  if (!same((const char*)h, (const char*)s.hash, 32)) {
    if (++failures >= 5) lockedAt = millis();
    return "Wrong password";
  }
  failures = 0;
  weakPw = core::weakPassword(pw) != nullptr;
  // Hashed by 1.6.5 or older, which can't read the new kind: not while the hub might still go back to it.
  if (rounds <= 4000 && !updateUnproven()) { newPassword(pw, s); settingsSave(s); }
  return nullptr;
}

static esp_err_t hLogin(httpd_req_t* r) {
  NEED_BODY(r, d);
  const char* status;
  if (const char* e = wrongPassword(d["password"] | "", status)) return fail(r, status, e);
  auto& ses = sessions[nextSession];
  nextSession = (nextSession + 1) % 4;
  randomHex(ses.id, 32);
  ses.since = upSeconds();
  char c[110];
  snprintf(c, sizeof(c), "br=%s; Path=/; Max-Age=604800; HttpOnly; SameSite=Strict", ses.id);
  httpd_resp_set_hdr(r, "Set-Cookie", c);
  return ok(r);
}

static esp_err_t hPassword(httpd_req_t* r) {         // {"password":"the old one","new":"..."}. Logs out everywhere
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  const char *status, *pw = d["new"] | "";
  if (const char* e = core::weakPassword(pw)) return fail(r, "400 Bad Request", e);
  if (const char* e = wrongPassword(d["password"] | "", status)) return fail(r, strncmp(status, "401", 3) ? status : "403 Forbidden", e);
  Settings s = settingsGet();
  newPassword(pw, s);
  settingsSave(s);
  weakPw = false;
  for (auto& x : sessions) x.id[0] = 0;
  return ok(r);
}

static esp_err_t hCard(httpd_req_t* r) {             // {"format":true,"password":"..."}: erases the microSD card
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  if (!(d["format"] | false)) return fail(r, "400 Bad Request", "Bad request");
  const char* status;
  if (const char* e = wrongPassword(d["password"] | "", status)) return fail(r, strncmp(status, "401", 3) ? status : "403 Forbidden", e);
  const char* e = historyFormat();
  return e ? fail(r, "409 Conflict", e) : ok(r);
}

static esp_err_t hLogout(httpd_req_t* r) {
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  for (auto& s : sessions) s.id[0] = 0;             // everywhere
  return ok(r);
}

static esp_err_t hState(httpd_req_t* r) {
  if (!hasSession(r) && !hasToken(r)) return fail(r, "401 Unauthorized", "Log in first");
  JsonDocument d(PsramAllocator::get());
  JsonObject h = d["hub"].to<JsonObject>();
  h["version"] = BR_VERSION;
  h["board"] = HUB_BOARD_NAME;
  h["camera"] = camConfigured(CAM_BOARD);
  h["signed"] = signedOnly();
  h["slot"] = (bool)HUB_SD;
  if (const char* s = screenState()) h["screen"] = s;
  h["uptime_s"] = (uint32_t)(esp_timer_get_time() / 1000000);
  h["wifi_dbm"] = WiFi.RSSI();
  h["heap_free"] = ESP.getFreeHeap();
  h["heap_low"] = ESP.getMinFreeHeap();
  h["heap_block"] = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  h["psram_free"] = ESP.getFreePsram();
  Settings s = settingsGet();
  d["name"] = s.name;
  d["name_hidden"] = nameHiddenGet();
  camStatus(d["webcam"].to<JsonObject>());
  streamStatus(d["webcam"]);
  printFileStatus(d["file"].to<JsonObject>());
  printerStatus(d.as<JsonObject>());
  plateCamStatus(d["printer"]);
  if (updateUnproven()) h["update_unproven"] = true;
  return sendJson(r, d);
}

static esp_err_t hRaw(httpd_req_t* r) {
  if (!hasSession(r) && !hasToken(r)) return fail(r, "401 Unauthorized", "Log in first");
  String s;
  printerRaw(s);
  return sendText(r, "200 OK", s);
}

static esp_err_t hDiscovery(httpd_req_t* r) {
  NEED_LOGIN(r);
  JsonDocument d;
  discoveryList(d["printers"].to<JsonArray>());
  return sendJson(r, d);
}

static esp_err_t hConfigGet(httpd_req_t* r) {
  NEED_LOGIN(r);
  Settings s = settingsGet();
  JsonDocument d;                                   // never includes the access code or passwords
  d["ip"] = s.ip;
  d["serial"] = s.serial;
  d["name"] = s.name;
  d["has_code"] = s.code[0] != 0;
  d["has_token"] = s.token[0] != 0;
  d["controls"] = controlsGet();
  d["moves"] = movesGet();
  d["ntp"] = clockGet().ntp;
  d["files"] = filesGet();
  d["plate_camera"] = plateCamGet();
  d["ssid"] = s.ssid;
  if (weakPw) d["weak_password"] = true;
  d["camera_only"] = camOnlyGet();
  d["fitted"] = camConfigured(CAM_BOARD);
  d["address"] = WiFi.localIP().toString();
  char host[24];
  hostName(host, sizeof(host), camOnlyGet());
  d["host"] = host;
  if (s.hasPin) {
    char hex[65];
    for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", s.pin[i]);
    d["certificate"] = hex;
  }
  return sendJson(r, d);
}

static esp_err_t hConfigSet(httpd_req_t* r) {
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  Settings s = settingsGet();
  char serial[21], ip[16];
  if (!copyField(d["ip"], ip, sizeof(ip)) || !core::validIp(ip)) return fail(r, "400 Bad Request", "Printer address is not valid");
  if (!copyField(d["serial"], serial, sizeof(serial)) || !core::validSerial(serial)) return fail(r, "400 Bad Request", "Serial number is not valid");
  if (!copyField(d["name"], s.name, sizeof(s.name))) return fail(r, "400 Bad Request", "Name is too long");
  const char* code = d["code"] | "";
  bool other = strcmp(serial, s.serial) != 0;
  if (*code) {
    if (!core::validCode(code)) return fail(r, "400 Bad Request", "Access code is not valid");
    strlcpy(s.code, code, sizeof(s.code));
  } else if (core::needsCode(serial, ip, s.serial, s.ip, s.code)) {
    return fail(r, "400 Bad Request", "A new printer or address: enter the access code again");
  }
  if (other) s.hasPin = false;
  strlcpy(s.serial, serial, sizeof(s.serial));
  strlcpy(s.ip, ip, sizeof(s.ip));
  settingsSave(s);
  printerReconfigure();
  camReconfigure();
  return ok(r);
}

static esp_err_t hName(httpd_req_t* r) {             // {"hide":true}: only what the page shows. The name itself stays
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  if (!d["hide"].is<bool>()) return fail(r, "400 Bad Request", "Bad request");
  nameHiddenSave(d["hide"].as<bool>());
  return ok(r);
}

static esp_err_t hWifi(httpd_req_t* r) {
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  Settings s = settingsGet();
  if (const char* e = setWifi(d, s)) return fail(r, "400 Bad Request", e);
  settingsSave(s);
  esp_err_t e = ok(r);
  requestRestart();
  return e;
}

// ?cam=N, or the camera in def. -1 = no such camera.
static int camArg(httpd_req_t* r, bool& given, int def) {
  char q[48], v[4] = "";
  given = httpd_req_get_url_query_str(r, q, sizeof(q)) == ESP_OK && httpd_query_key_value(q, "cam", v, sizeof(v)) == ESP_OK;
  int c = given ? atoi(v) : def;
  return c > 0 && c < core::CAM_IDS && camConfigured(c) ? c : -1;
}

static esp_err_t addViewer(httpd_req_t* r, bool live, bool allowed, int def) {
  bool given;
  int cam = camArg(r, given, def);
  if (!allowed && given) return fail(r, "401 Unauthorized", "Log in first");   // without login only the hub's own camera
  if (cam <= 0) return fail(r, "404 Not Found", "No such camera");
  return streamAdd(r, live, cam) ? ESP_OK : fail(r, "503 Service Unavailable", "Too many camera viewers");
}

static esp_err_t hStream(httpd_req_t* r) {
  if (!hasSession(r) && !hasToken(r)) return fail(r, "401 Unauthorized", "Log in first");
  return addViewer(r, true, true, CAM_PRINTER);
}

static esp_err_t hCapture(httpd_req_t* r) {
  bool in = hasSession(r) || hasToken(r);
  if (!in && !camSettingsGet().open) return fail(r, "401 Unauthorized", "Log in first");
  return addViewer(r, false, in, CAM_BOARD);         // small displays read this; the printer's pictures are too large for them
}

// Asking for this keeps the snapshots coming, except with ?idle=1.
static esp_err_t hCams(httpd_req_t* r) {
  if (!hasSession(r) && !hasToken(r)) return fail(r, "401 Unauthorized", "Log in first");
  if (!strstr(r->uri, "idle=1")) snapWatch();
  JsonDocument d;
  camList(d["cams"].to<JsonArray>());
  snapStatus(d);
  if (printerLanOff()) d["lan_off"] = true;
  return sendJson(r, d);
}

static esp_err_t hSnap(httpd_req_t* r) {
  if (!hasSession(r) && !hasToken(r)) return fail(r, "401 Unauthorized", "Log in first");
  bool given;
  int cam = camArg(r, given, CAM_PRINTER);
  static Frame f;                                    // handlers run one at a time
  uint32_t age = 0;
  if (cam <= 0 || !snapCopy(cam, f, &age)) return fail(r, "404 Not Found", "No picture yet");
  char old[12];
  snprintf(old, sizeof(old), "%u", (unsigned)age);
  httpd_resp_set_hdr(r, "X-Age", old);
  httpd_resp_set_type(r, "image/jpeg");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  return httpd_resp_send(r, (const char*)f.buf, f.len);
}

static void applyNetCams(const char name[core::NET_CAMS][20], const char host[core::NET_CAMS][22], const core::CamPasswords& entered) {
  NetCams n, old = netCamsGet();
  memset(&n, 0, sizeof(n));
  for (int i = 0; i < core::NET_CAMS; i++) {
    strlcpy(n.cam[i].name, name[i], sizeof(n.cam[i].name));
    strlcpy(n.cam[i].host, host[i], sizeof(n.cam[i].host));
  }
  char was[core::NET_CAMS][22];
  for (int i = 0; i < core::NET_CAMS; i++) strlcpy(was[i], old.cam[i].host, sizeof(was[i]));
  netCamsSave(n, core::camPasswords(was, camPasswordsGet(), host, entered));
  for (int i = 0; i < core::NET_CAMS; i++)
    if (strcmp(old.cam[i].host, n.cam[i].host)) snapForget(core::netCam(i));
}

static esp_err_t hCamsSet(httpd_req_t* r) {          // {"net":[{"name":"","host":"","pass":""}, ... up to 4]}
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  char name[core::NET_CAMS][20], host[core::NET_CAMS][22];
  if (const char* e = core::parseNetCams(d["net"], name, host, WiFi.localIP().toString().c_str()))
    return fail(r, "400 Bad Request", e);
  core::CamPasswords w;                              // empty: keep the one saved for this address
  memset(&w, 0, sizeof(w));
  int i = 0;
  for (JsonVariantConst c : d["net"].as<JsonArrayConst>())
    if (!core::copyText(c["pass"], w.p[i++], sizeof(w.p[0]))) return fail(r, "400 Bad Request", "Camera passwords can have up to 32 characters");
  applyNetCams(name, host, w);
  camReconfigure();
  return ok(r);
}

static esp_err_t hCameraGet(httpd_req_t* r) {
  NEED_LOGIN(r);
  CamSettings c = camSettingsGet();
  JsonDocument d;
  d["fitted"] = camConfigured(CAM_BOARD);
  JsonArray net = d["net"].to<JsonArray>();
  NetCams n = netCamsGet();
  core::CamPasswords w = camPasswordsGet();
  for (int i = 0; i < core::NET_CAMS; i++) {
    JsonObject o = net.add<JsonObject>();
    o["name"] = String(n.cam[i].name);
    o["host"] = String(n.cam[i].host);
    o["has_pass"] = w.p[i][0] != 0;                  // the password itself never leaves the hub
  }
  d["resolution"] = c.resolution;
  d["quality"] = c.quality;
  d["fps"] = c.maxFps;
  d["hmirror"] = c.hmirror;
  d["vflip"] = c.vflip;
  d["open"] = c.open;
  JsonArray a = d["resolutions"].to<JsonArray>();
  for (int i = 0; i < camResolutionCount(); i++) a.add(camResolutionName(i));
  return sendJson(r, d);
}

static bool inRange(JsonVariantConst v, int lo, int hi, uint8_t& out) {
  if (!v.is<int>() || v.as<int>() < lo || v.as<int>() > hi) return false;
  out = v.as<int>();
  return true;
}

static esp_err_t hCameraSet(httpd_req_t* r) {
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  CamSettings c = camSettingsGet();
  if (!inRange(d["resolution"], 0, camResolutionCount() - 1, c.resolution) ||
      !inRange(d["quality"], 10, 40, c.quality) || !inRange(d["fps"], 1, 15, c.maxFps))
    return fail(r, "400 Bad Request", "A camera setting is out of range");
  c.hmirror = d["hmirror"] | false;
  c.vflip = d["vflip"] | false;
  c.open = d["open"] | false;
  camSettingsSave(c);
  camReconfigure();
  return ok(r);
}

// Login only: the read-only token must never move the printer.
static esp_err_t hControl(httpd_req_t* r) {          // {"action":"pause"} or {"action":"speed","value":2}; "pause_at" with a layer, 0 = cancel. "job": only if this is printing
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  if (const char* e = printerCommand(d["action"] | "", d["value"] | -1, d["job"] | "")) return fail(r, "409 Conflict", e);
  return ok(r);
}

// {"home":true}, or {"from":[90,90,50],"to":[100,90,50]} in mm. from: where the page shows the nozzle.
static esp_err_t hMove(httpd_req_t* r) {
  NEED_LOGIN(r);                                     // a token can't do this
  NEED_BODY(r, d);
  double from[3], to[3];
  const bool home = d["home"] | false;
  for (int i = 0; i < 3 && !home; i++) {
    if (!d["from"][i].is<double>() || !d["to"][i].is<double>()) return fail(r, "400 Bad Request", "Bad request");
    from[i] = d["from"][i].as<double>();
    to[i] = d["to"][i].as<double>();
  }
  const char* e = printerMove(home ? nullptr : from, home ? nullptr : to);
  return e ? fail(r, "409 Conflict", e) : ok(r);
}

// {}: the print has been removed. The camera may check that first; {"force":true} skips it.
// {"look":true}: only look and report in printer.plate_check. {"not_clean":true}: it isn't clean after all.
static esp_err_t hPlate(httpd_req_t* r) {
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  if (d["look"] | false) {
    const char* e = plateCamCheck();
    return e ? fail(r, "409 Conflict", e) : sendText(r, "200 OK", "{\"ok\":true,\"checking\":true}");
  }
  if (d["not_clean"] | false) { printerPlateNotClean(); return ok(r); }
  if (!(d["force"] | false) && plateCamAsk()) return sendText(r, "200 OK", "{\"ok\":true,\"checking\":true}");
  printerPlateClean();
  return ok(r);
}

// Update, step 1: {"password":"...","size":1500000} gives a ticket for one upload within a minute.
static char ticket[33] = "";
static uint32_t ticketAt = 0;
// A print goes on without the hub, and its log row continues after the restart. Only someone who was asked may do it, and not
// while the hub has a pause to send. The first text is also in the page.
static bool ticketPrint = false;
static const char* updateNotNow(bool asked) {
  if (!printerActive()) return nullptr;
  if (printerPauseAt()) return "A pause at a layer is set, and the hub has to send it. Remove it first, or wait until the print has paused";
  return asked ? nullptr : "A print is running";
}

static esp_err_t hUpdateStart(httpd_req_t* r) {
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  const char* status;
  if (const char* e = wrongPassword(d["password"] | "", status)) return fail(r, strncmp(status, "401", 3) ? status : "403 Forbidden", e);
  bool asked = d["during_print"] | false;
  if (const char* e = updateNotNow(asked)) return fail(r, "409 Conflict", e);
  ticketPrint = asked;
  randomHex(ticket, 32);
  ticketAt = millis();
  JsonDocument o;
  o["ticket"] = ticket;
  return sendJson(r, o);
}

// Step 2: the file itself as the body, /api/update?ticket=...
static esp_err_t hUpdate(httpd_req_t* r) {
  NEED_LOGIN(r);
  char q[60] = "", t[34] = "";
  bool good = httpd_req_get_url_query_str(r, q, sizeof(q)) == ESP_OK && httpd_query_key_value(q, "ticket", t, sizeof(t)) == ESP_OK &&
              ticket[0] && strlen(t) == 32 && millis() - ticketAt < 60000 && same(t, ticket, 32);
  ticket[0] = 0;
  if (!good) return fail(r, "403 Forbidden", "Start the update again");
  if (const char* e = updateNotNow(ticketPrint)) return fail(r, "409 Conflict", e);
  uint8_t* buf = (uint8_t*)malloc(4096);
  const char* e = buf ? updateBegin(r->content_len) : "Not enough free memory";
  camHold(true);                                     // more memory if it works, but not needed
  size_t got = 0;
  uint32_t t0 = millis();
  int quiet = 0;
  while (!e && got < r->content_len) {
    int n = httpd_req_recv(r, (char*)buf, r->content_len - got < 4096 ? r->content_len - got : 4096);
    if (n == HTTPD_SOCK_ERR_TIMEOUT && ++quiet < 4) continue;
    if (n <= 0) { e = "The connection broke off"; break; }
    quiet = 0;
    got += n;
    e = updateWrite(buf, n);
    camHold(true);                                   // again, or it runs out after 40 s
  }
  char v[16] = "";
  if (!e) e = updateEnd(v, sizeof(v));
  else updateAbort();
  free(buf);
  if (e) {
    camHold(false);
    Serial.printf("[update] refused after %u bytes: %s\n", (unsigned)got, e);
    esp_err_t x = fail(r, "400 Bad Request", e);
    return got < r->content_len ? ESP_FAIL : x;      // closes the connection with the rest unread
  }
  Serial.printf("[update] %s written in %u ms\n", v, (unsigned)(millis() - t0));
  char note[64];
  snprintf(note, sizeof(note), "Updating from %s to %s", BR_VERSION, v);
  printerNote(note);
  JsonDocument o;
  o["version"] = v;
  esp_err_t x = sendJson(r, o);
  requestRestart();
  return x;
}

static esp_err_t hControls(httpd_req_t* r) {         // {"enable":true,"moves":false}
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  if (!d["enable"].is<bool>() || !(d["moves"].isNull() || d["moves"].is<bool>())) return fail(r, "400 Bad Request", "Bad request");
  controlsSave(d["enable"].as<bool>());
  if (!d["enable"].as<bool>()) movesSave(false);     // turning the controls on again later doesn't bring this back
  else if (d["moves"].is<bool>()) movesSave(d["moves"].as<bool>());
  return ok(r);
}

static esp_err_t hHistory(httpd_req_t* r) {
  if (!hasSession(r) && !hasToken(r)) return fail(r, "401 Unauthorized", "Log in first");
  JsonDocument d;
  historyStatus(d.to<JsonObject>());
  return sendJson(r, d);
}

// {"type":"PLA","color":"9B9EA0"} sets that counter to zero, {"all":true} all of them. With "to_type"
// and "to_color" the log is corrected instead: one print with its "end" and "name", else all that counter covers
// ("whole":true for every print in the log).
static esp_err_t hFilament(httpd_req_t* r) {
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  if (d["remove_reel"].is<uint32_t>()) {
    const char* e = historyReelRemove(d["remove_reel"].as<uint32_t>());
    return e ? fail(r, "409 Conflict", e) : ok(r);
  }
  bool all = d["all"] | false;
  if (!all && !d["type"].is<const char*>()) return fail(r, "400 Bad Request", "Bad request");
  fil::Edit x;
  fil::set(x.from, d["type"] | "", d["color"] | "");
  bool weight = d["start_g"].is<float>();
  float start = d["start_g"] | 0.0f, size = d["size_g"] | 0.0f;
  if (weight && !(start >= 0 && start <= fil::Totals::MAX_START)) return fail(r, "400 Bad Request", "Enter a start weight from 1 to 20000 g, or leave it empty");
  if (!(size >= 0 && size <= fil::Totals::MAX_START)) return fail(r, "400 Bad Request", "Enter a spool size up to 20000 g");
  if (size > 0 && start > size) return fail(r, "400 Bad Request", "That is more than a full spool holds. Choose a larger spool size");
  if (start > 0 && (all || !x.from.type[0])) return fail(r, "400 Bad Request", "A start weight needs a filament type");
  const char* e;
  if (!all && d["pick"].is<uint32_t>()) {            // the spool on the printer, reported as "from", is this known reel
    e = historyReelPick(x.from, d["pick"].as<uint32_t>());
    return e ? fail(r, "409 Conflict", e) : ok(r);
  }
  if (!all && d["to_type"].is<const char*>()) {
    if (!fil::set(x.to, d["to_type"] | "", d["to_color"] | "")) return fail(r, "400 Bad Request", "Enter the type, for example PLA");
    // "load": the spool on the printer, reported as "from", is really this one. "new_reel": and it is a new one.
    if (d["new_reel"] | false) {
      e = historyFilamentNew(x.from, x.to, start, size, d["keep"] | false);
      return e ? fail(r, "409 Conflict", e) : ok(r);
    }
    if (d["load"] | false) {
      e = historyFilamentLoad(x.from, x.to);
      return e ? fail(r, "409 Conflict", e) : ok(r);
    }
    x.link = d["link"] | false;
    if (x.from == x.to) return ok(r);
    x.end = d["end"] | "";
    x.name = d["name"] | "";
    x.whole = d["whole"] | false;
    e = historyFilamentEdit(x);
  } else if (weight && !(d["reset"] | false)) e = historyFilamentStart(x.from, start, size);
  else e = historyFilamentReset(all ? nullptr : &x.from, start, size);
  return e ? fail(r, "409 Conflict", e) : ok(r);
}

static esp_err_t hFile(httpd_req_t* r) {             // /api/file?name=jobs.csv[&tail=20000]
  if (!hasSession(r) && !hasToken(r)) return fail(r, "401 Unauthorized", "Log in first");
  char q[96], name[56] = "", tail[8] = "";
  if (httpd_req_get_url_query_str(r, q, sizeof(q)) != ESP_OK) return fail(r, "400 Bad Request", "Bad request");
  httpd_query_key_value(q, "name", name, sizeof(name));
  httpd_query_key_value(q, "tail", tail, sizeof(tail));
  const char* base = strrchr(name, '/');
  char disp[80];
  snprintf(disp, sizeof(disp), "attachment; filename=\"%s\"", base ? base + 1 : name);
  httpd_resp_set_type(r, "text/csv; charset=utf-8");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  httpd_resp_set_hdr(r, "Content-Disposition", disp);
  // A whole file starts with the UTF-8 mark, or Excel garbles names that aren't plain English.
  struct Out { httpd_req_t* r; bool mark; } o = {r, !tail[0]};
  int s = historySend(name, atoi(tail), [](void* c, const char* b, size_t n) {
    Out* o = (Out*)c;
    if (o->mark && httpd_resp_send_chunk(o->r, "\xEF\xBB\xBF", 3) != ESP_OK) return false;
    o->mark = false;
    return httpd_resp_send_chunk(o->r, b, n) == ESP_OK; }, &o);
  if (s == 200) return httpd_resp_send_chunk(r, nullptr, 0);
  if (s < 0) return ESP_FAIL;
  httpd_resp_set_hdr(r, "Content-Disposition", "inline");
  return s == 503 ? fail(r, "503 Service Unavailable", "No microSD card") :
         s == 404 ? fail(r, "404 Not Found", "Nothing logged yet") : fail(r, "400 Bad Request", "Bad file name");
}

static esp_err_t hPreview(httpd_req_t* r) {
  if (!hasSession(r) && !hasToken(r)) return fail(r, "401 Unauthorized", "Log in first");
  size_t n;
  uint8_t* p = printFilePreview(n, strstr(r->uri, "top=1") != nullptr);
  if (!p) return fail(r, "404 Not Found", "No preview");
  httpd_resp_set_type(r, "image/png");
  httpd_resp_set_hdr(r, "Cache-Control", "private, max-age=3600");   // the page adds a new number per picture
  esp_err_t e = httpd_resp_send(r, (const char*)p, n);
  free(p);
  return e;
}

static void setNtp(bool on) {
  ClockSettings c = clockGet();
  c.ntp = on;
  clockSave(c);
  if (on) clockApply();
#if ESP_IDF_VERSION_MAJOR >= 5
  else esp_sntp_stop();
#else
  else sntp_stop();
#endif
}

static esp_err_t hClock(httpd_req_t* r) {            // any of {"epoch":..,"tz_min":-300}, {"ntp":true}, {"files":true}
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  if (d["files"].is<bool>()) filesSave(d["files"].as<bool>());
  if (d["plate_camera"].is<bool>()) plateCamSave(d["plate_camera"].as<bool>());
  if (d["ntp"].is<bool>()) {
    setNtp(d["ntp"].as<bool>());
  }
  if (d["epoch"].is<uint32_t>() && d["tz_min"].is<int>()) clockFromBrowser(d["epoch"].as<uint32_t>(), d["tz_min"].as<int>());
  return ok(r);
}

// Login only. The file has no Wi-Fi details, passwords, access code, token or certificate.
static esp_err_t hBackupGet(httpd_req_t* r) {
  NEED_LOGIN(r);
  Settings s = settingsGet();
  CamSettings c = camSettingsGet();
  NetCams n = netCamsGet();
  JsonDocument d;
  d["format"] = core::BACKUP_FORMAT;
  d["schema"] = core::BACKUP_SCHEMA;
  d["version"] = BR_VERSION;
  if (s.ip[0] && s.serial[0]) {
    JsonObject p = d["printer"].to<JsonObject>();
    p["name"] = s.name;
    p["ip"] = s.ip;
    p["serial"] = s.serial;
  }
  JsonObject o = d["camera"].to<JsonObject>();
  o["source"] = core::sourceName(c.source);
  o["resolution"] = camResolutionName(c.resolution);
  o["quality"] = c.quality;
  o["fps"] = c.maxFps;
  o["mirror"] = c.hmirror;
  o["flip"] = c.vflip;
  o["pictures_without_login"] = c.open;
  JsonArray a = d["network_cameras"].to<JsonArray>();
  for (auto& x : n.cam) { JsonObject e = a.add<JsonObject>(); e["name"] = String(x.name); e["host"] = String(x.host); }
  d["controls"] = controlsGet();
  d["clock_from_internet"] = clockGet().ntp;
  d["read_print_file"] = filesGet();
  d["plate_camera"] = plateCamGet();
  d["hide_name"] = nameHiddenGet();
  return sendJson(r, d);
}

// {"code":"<access code>","config":{the file}}. The code is always asked for when the file sets the
// printer: the saved one must never go to an address that came from a file.
static esp_err_t hBackupSet(httpd_req_t* r) {
  NEED_LOGIN(r);
  JsonDocument d;
  if (!readBody(r, d, 4096)) return fail(r, "400 Bad Request", "The settings file is damaged");
  core::Backup b;
  if (const char* e = core::parseBackup(d["config"], b, WiFi.localIP().toString().c_str())) return fail(r, "400 Bad Request", e);
  const char* code = d["code"] | "";
  if (b.hasPrinter && !*code) return fail(r, "400 Bad Request", "Enter the printer's access code");
  if (b.hasPrinter && (!core::validCode(code) || strlen(code) >= sizeof(Settings::code))) return fail(r, "400 Bad Request", "Access code is not valid");
  CamSettings c = camSettingsGet();
  if (b.hasCamera) {
    int res = -1;
    for (int i = 0; i < camResolutionCount(); i++) if (!strcmp(camResolutionName(i), b.resolution)) res = i;
    if (res < 0) return fail(r, "400 Bad Request", "The file's picture size is not known");
    c.resolution = res;                              // files from before 0.11.1 can name another dashboard camera: ignored
    c.quality = b.quality; c.maxFps = b.fps;
    c.hmirror = b.hmirror; c.vflip = b.vflip; c.open = b.open;
  }
  // Everything is checked: save it.
  if (b.hasNet) { core::CamPasswords w; memset(&w, 0, sizeof(w)); applyNetCams(b.netName, b.netHost, w); }
  camSettingsSave(c);
  if (b.hasPrinter) {
    Settings s = settingsGet();
    if (strcmp(s.serial, b.serial)) s.hasPin = false;
    strlcpy(s.ip, b.ip, sizeof(s.ip));
    strlcpy(s.serial, b.serial, sizeof(s.serial));
    strlcpy(s.name, b.name, sizeof(s.name));
    strlcpy(s.code, code, sizeof(s.code));
    settingsSave(s);
    printerReconfigure();
  }
  if (b.controls >= 0) controlsSave(b.controls);
  if (!b.controls) movesSave(false);                 // as with the switch: turning the controls on later doesn't bring it back
  if (b.files >= 0) filesSave(b.files);
  if (b.plateCam >= 0) plateCamSave(b.plateCam);
  if (b.hideName >= 0) nameHiddenSave(b.hideName);
  if (b.ntp >= 0) setNtp(b.ntp);
  camReconfigure();
  printerNote("Settings imported from a file");
  return ok(r);
}

static esp_err_t hTrust(httpd_req_t* r) {
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  Settings s = settingsGet();
  s.hasPin = false;
  settingsSave(s);
  printerReconfigure();
  camReconfigure();
  return ok(r);
}

static esp_err_t hToken(httpd_req_t* r) {           // {"enable":true} makes a new one, shown once
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  Settings s = settingsGet();
  JsonDocument o;
  if (d["enable"] | false) { randomHex(s.token, 32); o["token"] = s.token; }
  else s.token[0] = 0;
  settingsSave(s);
  o["ok"] = true;
  return sendJson(r, o);
}

static esp_err_t hRestart(httpd_req_t* r) {
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  esp_err_t e = ok(r);
  requestRestart();
  return e;
}

static esp_err_t hRole(httpd_req_t* r) {             // {"camera_only":true}. Restarts, as the board's name changes
  NEED_LOGIN(r);
  NEED_BODY(r, d);
  if (!d["camera_only"].is<bool>()) return fail(r, "400 Bad Request", "Choose what this board is for");
  bool on = d["camera_only"];
  if (on && !camConfigured(CAM_BOARD)) return fail(r, "400 Bad Request", "No camera found on this board");
  if (on != camOnlyGet()) camOnlySave(on);
  esp_err_t e = ok(r);
  requestRestart();
  return e;
}

static esp_err_t hNotFound(httpd_req_t* r, httpd_err_code_t) {
  if (wifiSetupActive() && strncmp(r->uri, "/api/", 5)) {  // makes phones open the setup page
    httpd_resp_set_status(r, "302 Found");
    httpd_resp_set_hdr(r, "Location", "http://192.168.4.1/");
    return httpd_resp_send(r, nullptr, 0);
  }
  return fail(r, "404 Not Found", "Not found");
}

void webBegin() {
  streamBegin();
  httpd_config_t c = HTTPD_DEFAULT_CONFIG();
  c.stack_size = 12288;
  c.max_uri_handlers = 45;
  c.max_open_sockets = 9;                          // lwIP has 16 for everything
  c.close_fn = streamOnClose;
  c.lru_purge_enable = true;
  if (httpd_start(&server, &c) != ESP_OK) { Serial.println("web server failed to start"); return; }
  auto on = [](const char* uri, httpd_method_t m, esp_err_t (*f)(httpd_req_t*)) {
    httpd_uri_t u = {};
    u.uri = uri; u.method = m; u.handler = f;
    if (httpd_register_uri_handler(server, &u) != ESP_OK) Serial.printf("route failed: %s\n", uri);
  };
  on("/", HTTP_GET, hPage);
  on("/api/session", HTTP_GET, hSession);
  on("/api/state", HTTP_GET, hState);
  on("/api/raw", HTTP_GET, hRaw);
  on("/api/discovery", HTTP_GET, hDiscovery);
  on("/api/scan", HTTP_GET, hScan);
  on("/api/config", HTTP_GET, hConfigGet);
  on("/api/config", HTTP_POST, hConfigSet);
  on("/api/setup", HTTP_POST, hSetup);
  on("/api/setup", HTTP_GET, hSetupState);
  on("/api/login", HTTP_POST, hLogin);
  on("/api/logout", HTTP_POST, hLogout);
  on("/api/wifi", HTTP_POST, hWifi);
  on("/stream", HTTP_GET, hStream);
  on("/capture", HTTP_GET, hCapture);
  on("/snap", HTTP_GET, hSnap);
  on("/api/cams", HTTP_GET, hCams);
  on("/api/cams", HTTP_POST, hCamsSet);
  on("/api/camera", HTTP_GET, hCameraGet);
  on("/api/camera", HTTP_POST, hCameraSet);
  on("/api/control", HTTP_POST, hControl);
  on("/api/controls", HTTP_POST, hControls);
  on("/api/move", HTTP_POST, hMove);
  on("/api/card", HTTP_POST, hCard);
  on("/api/plate", HTTP_POST, hPlate);
  on("/api/update/start", HTTP_POST, hUpdateStart);
  on("/api/update", HTTP_POST, hUpdate);
  on("/api/history", HTTP_GET, hHistory);
  on("/api/filament", HTTP_POST, hFilament);
  on("/api/file", HTTP_GET, hFile);
  on("/api/clock", HTTP_POST, hClock);
  on("/preview.png", HTTP_GET, hPreview);
  on("/api/backup", HTTP_GET, hBackupGet);
  on("/api/backup", HTTP_POST, hBackupSet);
  on("/api/trust", HTTP_POST, hTrust);
  on("/api/token", HTTP_POST, hToken);
  on("/api/restart", HTTP_POST, hRestart);
  on("/api/role", HTTP_POST, hRole);
  on("/api/name", HTTP_POST, hName);
  on("/api/password", HTTP_POST, hPassword);
  httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, hNotFound);
}
