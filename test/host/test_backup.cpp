#include <iostream>
#include <string>
#include "backup_core.h"
using namespace core;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL line " << __LINE__ << ": " #x "\n"; bad++; } else ok++; } while (0)
static int ok = 0, bad = 0;
static const char* GOOD = R"({"format":"rhizome-settings","schema":1,"version":"0.8.0",
 "printer":{"ip":"192.168.1.50","serial":"0300AA000000000","name":"A1 mini"},
 "network_cameras":[{"name":"","host":""},{"name":"Side","host":"192.168.1.60:81"}],
 "camera":{"source":"network2","resolution":"640x480","quality":12,"fps":10,"mirror":false,"flip":true,"pictures_without_login":true},
 "controls":true,"clock_from_internet":false,"read_print_file":true})";

int main() {
  Backup b; JsonDocument d;
  auto load = [&]() { d.clear(); deserializeJson(d, GOOD); };
  auto err = [&](const char* part) { const char* e = parseBackup(d, b, "192.168.1.9"); return e && strstr(e, part); };
  load(); CHECK(!parseBackup(d, b, "192.168.1.9"));
  CHECK(b.hasPrinter && b.hasCamera && b.hasNet && !strcmp(b.ip, "192.168.1.50") && !strcmp(b.name, "A1 mini"));
  CHECK(b.source == 4 && !b.netHost[0][0] && !strcmp(b.netHost[1], "192.168.1.60:81"));     // empty slot kept
  CHECK(b.vflip && !b.hmirror && b.open && b.controls == 1 && b.ntp == 0 && b.files == 1);
  for (int i = 0; i < CAM_IDS; i++) CHECK(sourceFromName(sourceName(i)) == i);
  CHECK(sourceFromName("x") < 0 && sourceFromName(nullptr) < 0);
  for (int s = 0; s < NET_CAMS; s++) CHECK(netSlot(sourceFromName(("network" + std::to_string(s + 1)).c_str())) == s);

  load(); d["format"] = "other-settings"; CHECK(err("isn't a Rhizome"));
  d.clear(); CHECK(err("isn't a Rhizome"));
  deserializeJson(d, "[1,2]"); CHECK(err("isn't a Rhizome"));
  load(); d["format"] = 5; CHECK(err("isn't a Rhizome"));
  load(); d["schema"] = 2; CHECK(err("newer"));
  load(); d.remove("schema"); CHECK(err("damaged"));
  load(); d["printer"]["ip"] = "printer.local"; CHECK(err("address"));
  load(); d["printer"] = 7; CHECK(err("address"));
  load(); d["printer"]["serial"] = "a/#"; CHECK(err("serial"));
  load(); d["printer"]["name"] = std::string(40, 'x'); CHECK(err("name"));
  load(); d["camera"]["source"] = "network1"; CHECK(err("isn't in"));
  load(); d["camera"]["source"] = 3; CHECK(err("camera settings"));
  load(); d["camera"]["quality"] = 5; CHECK(err("camera settings"));
  load(); d["camera"]["fps"] = "10"; CHECK(err("camera settings"));
  load(); d["camera"]["flip"] = "yes"; CHECK(err("camera settings"));
  load(); d["camera"]["resolution"] = std::string(30, '1'); CHECK(err("camera settings"));
  load(); d["controls"] = 1; CHECK(err("damaged"));
  load(); d["network_cameras"][0]["host"] = "192.168.1.60:81"; CHECK(err("twice"));
  load(); d["network_cameras"][0]["host"] = "192.168.1.9"; CHECK(err("own camera"));
  load(); d["network_cameras"][0]["host"] = "evil.example/x"; CHECK(err("IP address"));
  load(); for (int i = 0; i < 3; i++) d["network_cameras"].add<JsonObject>(); CHECK(err("Up to 4"));
  load(); d["network_cameras"] = "x"; CHECK(err("Up to 4"));
  d.clear(); d["format"] = BACKUP_FORMAT; d["schema"] = 1; CHECK(err("no settings"));
  d["read_print_file"] = false; CHECK(!parseBackup(d, b, nullptr) && !b.hasPrinter && b.files == 0 && b.ntp == -1);
  CHECK(b.hideName == -1);                                       // a file from before 1.7 leaves the choice alone
  d["hide_name"] = true; CHECK(!parseBackup(d, b, nullptr) && b.hideName == 1); d["hide_name"] = false; CHECK(!parseBackup(d, b, nullptr) && b.hideName == 0);
  d["hide_name"] = "yes"; CHECK(err("damaged"));
  d.clear(); d["format"] = BACKUP_FORMAT; d["schema"] = 1; d["hide_name"] = true; CHECK(!parseBackup(d, b, nullptr));
  std::cout << ok << " passed, " << bad << " failed\n";
  return bad != 0;
}
