// Listens for the status broadcast that printers send to UDP 2021. Sends nothing.
#include <WiFi.h>
#include <WiFiUdp.h>
#include "app.h"

static const int MAX_FOUND = 6;
static struct { core::Announcement a; uint32_t seen; bool used; } found[MAX_FOUND];
static SemaphoreHandle_t mtx = xSemaphoreCreateMutex();
static WiFiUDP udp;
static bool listening = false;

void discoveryLoop() {
  bool up = WiFi.status() == WL_CONNECTED;
  if (up && !listening) listening = udp.begin(2021);
  if (!up && listening) { udp.stop(); listening = false; }
  if (!listening) return;
  int n = udp.parsePacket();
  if (n <= 0) return;
  char buf[1024];
  int len = udp.read(buf, sizeof(buf));
#if ESP_IDF_VERSION_MAJOR >= 5
  udp.clear();
#else
  udp.flush();                                       // the rest of a longer one, or nothing arrives any more
#endif
  core::Announcement a;
  if (len <= 0 || !core::parseAnnouncement(buf, len, a)) return;
  // The packet's own sender is more trustworthy than the text inside it.
  if (udp.remoteIP().toString() != a.ip) return;

  {
    Lock l(mtx);
    int slot = -1, oldest = 0;
    for (int i = 0; i < MAX_FOUND; i++) {
      if (found[i].used && !strcmp(found[i].a.serial, a.serial)) { slot = i; break; }
      if (!found[i].used && slot < 0) slot = i;
      if (found[i].seen < found[oldest].seen) oldest = i;
    }
    if (slot < 0) slot = oldest;
    found[slot].a = a;
    found[slot].seen = millis();
    found[slot].used = true;
  }

  // The router gave the known printer a new address: follow it. Only once its
  // certificate is pinned, so an impostor cannot collect the access code.
  // At most once a minute: every change is written to flash, and anyone on the network can send these.
  static uint32_t movedAt = 0;
  static bool moved = false;
  if (moved && millis() - movedAt < 60000) return;
  Settings s = settingsGet();
  if (s.hasPin && !printerOnline() && !strcmp(s.serial, a.serial) && strcmp(s.ip, a.ip)) {
    strlcpy(s.ip, a.ip, sizeof(s.ip));
    settingsSave(s);
    moved = true;
    movedAt = millis();
    printerReconfigure();
    camReconfigure();
  }
}

core::Mode discoveryLanOnly(const char* serial, const char* ip) {
  Lock l(mtx);
  for (auto& f : found)
    if (f.used && millis() - f.seen < 60000 && !strcmp(f.a.serial, serial) && !strcmp(f.a.ip, ip))
      return core::lanOnlyMode(f.a.connect);
  return core::MODE_UNKNOWN;
}

void discoveryList(JsonArray out) {
  Lock l(mtx);
  for (auto& f : found) {
    if (!f.used) continue;
    JsonObject o = out.add<JsonObject>();
    o["ip"] = f.a.ip;
    o["serial"] = f.a.serial;
    o["model"] = f.a.model;
    o["name"] = f.a.name;
    o["version"] = f.a.version;
    o["connect"] = f.a.connect;
    if (core::lanOnlyMode(f.a.connect) == core::MODE_OFF) o["lan_only"] = false;
    o["bind"] = f.a.bind;
    o["signal"] = f.a.signal;
    o["age_s"] = (millis() - f.seen) / 1000;
  }
}
