#include <Preferences.h>
#include <mbedtls/md.h>
#include <mbedtls/pkcs5.h>
#include <esp_idf_version.h>
#include "app.h"

static Settings cur;
static CamSettings cam;
static NetCams nets;
static core::CamPasswords netPass;
static bool controls = false, files = true, plateCam = false, camOnly = false, nameHidden = false, moves = false;
static ClockSettings clk = {true, 0};
static SemaphoreHandle_t mtx;
static const char* NS = "rhizome";

void randomHex(char* out, size_t chars) {
  static const char H[] = "0123456789abcdef";
  for (size_t i = 0; i < chars; i++) out[i] = H[esp_random() & 15];
  out[chars] = 0;
}

// The setup network's password: 59 bits, without letters that look alike. Up to 1.6.5 it had 40.
static void readablePassword(char* out, size_t chars) {
  static const char A[] = "abcdefghjkmnpqrstuvwxyz23456789";
  for (size_t i = 0; i < chars; i++) out[i] = A[esp_random() % 31];
  out[chars] = 0;
}

void hashPassword(const char* pw, const uint8_t salt[16], uint8_t out[32], uint32_t rounds) {
#if ESP_IDF_VERSION_MAJOR >= 5
  mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256, (const uint8_t*)pw, strlen(pw), salt, 16, rounds, 32, out);
#else
  mbedtls_md_context_t c;
  mbedtls_md_init(&c);
  mbedtls_md_setup(&c, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1);
  mbedtls_pkcs5_pbkdf2_hmac(&c, (const uint8_t*)pw, strlen(pw), salt, 16, rounds, 32, out);
  mbedtls_md_free(&c);
#endif
}

// The rounds of a password's hash, kept apart from Settings so that older saved ones still load. Two of them: if the power
// goes between saving this and the new hash, the old one is still known.
static struct Kdf { uint32_t rounds; uint8_t hash[32]; } kdf[2];

uint32_t hashRounds(const Settings& s) {
  Lock l(mtx);
  for (const Kdf& k : kdf) if (k.rounds >= 4000 && !memcmp(k.hash, s.hash, 32)) return k.rounds;
  return 4000;
}

void newPassword(const char* pw, Settings& s) {
  uint8_t t[32];
  esp_fill_random(s.salt, sizeof(s.salt));
  uint32_t t0 = micros();
  hashPassword(pw, s.salt, t, 1000);
  uint32_t us = micros() - t0, rounds = us ? 700000 / (us / 1000.0f + 1) : 4000;
  rounds = constrain(rounds / 1000 * 1000, 4000u, 200000u);
  hashPassword(pw, s.salt, s.hash, rounds);
  s.hasAdmin = true;
  Lock l(mtx);
  if (kdf[0].rounds && !memcmp(kdf[0].hash, cur.hash, 32)) kdf[1] = kdf[0];   // the one in use
  kdf[0].rounds = rounds;
  memcpy(kdf[0].hash, s.hash, 32);
  Preferences p;
  p.begin(NS, false);
  p.putBytes("kdf", kdf, sizeof(kdf));
  p.end();
}

static void store() {
  Preferences p;
  p.begin(NS, false);
  p.putBytes("cfg", &cur, sizeof(cur));
  p.end();
}

void settingsBegin() {
  mtx = xSemaphoreCreateMutex();
  Preferences p;
  p.begin(NS, false);
  bool ok = p.getBytesLength("cfg") == sizeof(cur) && p.getBytes("cfg", &cur, sizeof(cur)) == sizeof(cur);
  if (p.getBytesLength("kdf") != sizeof(kdf) || p.getBytes("kdf", kdf, sizeof(kdf)) != sizeof(kdf)) memset(kdf, 0, sizeof(kdf));
  controls = p.getBool("ctl", false);
  moves = p.isKey("moves") && p.getBool("moves", false);
  files = p.getBool("pf", true);
  plateCam = p.isKey("cpc") && p.getBool("cpc", false);
  camOnly = p.isKey("camonly") && p.getBool("camonly", false);
  // A default name holds part of the serial number. Hidden on a new hub, unchanged on one that was set up before 1.7.
  if (!ok) p.putBool("hidename", true);
  nameHidden = p.isKey("hidename") && p.getBool("hidename", false);
  clk.ntp = p.getBool("ntp", true);
  clk.tzMin = p.getShort("tz", 0);
  bool camOk = p.getBytesLength("cam") == sizeof(cam) && p.getBytes("cam", &cam, sizeof(cam)) == sizeof(cam);
  if (p.getBytesLength("campw") != sizeof(netPass) || p.getBytes("campw", &netPass, sizeof(netPass)) != sizeof(netPass)) memset(&netPass, 0, sizeof(netPass));
  if (p.getBytesLength("cams") != sizeof(nets) || p.getBytes("cams", &nets, sizeof(nets)) != sizeof(nets)) {
    memset(&nets, 0, sizeof(nets));
    if (camOk && cam.host[0]) {                      // the single network camera of 0.2 to 0.5
      strlcpy(nets.cam[0].name, "Network camera", sizeof(nets.cam[0].name));
      strlcpy(nets.cam[0].host, cam.host, sizeof(nets.cam[0].host));
    }
  }
  p.end();
  if (!camOk || cam.resolution >= camResolutionCount()) {
    memset(&cam, 0, sizeof(cam));
    cam.resolution = 1;              // 640x480
    cam.quality = 12;
    cam.maxFps = 10;
  }
  cam.source = CAM_PRINTER;            // the dashboard always shows the printer's camera; up to 0.11.0 it could be chosen
  if (!ok) {
    memset(&cur, 0, sizeof(cur));
  }
  if (strlen(cur.apPass) < 12) {
    readablePassword(cur.apPass, 12);
    store();
  }
}

