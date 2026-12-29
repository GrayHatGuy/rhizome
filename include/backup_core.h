#pragma once
// Settings file for export and import. It never holds a password, the access code or the token.
#include "core.h"

namespace core {

static const char* const BACKUP_FORMAT = "rhizome-settings";
static const int BACKUP_SCHEMA = 1;

struct Backup {
  bool hasPrinter, hasCamera, hasNet;
  char ip[16], serial[21], name[40];
  int source;                                  // camera number, 0 = off
  char resolution[12];
  int quality, fps;
  bool hmirror, vflip, open;
  char netName[NET_CAMS][20], netHost[NET_CAMS][22];
  int controls, ntp, files, plateCam, hideName;          // -1 = not in the file
};

inline bool copyText(JsonVariantConst v, char* dst, size_t cap) {
  const char* s = v.as<const char*>();
  if (!s) s = "";
  size_t n = strlen(s);
  if (n >= cap) return false;
  memcpy(dst, s, n + 1);
  return true;
}

// Slots keep their place, because a camera is known by its number. Returns the problem, or null.
inline const char* parseNetCams(JsonVariantConst v, char name[NET_CAMS][20], char host[NET_CAMS][22], const char* ownIp) {
  if (!v.is<JsonArrayConst>() || v.size() > (size_t)NET_CAMS) return "Up to 4 network cameras";
  memset(name, 0, NET_CAMS * 20);
  memset(host, 0, NET_CAMS * 22);
  int i = 0;
  for (JsonVariantConst c : v.as<JsonArrayConst>()) {
    char ip[16];
    uint16_t port;
    if (!copyText(c["name"], name[i], 20)) return "Camera names can have up to 19 characters";
    if (!copyText(c["host"], host[i], 22) || (host[i][0] && !parseCamHost(host[i], ip, port)))
      return "Enter each camera's IP address, for example 192.168.1.60";
    if (!host[i][0]) { name[i++][0] = 0; continue; }
    if (ownIp && !strcmp(ownIp, ip)) return "The hub's own camera is already on the page";
    for (int k = 0; k < i; k++)
      if (!strcmp(host[k], host[i])) return "The same camera is listed twice";
    i++;
  }
  return nullptr;
}

inline const char* sourceName(int cam) {
  static const char* const N[CAM_IDS] = {"off", "hub", "network1", "printer", "network2", "network3", "network4"};
  return cam >= 0 && cam < CAM_IDS ? N[cam] : "off";
}

inline int sourceFromName(const char* s) {
  for (int i = 0; s && i < CAM_IDS; i++) if (!strcmp(s, sourceName(i))) return i;
  return -1;
}

inline bool readFlag(JsonVariantConst v, int& out) {   // missing is fine, anything but true or false isn't
  out = -1;
  if (v.isNull()) return true;
  if (!v.is<bool>()) return false;
  out = v.as<bool>();
  return true;
}

// Checks everything, so that a bad file changes nothing. Returns the problem, or null.
inline const char* parseBackup(JsonVariantConst d, Backup& b, const char* ownIp) {
  memset(&b, 0, sizeof(b));
  b.controls = b.ntp = b.files = b.plateCam = b.hideName = -1;
  const char* f = d["format"].as<const char*>();
  if (!f || strcmp(f, BACKUP_FORMAT)) return "This isn't a Rhizome settings file";
  if (!d["schema"].is<int>() || d["schema"].as<int>() < 1) return "The settings file is damaged";
  if (d["schema"].as<int>() > BACKUP_SCHEMA) return "This file is from a newer version. Update the hub first";
  JsonVariantConst p = d["printer"], c = d["camera"], n = d["network_cameras"];
  if (!p.isNull()) {
    if (!copyText(p["ip"], b.ip, sizeof(b.ip)) || !validIp(b.ip)) return "The file's printer address is not valid";
    if (!copyText(p["serial"], b.serial, sizeof(b.serial)) || !validSerial(b.serial)) return "The file's serial number is not valid";
    if (!copyText(p["name"], b.name, sizeof(b.name))) return "The file's printer name is too long";
    b.hasPrinter = true;
  }
  if (!n.isNull()) {
    if (const char* e = parseNetCams(n, b.netName, b.netHost, ownIp)) return e;
    b.hasNet = true;
  }
  if (!c.isNull()) {
    int h, v, o;
    b.source = sourceFromName(c["source"].as<const char*>());
    if (b.source < 0 || !copyText(c["resolution"], b.resolution, sizeof(b.resolution)) || !b.resolution[0] ||
        !c["quality"].is<int>() || !c["fps"].is<int>() ||
        !readFlag(c["mirror"], h) || !readFlag(c["flip"], v) || !readFlag(c["pictures_without_login"], o))
      return "The file's camera settings are not valid";
    b.quality = c["quality"].as<int>();
    b.fps = c["fps"].as<int>();
    if (b.quality < 10 || b.quality > 40 || b.fps < 1 || b.fps > 15) return "The file's camera settings are not valid";
    b.hmirror = h == 1; b.vflip = v == 1; b.open = o == 1;
    if (b.hasNet && netSlot(b.source) >= 0 && !b.netHost[netSlot(b.source)][0]) return "The file's dashboard camera isn't in its camera list";
    b.hasCamera = true;
  }
  if (!readFlag(d["controls"], b.controls) || !readFlag(d["clock_from_internet"], b.ntp) || !readFlag(d["read_print_file"], b.files) ||
      !readFlag(d["plate_camera"], b.plateCam) || !readFlag(d["hide_name"], b.hideName))
    return "The settings file is damaged";
  if (!b.hasPrinter && !b.hasCamera && !b.hasNet && b.controls < 0 && b.ntp < 0 && b.files < 0 && b.plateCam < 0 && b.hideName < 0) return "The file has no settings in it";
  return nullptr;
}

}  // namespace core
