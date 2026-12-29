#pragma once
// What the printer's error numbers mean. The full list comes from Bambu Studio on the PC that
// builds the firmware (scripts/error_texts.py). Without it, a few common codes are described
// here and the others name the part of the printer they are about.
#include <stdint.h>
#include <string.h>

namespace core {

// Layout, little-endian: "BRE1", number of health codes, number of error codes, then
// {attr, code, offset} and {code, offset}, both sorted, then the texts, each ending in 0.
class ErrorTable {
 public:
  ErrorTable() {}
  ErrorTable(const void* data, size_t size) {
    const uint8_t* d = (const uint8_t*)data;
    if (!d || size < 12 || memcmp(d, "BRE1", 4)) return;
    uint32_t h = get(d + 4), e = get(d + 8);
    if (h > 100000 || e > 100000) return;
    size_t head = 12 + (size_t)h * 12 + (size_t)e * 8;
    if (head > size || (head < size && d[size - 1] != 0)) return;
    d_ = d; h_ = h; e_ = e; pool_ = d + head; poolSize_ = size - head;
  }
  uint32_t count() const { return h_ + e_; }
  const char* health(uint32_t attr, uint32_t code) const { return find(d_ ? d_ + 12 : nullptr, h_, 12, attr, code); }
  const char* error(uint32_t code) const { return find(d_ ? d_ + 12 + (size_t)h_ * 12 : nullptr, e_, 8, code, 0); }

 private:
  static uint32_t get(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
  const char* find(const uint8_t* t, uint32_t n, size_t row, uint32_t a, uint32_t b) const {
    uint32_t lo = 0, hi = n;
    while (lo < hi) {
      uint32_t mid = (lo + hi) / 2;
      const uint8_t* p = t + mid * row;
      uint32_t x = get(p), y = row == 12 ? get(p + 4) : 0;
      if (x == a && y == b) {
        uint32_t off = get(p + row - 4);
        return off < poolSize_ ? (const char*)pool_ + off : nullptr;
      }
      if (x < a || (x == a && y < b)) lo = mid + 1; else hi = mid;
    }
    return nullptr;
  }
  const uint8_t* d_ = nullptr;
  const uint8_t* pool_ = nullptr;
  uint32_t h_ = 0, e_ = 0;
  size_t poolSize_ = 0;
};

inline const char* unknownText(uint32_t first) {
  switch (first >> 24) {
    case 0x03: return "Heating, motion or sensor problem. No description for this code";
    case 0x05: return "Mainboard, network or software message. No description for this code";
    case 0x07: return "Filament or AMS problem. No description for this code";
    case 0x08: return "Toolhead problem. No description for this code";
    case 0x0C: return "Camera or inspection problem. No description for this code";
    case 0x10: return "Timelapse or slicing setting. No description for this code";
    case 0x12: return "AMS lite problem. No description for this code";
    case 0x18: return "AMS HT problem. No description for this code";
  }
  return "No description for this code";
}

inline const char* describeError(const ErrorTable* t, uint32_t code) {
  if (const char* s = t ? t->error(code) : nullptr) return s;
  static const struct { uint32_t code; const char* text; } KNOWN[] = {
    {0x03004000, "The Z axis could not find its home position"},
    {0x03004005, "The hotend fan is not running at the right speed"},
    {0x03008016, "The nozzle is clogged"},
    {0x07FF8011, "The external spool is out of filament"},
    {0x12FF8001, "The filament was not cut. Check the cutter"},
    {0x12FF8011, "The AMS lite is out of filament"},
  };
  for (auto& k : KNOWN) if (k.code == code) return k.text;
  return unknownText(code);
}

inline const char* describeHealth(const ErrorTable* t, uint32_t attr, uint32_t code) {
  if (const char* s = t ? t->health(attr, code) : nullptr) return s;
  if (attr == 0x07FF2000 && code == 0x00020001) return "The external spool is out of filament";
  return unknownText(attr);
}

}  // namespace core
