// What is on a microSD card that couldn't be opened, from its first sectors. Portable, tested in test/host.
#pragma once
#include <stdint.h>
#include <string.h>

namespace cardfmt {

enum Kind { BLANK, FAT, EXFAT, NTFS, GPT, OTHER };

inline bool signedSector(const uint8_t* s) { return s[510] == 0x55 && s[511] == 0xAA; }

// A sector that starts a file system. OTHER: it doesn't.
inline Kind volume(const uint8_t* s) {
  if (!memcmp(s + 3, "EXFAT   ", 8)) return EXFAT;
  if (!memcmp(s + 3, "NTFS    ", 8)) return NTFS;
  if (signedSector(s) && (s[0] == 0xEB || s[0] == 0xE9) && (!memcmp(s + 82, "FAT32", 5) || !memcmp(s + 54, "FAT", 3))) return FAT;
  return OTHER;
}

// Sector 0. start: where the first partition begins, if it has to be looked at too; else 0.
inline Kind first(const uint8_t* s, uint32_t& start) {
  start = 0;
  if (!signedSector(s)) return BLANK;
  const Kind v = volume(s);
  if (v != OTHER) return v;
  for (int i = 0; i < 4; i++) {
    const uint8_t* p = s + 446 + 16 * i;
    if (p[4] == 0xEE) return GPT;
    if (!p[4]) continue;
    start = p[8] | p[9] << 8 | p[10] << 16 | (uint32_t)p[11] << 24;
    return OTHER;
  }
  return BLANK;
}

inline const char* text(Kind k) {
  switch (k) {
    case BLANK: return "it has no format. Format it as FAT32";
    case EXFAT: return "it is formatted as exFAT. Format it as FAT32";
    case NTFS: return "it is formatted as NTFS. Format it as FAT32";
    case GPT: return "it has a GPT partition table. It needs MBR, with one FAT32 partition";
    case FAT: return "it is FAT32, but the hub can't open it. Format it again, or try another card";
    default: return "the hub doesn't know its format. Format it as FAT32";
  }
}

}  // namespace cardfmt
