#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include "board.h"
#include "core.h"
#include "version.h"

// ---------- JSON kept in PSRAM ----------
struct PsramAllocator : ArduinoJson::Allocator {
  void* allocate(size_t n) override {
    void* p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
    return p ? p : malloc(n);
  }
  void deallocate(void* p) override { free(p); }
  void* reallocate(void* p, size_t n) override {
    void* q = heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM);
    return q ? q : realloc(p, n);
  }
  static PsramAllocator* get() { static PsramAllocator a; return &a; }
};

struct Lock {
  explicit Lock(SemaphoreHandle_t m) : m_(m) { xSemaphoreTake(m_, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(m_); }
  SemaphoreHandle_t m_;
};

// ---------- Settings (NVS) ----------
struct Settings {
  char ssid[33], wifiPass[65];
  char ip[16], serial[21], code[32], name[40];
  char apPass[13];                 // setup network password, made on first boot
  char token[33];                  // read-only API token, empty = off
  uint8_t salt[16], hash[32];      // admin password (PBKDF2)
  bool hasAdmin;
  uint8_t pin[32];                 // printer certificate fingerprint
  bool hasPin;
  bool printerReady() const { return ip[0] && serial[0] && code[0]; }
};

void settingsBegin();
Settings settingsGet();            // copy
void settingsSave(const Settings& s);
void settingsErase();

// Kept apart from Settings so that adding the camera did not reset 0.1.0 hubs.
enum CamSource : uint8_t { CAM_OFF, CAM_BOARD, CAM_NETWORK, CAM_PRINTER };
struct CamSettings {
  uint8_t source, resolution, quality, maxFps;
  bool hmirror, vflip;
  bool open;                       // GET /capture without login, for devices that can't log in
  char host[22];                   // no longer used, kept so that saved settings still load
};
struct NetCam { char name[20], host[22]; };
struct NetCams { NetCam cam[core::NET_CAMS]; };      // empty host = not used
NetCams netCamsGet();
void netCamsSave(const NetCams& n, const core::CamPasswords& w);
core::CamPasswords camPasswordsGet();                 // kept apart, so that older saved lists still load
CamSettings camSettingsGet();
void camSettingsSave(const CamSettings& c);
void randomHex(char* out, size_t chars);
void hashPassword(const char* pw, const uint8_t salt[16], uint8_t out[32], uint32_t rounds);
uint32_t hashRounds(const Settings& s);                 // how its password was hashed; 4000 before 1.6.6
void newPassword(const char* pw, Settings& s);         // as many rounds as take this board about 0.7 s. Not saved yet

bool plateGet();                   // a print may still be on the plate; survives a restart
void plateSave(bool dirty);
int pauseAtGet(char* job, size_t n, int& low);   // the layer to pause at, 0 = none; survives a restart
void pauseAtSave(int layer, const char* job, int low);   // low: the layer it was at when this was set

bool nameHiddenGet();              // the page shows "printer" instead of the printer's name
void nameHiddenSave(bool on);

bool camOnlyGet();                 // this board is only a camera for another hub: no printer, and a name of its own
void camOnlySave(bool on);         // the name changes at the next start
void hostName(char* out, size_t n, bool camOnly);     // "rhizome", or "rhizome-cam-A1B2" with the setup network's four characters

void tlsMemoryBegin();             // before anything is encrypted: the large buffers go to PSRAM

bool controlsGet();                // printer controls allowed; off until enabled in Settings
bool movesGet();                   // moving the axes too: a switch of its own, and only together with the controls. Not in the backup file
void movesSave(bool on);
void controlsSave(bool on);

struct ClockSettings { bool ntp; int16_t tzMin; };     // minutes east of UTC, learned from the browser
ClockSettings clockGet();
void clockSave(const ClockSettings& c);

// ---------- Print log (microSD) ----------
void historyBegin();
void historyEvent(const char* text);       // adds to events.csv; safe from any task
void historyStatus(JsonObject out);
const char* historyFormat();       // erases the microSD card and formats it; null or the problem
bool cardMakeFat(uint8_t drive, uint32_t sectors);   // card_format.cpp: only for historyFormat()
namespace fil { struct Spool; struct Edit; }
const char* historyFilamentReset(const fil::Spool* which, float startGrams = 0, float size = 0);   // null = all; these return null or the problem
const char* historyFilamentStart(const fil::Spool& which, float grams, float size);   // on the spool when its counter started, and on a full one; 0 = not known
const char* historyFilamentLoad(const fil::Spool& reported, const fil::Spool& real);  // what the spool on the printer really is
const char* historyFilamentNew(const fil::Spool& reported, const fil::Spool& real, float grams, float size, bool keep = false);   // and it is a new reel; keep: the one before goes on the shelf
const char* historyReelPick(const fil::Spool& reported, uint32_t id);    // this reel is on the printer now
const char* historyReelRemove(uint32_t id);                              // from the shelf: it is empty
const char* historyFilamentEdit(const fil::Edit& e);         // corrects the log
int historySend(const char* name, size_t tail, bool (*out)(void*, const char*, size_t), void* ctx);   // HTTP status
void clockApply();
void clockFromBrowser(uint32_t epoch, int tzMin);

// ---------- Print file (preview, filament weight, estimate) ----------
bool filesGet();                           // allowed to read it; on by default
void filesSave(bool on);
namespace hist { struct Metrics; }
void printFileTick(const hist::Metrics& m, bool active, bool started);   // every second, history task
bool printFileInfo(const char* job, uint32_t& estimateS, float& grams, float& metres);
void printFileStatus(JsonObject out);
uint8_t* printFilePreview(size_t& n, bool top);   // a PNG copy to free(), or null; top: seen from above

// ---------- Printer connection ----------
enum LinkState : uint8_t {
  LINK_UNCONFIGURED, LINK_NO_WIFI, LINK_CONNECTING, LINK_ONLINE,
  LINK_UNREACHABLE, LINK_BAD_CODE, LINK_CERT_CHANGED, LINK_MQTT_FAILED,
  LINK_LAN_OFF                     // not in LAN Only mode: the hub stays away from it
};
void printerBegin();
void printerLeave();                       // before a restart: ends the connection, waits up to 3 s for that
void printerReconfigure();         // settings changed: reconnect
void printerStatus(JsonObject out);       // link, summary, events
void printerNote(const char* text);       // adds to Recent events and the log; safe from any task
void printerRaw(String& out);             // complete state as JSON
namespace hist { struct Metrics; }
void printerMetrics(hist::Metrics& m);
bool printerOnline();
bool printerLanOff();                      // no connections of any kind to the printer
void printerPlateClean();                  // someone says that the print has been removed
void printerPlateSeenEmpty();              // the camera thinks so: ends the reminder, but never says "clean"
void printerPlateNotClean();                // someone, or a look they asked for, says so
struct PlateInfo { bool online, dirty, finished, lightOn, a1mini, active; };
void printerPlateInfo(PlateInfo& i);
int printerPauseAt();                      // the layer it will pause at, sent by the hub; 0 = none
bool printerActive();                      // printing, paused or preparing
const char* printerMove(const double* from, const double* to);    // X, Y, Z in mm; both null: home. Queues it; null or the problem
const char* printerCommand(const char* action, int value, const char* job = "");   // queues it; null or the problem. job: only for this print

// ---------- Discovery ----------
void discoveryLoop();
void discoveryList(JsonArray out);
core::Mode discoveryLanOnly(const char* serial, const char* ip);   // unknown until the printer has announced itself

// ---------- Camera ----------
void camBegin();
void camIdleCheck();                       // turns the board camera off when unused
void camReconfigure();
bool camConfigured(int cam);
void camStatus(JsonObject out);            // the dashboard's camera
void camList(JsonArray out);               // all cameras, for the camera page
uint8_t camResolutionCount();
const char* camResolutionName(uint8_t i);

// ---------- Clean Plate Club (plate_cam.cpp) ----------
bool plateCamGet();                        // off by default
void plateCamSave(bool on);
void plateCamTick();                       // from loop()
bool plateCamAsk();
const char* plateCamCheck();               // look now, only to report; null or the problem
void plateCamStatus(JsonObject printer);

// ---------- Updates (update.cpp) ----------
const char* updateBegin(size_t size);      // null or the problem, like the next two
const char* updateWrite(const uint8_t* p, size_t n);
const char* updateEnd(char* version, size_t cap);
void updateAbort();
void updateBoot();
void updateLoop(bool wifiUp);
bool updateUnproven();                     // just updated, and not yet up long enough to keep it

// ---------- Status screen (screen.cpp), only with HUB_LCD ----------
void screenBegin();
const char* screenState();                 // null: built without a screen

// ---------- Web ----------
void webBegin();
bool wifiSetupActive();            // the setup network is on
// First setup: tries these Wi-Fi details while the setup network stays on, so the page can show the hub's new
// address. They are only saved if it works. false: a try is running.
bool wifiJoinStart(const Settings& s, bool camOnly);
enum { JOIN_NONE, JOIN_TRYING, JOIN_DONE, JOIN_FAILED };
int wifiJoinState(char* ip, size_t n, int* reason = nullptr);   // ip: its address on the home Wi-Fi, once JOIN_DONE
                                   // reason: the Wi-Fi driver's last reason for not connecting, 0 = none
void requestRestart();
extern uint32_t startWifi, startHeard, startPrinter;   // when these were ready after a start, in ms. 0 = not yet