Settings settingsGet() { Lock l(mtx); return cur; }

void settingsSave(const Settings& s) { Lock l(mtx); cur = s; store(); }

NetCams netCamsGet() { Lock l(mtx); return nets; }

core::CamPasswords camPasswordsGet() { Lock l(mtx); return netPass; }

void netCamsSave(const NetCams& n, const core::CamPasswords& w) {
  Lock l(mtx);
  nets = n;
  netPass = w;
  Preferences p;
  p.begin(NS, false);
  p.putBytes("cams", &nets, sizeof(nets));
  p.putBytes("campw", &netPass, sizeof(netPass));
  p.end();
}

CamSettings camSettingsGet() { Lock l(mtx); return cam; }

void camSettingsSave(const CamSettings& c) {
  Lock l(mtx);
  cam = c;
  Preferences p;
  p.begin(NS, false);
  p.putBytes("cam", &cam, sizeof(cam));
  p.end();
}

ClockSettings clockGet() { Lock l(mtx); return clk; }

void clockSave(const ClockSettings& c) {
  Lock l(mtx);
  clk = c;
  Preferences p;
  p.begin(NS, false);
  p.putBool("ntp", c.ntp);
  p.putShort("tz", c.tzMin);
  p.end();
}

bool plateCamGet() { Lock l(mtx); return plateCam; }

void plateCamSave(bool on) {
  Lock l(mtx);
  plateCam = on;
  Preferences p;
  p.begin(NS, false);
  p.putBool("cpc", on);
  p.end();
}

bool filesGet() { Lock l(mtx); return files; }

void filesSave(bool on) {
  Lock l(mtx);
  files = on;
  Preferences p;
  p.begin(NS, false);
  p.putBool("pf", on);
  p.end();
}

bool plateGet() {
  Preferences p;
  p.begin(NS, false);
  bool d = p.getBool("plate", false);
  p.end();
  return d;
}

int pauseAtGet(char* job, size_t n, int& low) {
  Preferences p;
  p.begin(NS, false);
  int l = p.getInt("palayer", 0);
  low = p.getInt("palow", 0);
  if (!l || !p.isKey("pajob") || !p.getString("pajob", job, n)) job[0] = 0;
  p.end();
  return l;
}

void pauseAtSave(int layer, const char* job, int low) {
  Lock l(mtx);
  Preferences p;
  p.begin(NS, false);
  p.putInt("palayer", layer);
  p.putInt("palow", low);
  p.putString("pajob", job);
  p.end();
}

void plateSave(bool dirty) {
  Lock l(mtx);
  Preferences p;
  p.begin(NS, false);
  p.putBool("plate", dirty);
  p.end();
}

bool nameHiddenGet() { Lock l(mtx); return nameHidden; }

void nameHiddenSave(bool on) {
  Lock l(mtx);
  nameHidden = on;
  Preferences p;
  p.begin(NS, false);
  p.putBool("hidename", on);
  p.end();
}

bool camOnlyGet() { Lock l(mtx); return camOnly; }

void camOnlySave(bool on) {
  Lock l(mtx);
  camOnly = on;
  Preferences p;
  p.begin(NS, false);
  p.putBool("camonly", on);
  p.end();
}

void hostName(char* out, size_t n, bool cam) {
  if (cam) snprintf(out, n, "rhizome-cam-%04X", (unsigned)(ESP.getEfuseMac() >> 32) & 0xFFFF);
  else strlcpy(out, "rhizome", n);
}

bool controlsGet() { Lock l(mtx); return controls; }

void controlsSave(bool on) {
  Lock l(mtx);
  controls = on;
  Preferences p;
  p.begin(NS, false);
  p.putBool("ctl", on);
  p.end();
}

bool movesGet() { Lock l(mtx); return controls && moves; }

void movesSave(bool on) {
  Lock l(mtx);
  moves = on;
  Preferences p;
  p.begin(NS, false);
  p.putBool("moves", on);
  p.end();
}

void settingsErase() {
  Lock l(mtx);
  Preferences p;
  p.begin(NS, false);
  p.clear();
  p.end();
}
