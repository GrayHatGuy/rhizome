#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_ota_ops.h>
#include "app.h"
#include "cam_stream.h"

static DNSServer dns;
static bool apOn = false, mdnsOn = false;
static uint32_t offlineSince = 0, apRetryAt = 0;
static volatile uint32_t restartAt = 0;
uint32_t startWifi = 0, startHeard = 0, startPrinter = 0;
static char host[24];                              // its name on the network, set at the start
static const int BOOT_BTN = 0;
static const uint32_t AP_AFTER_MS = 60000;

bool wifiSetupActive() { return apOn; }

// First setup. The hub joins the home Wi-Fi next to its setup network, tells the page its address, and only then
// restarts. Wrong details are noticed while the person is still there. All Wi-Fi calls happen in loop().
static struct { Settings s; bool camOnly; volatile uint8_t state, reason; volatile bool dropped; bool asked, told; uint8_t tries; uint32_t at, tryAt; char ip[16]; } join;
static const uint32_t JOIN_MS = 24000, JOIN_AGAIN_MS = 2000, JOIN_SHOWN_MS = 20000, JOIN_UNSEEN_MS = 90000;

bool wifiJoinStart(const Settings& s, bool camOnly) {
  if (join.state == JOIN_TRYING || join.state == JOIN_DONE) return false;
  join.s = s;
  join.camOnly = camOnly;
  join.asked = true;
  join.told = false;
  join.reason = 0;
  join.state = JOIN_TRYING;
  return true;
}

int wifiJoinState(char* ip, size_t n, int* reason) {
  int st = join.state;
  if (reason) *reason = join.reason;
  if (st == JOIN_DONE) { strlcpy(ip, join.ip, n); join.told = true; }
  return st;
}
void requestRestart() { restartAt = millis() + 1500; if (!restartAt) restartAt = 1; }

static void startAp() {
  Settings s = settingsGet();
  char ssid[24];
  snprintf(ssid, sizeof(ssid), "Rhizome-%04X", (unsigned)(ESP.getEfuseMac() >> 32) & 0xFFFF);
  WiFi.mode(WIFI_AP_STA);                          // STA too, so scanning and retries work
  if (!WiFi.softAP(ssid, s.apPass)) {
    Serial.println("ERROR: the setup network did not start, trying again in 5 seconds");
    apRetryAt = millis() + 5000;
    return;
  }
  delay(100);
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", WiFi.softAPIP());
  apOn = true;                                     // the setup page starts the Wi-Fi scan itself
}

static volatile uint8_t wifiLast = 0;                // why the home Wi-Fi was lost or not joined, Espressif's number
static core::Rejoin rejoin;

static void say(const char* text);

static void joinTick(uint32_t now) {
  if (join.state == JOIN_TRYING && join.asked) {
    static bool listening = false;
    if (!listening) {                                // why a try failed: the page can then say what to check
      listening = true;
      WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t i) {
        if (join.state != JOIN_TRYING) return;
        join.reason = i.wifi_sta_disconnected.reason;
        join.dropped = true;
      }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    }
    join.asked = false;
    join.at = join.tryAt = now;
    join.tries = 1;
    join.dropped = false;
    WiFi.setAutoReconnect(false);                    // searching on and on disturbs the setup network
    WiFi.begin(join.s.ssid, join.s.wifiPass);
  } else if (join.state == JOIN_TRYING && join.dropped && join.tries < 3 && now - join.tryAt > JOIN_AGAIN_MS && now - join.at < JOIN_MS - 8000) {
    join.dropped = false;                            // a first try often fails for no reason of the person's
    join.tryAt = now;
    join.tries++;
    WiFi.disconnect();
    WiFi.begin(join.s.ssid, join.s.wifiPass);
  } else if (join.state == JOIN_TRYING) {
    if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
      strlcpy(join.ip, WiFi.localIP().toString().c_str(), sizeof(join.ip));
      if (join.camOnly != camOnlyGet()) camOnlySave(join.camOnly);
      settingsSave(join.s);
      memset(&join.s, 0, sizeof(join.s));
      join.at = now;
      join.state = JOIN_DONE;
    } else if (now - join.at > JOIN_MS) {
      WiFi.disconnect();
      memset(&join.s, 0, sizeof(join.s));
      join.state = JOIN_FAILED;
      char t[96];
      snprintf(t, sizeof(t), "Setup: could not join that Wi-Fi after %d tries, reason %d. Check its name and password", join.tries, join.reason);
      say(t);
    }
  } else if (join.state == JOIN_DONE && now - join.at > (join.told ? JOIN_SHOWN_MS : JOIN_UNSEEN_MS)) {
    join.at = now;                                   // the page had its time to show the address
    requestRestart();
  }
}

static const char* resetName() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "software restart";
    case ESP_RST_PANIC: return "CRASH";
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "WATCHDOG";
    case ESP_RST_BROWNOUT: return "BROWNOUT (weak USB power)";
    default: return "other";
  }
}

// The setup password must be readable on any board. The XIAO's one USB port is Serial. Others may
// have a second one, with a USB chip on the UART pins: those get the text too.
static void say(const char* text) {
  Serial.println(text);
#if !HUB_XIAO && ARDUINO_USB_CDC_ON_BOOT
  Serial0.println(text);
#endif
}

