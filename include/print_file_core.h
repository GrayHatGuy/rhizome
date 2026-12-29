// Finds the preview picture and the G-code header in the first part of a sliced .gcode.3mf
// (a ZIP file). Works on an incomplete file: printers can only send files from the start.
#pragma once
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace pf {

// How much of the file is read at most. The pictures of every plate come before the G-code: 7 plates have 180 KB of them.
static const size_t HEAD_CAP = 1024 * 1024;

struct Info {
  float grams = 0, metres = 0;
  uint32_t estimateS = 0;
  int layers = 0;
};

inline uint32_t le(const uint8_t* p, int n) {
  uint32_t v = 0;
  for (int i = n - 1; i >= 0; i--) v = v << 8 | p[i];
  return v;
}

// Length of a complete PNG at p, or 0 if it is not one or not all there.
inline size_t pngLength(const uint8_t* p, size_t n) {
  static const uint8_t SIG[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
  if (n < 8 || memcmp(p, SIG, 8)) return 0;
  size_t at = 8;
  while (at + 12 <= n) {
    uint32_t len = (uint32_t)p[at] << 24 | (uint32_t)p[at + 1] << 16 | (uint32_t)p[at + 2] << 8 | p[at + 3];
    if (len > n || at + 12 + len > n) return 0;
    if (!memcmp(p + at + 4, "IEND", 4)) return at + 12 + len;
    at += 12 + len;
  }
  return 0;
}

// "1h 11m 9s", "2d 3h 4m" -> seconds
inline uint32_t parseTime(const char* s) {
  uint32_t t = 0;
  while (*s == ' ') s++;
  while (isdigit((unsigned char)*s)) {
    char* e;
    uint32_t v = strtoul(s, &e, 10);
    uint32_t f = *e == 'd' ? 86400 : *e == 'h' ? 3600 : *e == 'm' ? 60 : *e == 's' ? 1 : 0;
    if (!f) break;
    t += v * f;
    s = e + 1;
    while (*s == ' ') s++;
  }
  return t;
}

// Sum of "12.3,4.5": one value per filament.
inline float parseSum(const char* s) {
  float t = 0;
  while (true) {
    char* e;
    float v = strtof(s, &e);
    if (e == s) break;
    t += v;
    s = e;
    while (*s == ' ') s++;
    if (*s != ',') break;
    s++;
  }
  return t;
}

// text must end with 0. True if it is a slicer header with at least a time or a weight.
inline bool parseHeader(const char* text, Info& i) {
  auto after = [&](const char* k) -> const char* { const char* p = strstr(text, k); return p ? p + strlen(k) : nullptr; };
  if (const char* p = after("total estimated time:")) i.estimateS = parseTime(p);
  if (const char* p = after("total layer number:")) i.layers = atoi(p);
  if (const char* p = after("total filament weight [g] :")) i.grams = parseSum(p);
  if (const char* p = after("total filament length [mm] :")) i.metres = parseSum(p) / 1000;
  return i.estimateS || i.grams > 0;
}

struct Entry { const char* name; int nameLen; int method; size_t data; };

// Next ZIP entry at or after pos. Found by its marker, not by adding up sizes, because
// slicers may leave the sizes out of these headers.
inline bool nextEntry(const uint8_t* b, size_t n, size_t& pos, Entry& e) {
  for (; pos + 30 <= n; pos++) {
    if (b[pos] != 'P' || memcmp(b + pos, "PK\3\4", 4)) continue;
    int method = le(b + pos + 8, 2), nl = le(b + pos + 26, 2), xl = le(b + pos + 28, 2);
    if (le(b + pos + 4, 2) > 63 || (method != 0 && method != 8) || nl < 1 || nl > 200) continue;
    if (pos + 30 + nl + xl > n) return false;      // the rest is not here yet
    bool text = true;
    for (int i = 0; i < nl; i++) if (b[pos + 30 + i] < 32) text = false;
    if (!text) continue;
    e.name = (const char*)b + pos + 30;
    e.nameLen = nl;
    e.method = method;
    e.data = pos + 30 + nl + xl;
    pos = e.data;
    return true;
  }
  return false;
}

// "Metadata/plate_12.gcode" -> 12; -1 if the name is something else.
inline int plateOf(const Entry& e, const char* ext) {
  static const char P[] = "Metadata/plate_";
  const int pl = sizeof(P) - 1, xl = strlen(ext);
  if (e.nameLen <= pl + xl || memcmp(e.name, P, pl) || memcmp(e.name + e.nameLen - xl, ext, xl)) return -1;
  int v = 0;
  for (int i = pl; i < e.nameLen - xl; i++) {
    if (!isdigit((unsigned char)e.name[i])) return -1;
    v = v * 10 + e.name[i] - '0';
  }
  return v;
}

// "/data/Metadata/plate_2.gcode" -> 2: the printer names the plate of a file with several. -1 = it doesn't.
inline int plateIn(const char* gcodeFile) {
  const char* p = strstr(gcodeFile, "Metadata/plate_");
  if (!p) return -1;
  Entry e = {p, (int)strlen(p), 0, 0};
  return plateOf(e, ".gcode");
}

// inflate(in, n, out, cap) unpacks the start of raw deflate data and returns the bytes written.
typedef size_t (*Inflate)(const uint8_t* in, size_t n, uint8_t* out, size_t cap);

struct Found {
  bool gcode = false;               // header read
  size_t png = 0, pngLen = 0;       // position of the preview, pngLen 0 = none so far
  size_t top = 0, topLen = 0;       // the same, seen from above
  Info info;
};

// Looks through what has arrived so far. work: room to unpack the header, at least 2 KB.
// Returns true once there is no reason to read on. want: only this plate, no other one's weight or picture; -1 = the first.
inline bool scan(const uint8_t* b, size_t n, bool whole, Inflate inflate, char* work, size_t cap, Found& f, int want = -1) {
  static const size_t ENOUGH = 6000;                 // packed bytes that surely cover the header
  size_t pos = 0, firstPng = 0, firstLen = 0;
  int plate = want, onlyPlate = -1;
  bool several = false;
  Entry e;
  f = Found();
  while (nextEntry(b, n, pos, e)) {
    if (plateOf(e, ".gcode") < 0 || (want >= 0 && plateOf(e, ".gcode") != want)) continue;
    if (n - e.data < ENOUGH && !whole) break;
    size_t m = n - e.data, got;
    if (e.method == 8) got = inflate(b + e.data, m, (uint8_t*)work, cap - 1);
    else { got = m < cap - 1 ? m : cap - 1; memcpy(work, b + e.data, got); }
    work[got] = 0;
    if (parseHeader(work, f.info)) { f.gcode = true; plate = plateOf(e, ".gcode"); }
    break;
  }
  pos = 0;
  while (nextEntry(b, n, pos, e)) {
    int p = plateOf(e, ".png");
    if (p < 0 || e.method != 0) continue;
    if (onlyPlate >= 0 && p != onlyPlate) several = true;
    onlyPlate = p;
    size_t len = pngLength(b + e.data, n - e.data);
    if (!len) continue;
    if (!firstLen) { firstPng = e.data; firstLen = len; }
    if (p == plate) { f.png = e.data; f.pngLen = len; break; }
  }
  if (!f.pngLen && want < 0 && !several) { f.png = firstPng; f.pngLen = firstLen; }   // no picture is better than another plate's
  pos = 0;
  while (plate >= 0 && nextEntry(b, n, pos, e)) {    // "Metadata/top_<plate>.png"
    char top[32];
    int wl = snprintf(top, sizeof(top), "Metadata/top_%d.png", plate);
    if (e.nameLen != wl || memcmp(e.name, top, wl) || e.method != 0) continue;
    f.topLen = pngLength(b + e.data, n - e.data);
    f.top = e.data;
    break;
  }
  return f.gcode;                                    // pictures come before the G-code
}

// A name we are willing to send to the printer's file server.
inline bool safeName(const char* s) {
  size_t n = strlen(s);
  if (n < 5 || n > 200 || strstr(s, "..")) return false;
  for (; *s; s++) if ((unsigned char)*s < 32 || *s == '\\' || (unsigned char)*s == 127) return false;
  return true;
}

// Where the running print's file may be, most likely first. Returns false when out of ideas.
inline bool candidate(int i, const char* gcodeFile, const char* job, char* out, size_t n) {
  const char* base = strrchr(gcodeFile, '/');
  base = base ? base + 1 : gcodeFile;
  size_t bl = strlen(base);
  bool is3mf = bl > 4 && !strcmp(base + bl - 4, ".3mf");
  switch (i) {
    case 0: snprintf(out, n, "/%s", is3mf ? base : ""); break;
    case 1: snprintf(out, n, "/%s.gcode.3mf", job); break;
    case 2: snprintf(out, n, "/%s.3mf", job); break;
    case 3: snprintf(out, n, "/cache/%s", is3mf ? base : ""); break;
    case 4: snprintf(out, n, "/cache/%s.3mf", job); break;
    default: return false;
  }
  if (!safeName(out) || strlen(out) + 1 >= n) out[0] = 0;       // skip this one
  return true;
}

}  // namespace pf
