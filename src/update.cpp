// Firmware updates over Wi-Fi: a file from the browser goes into the chip's second app slot. The
// bootloader starts it once; if it doesn't get as far as the Wi-Fi and stay up for a minute, the next
// start goes back to the old one. The hub never looks for updates itself.
#include <Preferences.h>
#include <esp_ota_ops.h>
#include <mbedtls/md.h>
#include "app.h"
#include "update_core.h"
#include "signature.h"

extern const char FW_MARK[];
const char FW_MARK[] = "RHIZOME-FW:" BR_VERSION ";BOARD:" HUB_BOARD_NAME ";";
static const char* NS_UPD = "rhizome-upd";
static const uint32_t PROVEN_MS = 60000;

static const esp_partition_t* slot = nullptr;
static esp_ota_handle_t handle = 0;
static upd::Check* check = nullptr;
static upd::Tail* tail = nullptr;
static mbedtls_md_context_t sum;                     // of the part that is signed
static size_t expect = 0;
static bool unproven = false;

extern "C" bool verifyRollbackLater() { return true; }   // Arduino would call every start a success

static void forget() {
  delete check;
  delete tail;
  check = nullptr;
  tail = nullptr;
  mbedtls_md_free(&sum);
}

const char* updateBegin(size_t size) {
  if (check) return "An update is already running";
  slot = esp_ota_get_next_update_partition(nullptr);
  if (!slot) return "This board has no room for updates";
  if (size < 100000 || size > slot->size) return "That isn't firmware for this board";
  if (unproven) return "The last update isn't confirmed yet. Try again in a minute";
  if (esp_ota_begin(slot, OTA_WITH_SEQUENTIAL_WRITES, &handle) != ESP_OK) return "Could not start writing";
  check = new upd::Check(FW_MARK, HUB_BOARD_NAME);
  tail = new upd::Tail(size);
  mbedtls_md_init(&sum);
  if (mbedtls_md_setup(&sum, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 0) || mbedtls_md_starts(&sum)) { updateAbort(); return "Not enough free memory"; }
  expect = size;
  return nullptr;
}

const char* updateWrite(const uint8_t* p, size_t n) {
  if (!check) return "No update is running";
  if (!check->feed(p, n)) return "That isn't firmware for this board";
  if (size_t k = tail->feed(p, n)) if (mbedtls_md_update(&sum, p, k)) return "Could not check the file";
  return esp_ota_write(handle, p, n) == ESP_OK ? nullptr : "Writing to the chip failed";
}

void updateAbort() {
  if (!check) return;
  esp_ota_abort(handle);
  forget();
}

const char* updateEnd(char* version, size_t cap) {
  const char* e = check ? check->problem(expect) : "No update is running";
  if (!e && signedOnly()) {                          // before anything can start it
    uint8_t h[32];
    if (!tail->there()) e = "This file isn't signed. Use the one from Rhizome's release page";
    else if (mbedtls_md_finish(&sum, h) || !signatureGood(h, tail->signature())) e = "The signature is wrong. The file was changed, or it isn't from Rhizome";
  }
  if (e) { updateAbort(); return e; }
  strlcpy(version, check->version, cap);
  forget();
  if (esp_ota_end(handle) != ESP_OK) return "The file is damaged";      // checks the image's own checksum
  Preferences p;
  p.begin(NS_UPD, false);
  p.putString("slot", slot->label);
  p.end();
  if (esp_ota_set_boot_partition(slot) != ESP_OK) return "Could not switch to the new version";
  return nullptr;
}

void updateBoot() {                                  // at start, after the log is ready to take events
  const esp_partition_t* run = esp_ota_get_running_partition();
  esp_ota_img_states_t st;
  unproven = esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
  Preferences p;
  p.begin(NS_UPD, false);
  String want = p.isKey("slot") ? p.getString("slot") : String();
  if (want.length() && want != run->label) {
    printerNote("The update didn't start properly. The hub went back to " BR_VERSION);
    p.remove("slot");
  } else if (want.length() && !unproven) p.remove("slot");
  p.end();
}

void updateLoop(bool wifiUp) {
  if (!unproven || !wifiUp || millis() < PROVEN_MS) return;
  unproven = false;
  esp_ota_mark_app_valid_cancel_rollback();
  Preferences p;
  p.begin(NS_UPD, false);
  p.remove("slot");
  p.end();
  printerNote("Update to " BR_VERSION " confirmed");
}

bool updateUnproven() { return unproven; }