static void printHelp() {
  if (!apOn) return;
  Settings s = settingsGet();
  char t[240];
  if (join.state == JOIN_DONE) {                     // the setup network stays a little longer, for the page to show the address
    snprintf(t, sizeof(t), "\nJoined your Wi-Fi. The hub restarts by itself within 90 seconds. Then open http://%s", join.ip);
    say(t);
    return;
  }
  if (s.hasAdmin) {                                  // not a new hub: say so, or it looks as if the settings were lost
    snprintf(t, sizeof(t), "\nNot on your Wi-Fi: %s (reason %d, %d tries). The settings are still here, and it goes on trying.", core::wifiReason(wifiLast), (int)wifiLast, rejoin.tries);
    say(t);
    snprintf(t, sizeof(t), "To log in here: join Wi-Fi \"%s\", password \"%s\", then open http://192.168.4.1", WiFi.softAPSSID().c_str(), s.apPass);
    say(t);
    return;
  }
  snprintf(t, sizeof(t), "\nSetup: join Wi-Fi \"%s\", password \"%s\", then open http://192.168.4.1",
           WiFi.softAPSSID().c_str(), s.apPass);
  say(t);
}

// Hangs up first. A restart in the middle of a line leaves the printer holding it, and an unread camera line can jam its camera.
static void leave() {
  camHold(true);
  printerLeave();
  delay(200);
  ESP.restart();
}

void setup() {
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(20);                       // don't stall when no monitor is attached
#endif
  Serial.begin(115200);
#if !HUB_XIAO && ARDUINO_USB_CDC_ON_BOOT
  Serial0.begin(115200);
#endif
  pinMode(BOOT_BTN, INPUT_PULLUP);
  delay(1500);                                     // lets the USB monitor reattach
  char t[96];
  snprintf(t, sizeof(t), "\nRhizome %s for %s, PSRAM %u KB", BR_VERSION, HUB_BOARD_NAME, (unsigned)(ESP.getPsramSize() / 1024));
  say(t);
  Serial.printf("Last reset: %s\n", resetName());
  if (!psramFound()) {
    esp_ota_mark_app_invalid_rollback_and_reboot();  // after an update: back to the build that worked. Otherwise this returns
    for (;;) { say("ERROR: no PSRAM found, so the hub can't run. The board has none, or this is the build for another board (see platformio.ini)."); delay(5000); }
  }

  tlsMemoryBegin();
  settingsBegin();
  camBegin();                                        // before the Wi-Fi, while memory is still in one piece
  Settings s = settingsGet();
  WiFi.persistent(false);
  hostName(host, sizeof(host), camOnlyGet());
  WiFi.setHostname(host);
  WiFi.mode(WIFI_STA);
  WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t i) {
    if (i.wifi_sta_disconnected.reason != WIFI_REASON_ASSOC_LEAVE) wifiLast = i.wifi_sta_disconnected.reason;   // that one is the hub's own
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  if (s.ssid[0]) {
    WiFi.setSleep(false);                            // keeps broadcasts and pages responsive
    WiFi.setAutoReconnect(true);
    WiFi.begin(s.ssid, s.wifiPass);
    offlineSince = millis();
  } else {
    startAp();
  }
  webBegin();
  char started[64];
  snprintf(started, sizeof(started), "Hub %s started, last reset: %s", BR_VERSION, resetName());
  historyEvent(started);
  historyBegin();
  printerBegin();
  screenBegin();
  updateBoot();                                      // after printerBegin, so Recent events can show its message
}

void loop() {
  uint32_t now = millis();
  static uint32_t lastHelp = 0;
  if (apOn) dns.processNextRequest();
  if (apOn && now - lastHelp > 10000) { lastHelp = now; printHelp(); }

  static bool wasUp = false, everOn = false;
  bool up = WiFi.status() == WL_CONNECTED;
  if (up != wasUp) {
    wasUp = up;
    offlineSince = now;
    if (up) {
      if (!startWifi) startWifi = now;
      if (wifiLast && !everOn) { char w[120]; snprintf(w, sizeof(w), "Wi-Fi connected after %u s, reason of the last failure %d", (unsigned)(now / 1000), (int)wifiLast); historyEvent(w); }
      else historyEvent("Wi-Fi connected");
      everOn = true;
      clockApply();
      char t[96];
      snprintf(t, sizeof(t), "Wi-Fi connected. Open http://%s.local or http://%s", host, WiFi.localIP().toString().c_str());
      say(t);
      if (!mdnsOn && MDNS.begin(host)) { MDNS.addService("http", "tcp", 80); mdnsOn = true; }
      if (apOn && !join.state) { dns.stop(); WiFi.softAPdisconnect(true); WiFi.mode(WIFI_STA); apOn = false; }
    } else {
      Serial.println("Wi-Fi lost");
      historyEvent("Wi-Fi lost");
    }
  }
  const bool settingUp = join.state == JOIN_TRYING || join.state == JOIN_DONE;
  if (rejoin.due(up, apOn && WiFi.softAPgetStationNum() > 0, settingUp, now)) {
    Settings s = settingsGet();
    if (s.ssid[0]) { WiFi.disconnect(); WiFi.begin(s.ssid, s.wifiPass); }
  }
  // Home Wi-Fi not found (moved, new password): offer the setup network again.
  static bool everUp = false;
  everUp |= up;
  if (!up && !apOn && !everUp && now - offlineSince > AP_AFTER_MS) startAp();
  if (!up && !apOn && everUp && now - offlineSince > 10 * AP_AFTER_MS) startAp();

  if (!apOn && !up && apRetryAt && (int32_t)(now - apRetryAt) > 0) { apRetryAt = 0; startAp(); }

  joinTick(now);
  if (!camOnlyGet()) discoveryLoop();
  camIdleCheck();
  plateCamTick();
  updateLoop(up);

  // BOOT held for 8 seconds: erase all settings.
  static core::LongPress boot;
  if (boot.update(digitalRead(BOOT_BTN) == LOW, now, 8000)) {
    Serial.println("BOOT held: erasing settings");
    settingsErase();
    leave();
  }

  if (restartAt && (int32_t)(now - restartAt) > 0) leave();
  delay(5);
}
