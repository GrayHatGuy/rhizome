// What the small screen shows, drawn into a grid of colour numbers. Portable, tested in test/host.
// The page is laid out for 120x64 and fills larger grids; the screen's driver enlarges the grid by a whole number.
#pragma once
#include <ArduinoJson.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include "qr_core.h"
#include "screen_font.h"

namespace scr {

enum Color : uint8_t { BLACK, TEXT, DIM, GREEN, AMBER, RED, EMPTY, COLORS };   // on one colour: all but BLACK and EMPTY are lit
static const int CW = 6, CH = 9, MIN_W = 120, MIN_H = 64, BAND = 16;
enum Page : uint8_t { STATUS, TEMPS, HUB, PAGES };

// UTF-8 to the font's characters; what it doesn't have becomes one "?".
inline std::string plain(const char* s) {
  std::string o;
  bool gap = false;
  for (const uint8_t* p = (const uint8_t*)(s ? s : ""); *p;) {
    uint32_t c = *p++;
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (c >= 0x80) c = more ? c & (0x3F >> more) : 0xFFFD;
    while (more-- > 0 && (*p & 0xC0) == 0x80) c = c << 6 | (*p++ & 0x3F);
    bool have = (c >= 32 && c < 127) || (c >= 160 && c < 256);
    if (have) o += (char)c;
    else if (!gap) o += '?';
    gap = !have;
  }
  return o;
}

struct Grid {
  uint8_t* px;                                       // w * h colour numbers
  int w, h;
  void clear() { memset(px, BLACK, w * h); }
  void rect(int x, int y, int rw, int rh, uint8_t c) {
    for (int j = y; j < y + rh; j++) for (int i = x; i < x + rw; i++) if (i >= 0 && j >= 0 && i < w && j < h) px[j * w + i] = c;
  }
  void letter(int x, int y, uint8_t ch, uint8_t c, int size) {
    int k = ch >= 32 && ch < 127 ? ch - 32 : ch >= 160 ? ch - 160 + 95 : '?' - 32;
    for (int j = 0; j < CH; j++) for (int i = 0; i < CW; i++) if (FONT[k][j] & (0x20 >> i)) rect(x + i * size, y + j * size, size, size, c);
  }
  int text(int x, int y, const std::string& s, uint8_t c, int size = 1) {
    for (char ch : s) { letter(x, y, (uint8_t)ch, c, size); x += CW * size; }
    return x;
  }
  void right(int y, const std::string& s, uint8_t c, int edge) { text(edge - (int)s.size() * CW, y, s, c); }
};

inline std::string duration(int minutes) {
  char b[24];
  if (minutes >= 60) snprintf(b, sizeof(b), "%dh%02dm", minutes / 60, minutes % 60);
  else snprintf(b, sizeof(b), "%dm", minutes);
  return b;
}

// The part of a long text to show at this step: it waits at both ends and moves by one letter in between.
inline std::string slide(const std::string& s, int room, uint32_t step) {
  static const int WAIT = 6;
  int over = (int)s.size() - room;
  if (over <= 0) return s;
  int k = step % (over + 2 * WAIT);
  k = k < WAIT ? 0 : k - WAIT > over ? over : k - WAIT;
  return s.substr(k, room);
}

// One or two lines beside the large text, cut at a word if possible.
inline void wrap(const std::string& s, int room, std::string& a, std::string& b) {
  b.clear();
  a = s;
  if ((int)s.size() <= room) return;
  size_t cut = s.rfind(' ', room);
  if (cut == std::string::npos || !cut) { a = s.substr(0, room); b = s.substr(room, room); return; }
  a = s.substr(0, cut);
  b = s.substr(cut + 1, room);
}

struct Link { const char* state; const char* text; const char* hint; uint8_t color; };
inline const Link& link(const char* state) {
  static const Link L[] = {{"online", "Connected", "", GREEN},
                           {"connecting", "Connecting", "Please wait", AMBER},
                           {"unconfigured", "No printer yet", "Open the page below", AMBER},
                           {"camera", "Camera only", "Open the page below", GREEN},
                           {"no_wifi", "No Wi-Fi", "Looking for Wi-Fi", RED},
                           {"unreachable", "Printer is off?", "Can't reach printer", RED},
                           {"bad_code", "Access code?", "Access code refused", RED},
                           {"cert_changed", "Certificate?", "Certificate changed", RED},
                           {"mqtt_failed", "Printer refused", "Connection refused", RED},
                           {"lan_off", "LAN Only is off", "Needs LAN Only mode", AMBER}};
  for (const Link& l : L) if (!strcmp(l.state, state ? state : "")) return l;
  return L[1];
}

inline const char* stateName(const char* s) {
  static const char* const N[][2] = {{"IDLE", "Idle"}, {"RUNNING", "Printing"}, {"PAUSE", "Paused"}, {"PREPARE", "Preparing"},
                                     {"FINISH", "Finished"}, {"FAILED", "Stopped"}, {"SLICING", "Slicing"}};
  for (auto& n : N) if (!strcmp(n[0], s)) return n[1];
  return "";
}

// d: "link" and "printer" as in /api/state, and "hub": ip, dbm, version, board, uptime_min, heap_kb, and while the
// setup network is on "setup" with its name and password. step counts up for long names.
inline void draw(Grid g, JsonVariantConst d, uint8_t page, uint32_t step) {
  g.clear();
  JsonVariantConst p = d["printer"], hub = d["hub"], setup = hub["setup"];
  const int m = g.w >= 150 ? 2 : 0, x0 = m, x1 = g.w - m, room = (x1 - x0) / CW, H = g.h;
  char b[64];
  // 64 rows: many of these OLEDs show their top 16 rows in another colour (yellow over blue). Only the top line and the
  // progress bar go in that band, and everything else starts below it, so no line of text is cut in two colours.
  const bool low = H < 80;

  if (!setup.isNull()) {                             // the first thing anyone sees: must be complete on the smallest screen
    std::string id = plain(setup["ssid"] | ""), pw = plain(setup["password"] | ""), ip = plain(setup["ip"] | "192.168.4.1");
    static qr::Code code;                            // only drawn from the screen's task
    if (code.make(("WIFI:S:" + id + ";T:WPA;P:" + pw + ";;").c_str())) {
      // A phone's camera app joins by itself, and the setup page then opens. Beside it the same as text, for anyone it doesn't
      // work for. The light edge around the code is part of it.
      const int dot = (H - 6) / qr::N, side = dot * qr::N + 6, qx = g.w - side, qy = (H - side) / 2, fit = (qx - x0 - 1) / CW;
      g.rect(qx, qy, side, side, TEXT);
      for (int r = 0; r < qr::N; r++) for (int c = 0; c < qr::N; c++) if (code.dark[r][c]) g.rect(qx + 3 + c * dot, qy + 3 + r * dot, dot, dot, BLACK);
      std::string l[6] = {"Scan, or", id.substr(0, 8), id.size() > 8 ? id.substr(8) : "", pw.substr(0, pw.size() / 2), pw.substr(pw.size() / 2), ip};
      if (fit >= 12) { l[0] = "Scan to join"; l[1] = "or by hand:"; l[2] = id; l[3] = pw; l[4] = "Then open"; }
      const uint8_t wide[] = {TEXT, DIM, GREEN, GREEN, DIM, GREEN}, narrow[] = {DIM, GREEN, GREEN, AMBER, AMBER, TEXT};
      for (int i = 0; i < 6; i++) g.text(x0, low && !i ? 3 : low ? BAND + (i - 1) * (H - BAND - CH) / 4 : i * (H - CH) / 5, slide(l[i], fit, step), (fit >= 12 ? wide : narrow)[i]);
      return;
    }
    int gap = low ? (H - BAND - 5 * CH) / 4 : (H - 6 * CH) / 5;
    int y = 0;
    auto line = [&](const std::string& s, uint8_t c) { g.text(x0, y, slide(s, room, step), c); y = low && !y ? BAND : y + CH + gap; };
    line("Join this Wi-Fi:", DIM);
    line(plain(setup["ssid"] | ""), GREEN);
    line("Password:", DIM);
    line(plain(setup["password"] | ""), GREEN);
    line("Then open http://", DIM);
    line(plain(setup["ip"] | "192.168.4.1"), GREEN);
    return;
  }

  // Top line: connection and Wi-Fi signal. Bottom line: the address to open.
  const Link& l = link(d["link"]["state"] | "");
  bool on = !strcmp(l.state, "online");
  g.text(x0, 0, l.text, l.color);
  int dbm = hub["dbm"] | 0;
  if (dbm < 0) {
    snprintf(b, sizeof(b), "%ddBm", dbm);
    if ((int)(strlen(l.text) + strlen(b)) < room) g.right(0, b, dbm < -80 ? AMBER : DIM, x1);
  }
  const char* ip = hub["ip"] | "";
  g.text(x0, H - CH, *ip ? ip : "No address", *ip ? TEXT : DIM);

  if (page != STATUS) {
    const char* k[4];
    std::string v[4];
    if (page == TEMPS) {
      JsonVariantConst t = p["temps"], f = p["filament"];
      auto deg = [&](const char* n, const char* want) {
        if (!on || t[n].isNull()) return std::string("-");
        int w = t[want] | 0;
        if (w) snprintf(b, sizeof(b), "%d/%d\xB0" "C", (int)(t[n].as<float>() + .5f), w);
        else snprintf(b, sizeof(b), "%d\xB0" "C", (int)(t[n].as<float>() + .5f));
        return std::string(b);
      };
      k[0] = "Nozzle"; v[0] = deg("nozzle", "nozzle_target");
      k[1] = "Bed"; v[1] = deg("bed", "bed_target");
      k[2] = "Part fan"; snprintf(b, sizeof(b), "%d%%", p["fans"]["part"] | 0); v[2] = on ? b : "-";
      k[3] = "Speed"; v[3] = on ? plain(p["speed"]["name"] | "-") : "-";
      (void)f;
    } else {
      k[0] = "Rhizome"; v[0] = plain(hub["version"] | "");
      k[1] = "Up"; { int u = hub["uptime_min"] | 0; snprintf(b, sizeof(b), "%dd %dh", u / 1440, u / 60 % 24); v[1] = u < 1440 ? duration(u) : b; }
      k[2] = "Free mem"; snprintf(b, sizeof(b), "%dKB", hub["heap_kb"] | 0); v[2] = b;
      k[3] = "Board"; v[3] = plain(hub["board"] | "");
    }
    int top = low ? BAND : CH + 2, step2 = (H - CH - 2 - top) / 4;
    for (int i = 0; i < 4; i++) {
      int y = top + i * step2 + (step2 - CH) / 2, left = room - (int)strlen(k[i]) - 1;
      g.text(x0, y, k[i], DIM);
      g.right(y, slide(v[i], left, step), TEXT, x1);
    }
    return;
  }

  const int big = H >= 84 && g.w >= 150 ? 3 : 2, bh = CH * big;
  const int line = H >= 80 ? 11 : 10;
  const int yFacts = H - CH - line, yName = yFacts - line, yBar = low ? CH + 1 : yName - 8;
  const int yBig = low ? BAND : CH + 1 + (yBar - CH - 1 - bh) / 2;
  auto head = [&](const std::string& s, uint8_t c, const std::string& side, uint8_t sc) {
    int x = g.text(x0, yBig, s, c, big), left = (x1 - x - 3) / CW;
    if (side.empty() || left < 3) return;
    std::string a, z;
    wrap(side, left, a, z);
    int mid = yBig + bh / 2;
    if (z.empty()) g.right(mid - CH / 2, a, sc, x1);
    else { g.right(mid - CH, a, sc, x1); g.right(mid, z, sc, x1); }
  };
  if (!on) {
    head(!strcmp(l.state, "camera") ? "CAMERA" : !strcmp(l.state, "unconfigured") ? "SETUP" : "OFFLINE", l.color, "", DIM);
    if (*l.hint) g.text(x0, yFacts, slide(l.hint, room, step), DIM);
    return;
  }
  const char* st = p["state"] | "";
  bool act = !strcmp(st, "RUNNING") || !strcmp(st, "PAUSE") || !strcmp(st, "PREPARE"), paused = !strcmp(st, "PAUSE");
  JsonVariantConst fault = p["faults"][0];
  std::string job = plain(p["job"] | p["file"] | "");
  if (act) {
    int pct = p["progress"] | 0;
    pct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
    std::string side = paused ? "Paused" : plain(p["stage"] | stateName(st));
    if (paused && !p["pause"].isNull()) side += " " + duration((p["pause"]["seconds"] | 0) / 60);
    snprintf(b, sizeof(b), "%d%%", pct);
    head(b, paused ? AMBER : GREEN, side, paused ? AMBER : TEXT);
    int bw = x1 - x0;
    g.rect(x0, yBar, bw, 5, DIM);                    // a frame, so an empty bar shows on one colour too
    g.rect(x0 + 1, yBar + 1, bw - 2, 3, EMPTY);
    g.rect(x0 + 1, yBar + 1, (bw - 2) * pct / 100, 3, paused ? AMBER : GREEN);
    std::string left, right;
    if (!strcmp(st, "PREPARE") && (p["prepare_pct"] | 100) < 100) { snprintf(b, sizeof(b), "File %d%%", p["prepare_pct"] | 0); left = b; }
    else if ((p["remaining_min"] | 0) > 0) left = duration(p["remaining_min"]) + " left";
    if ((p["layers"] | 0) > 0) { snprintf(b, sizeof(b), "%d/%d", p["layer"] | 0, p["layers"] | 0); right = b; }
    size_t cut = left.find(" left");
    if (cut != std::string::npos && (int)(left.size() + right.size()) >= room) left.resize(cut);   // a very long print
    g.text(x0, yFacts, left, TEXT);
    if ((int)(left.size() + right.size()) < room) g.right(yFacts, right, DIM, x1);
  } else {
    bool dirty = !p["plate"].isNull(), clean = !p["state"].isNull() && (p["plate_clean"] | false);
    if (!fault.isNull()) head("ERROR", RED, "", RED);
    else if (dirty) head("PLATE", AMBER, "not clean", AMBER);
    else if (clean) head("READY", GREEN, "to print", GREEN);
    else head("CHECK", AMBER, "the plate", AMBER);
    g.text(x0, yFacts, stateName(st), DIM);
  }
  if (!fault.isNull()) {                             // instead of the name: what is wrong, or at least its number
    const char* t = fault["text"] | "";
    g.text(x0, yName, slide(plain(*t ? t : fault["code"] | "Printer error"), room, step), RED);
  } else g.text(x0, yName, slide(job, room, step), TEXT);
}

// One frame for a 128x64 one-colour screen: 8 pages of 128 bytes, lowest pixel of a page in bit 7. The page is 120 wide
// and wanders by a few pixels, so nothing burns in.
inline void toPages(const Grid& g, int shift, uint8_t out[1024]) {
  memset(out, 0, 1024);
  for (int y = 0; y < g.h && y < 64; y++)
    for (int x = 0; x < g.w && x + shift < 128; x++) {
      uint8_t c = g.px[y * g.w + x];
      if (c != BLACK && c != EMPTY) out[y / 8 * 128 + x + shift] |= 1 << (y & 7);
    }
}

}  // namespace scr
