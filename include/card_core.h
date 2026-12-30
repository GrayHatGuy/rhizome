// What is on a microSD card that couldn't be opened, from its first sectors, and the partition table for a new one.
// Portable, tested in test/host.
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

// The partition table of a card that the hub formats, laid out the way cards are sold: one partition that starts at 4 MB. The table
// that the FAT library makes by itself starts at sector 63, ends on the very last sector and has no disk ID. Windows read such a card,
// but gave it no drive letter (seen on 2026-12-29).
const uint32_t PART_START = 8192, PART_LEAST = 131072;     // sectors of 512 bytes; the least is 64 MB

inline void put32(uint8_t* p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = v >> (8 * i); }

// The old way to give a place on a disk, with 255 heads and 63 sectors. Past its end, all of it is at the highest value.
inline void chs(uint8_t* p, uint32_t sector) {
  const uint32_t c = sector / (255 * 63), h = sector / 63 % 255, s = sector % 63 + 1;
  if (c > 1023) { p[0] = 0xFE; p[1] = p[2] = 0xFF; return; }
  p[0] = h; p[1] = s | (c >> 2 & 0xC0); p[2] = c;
}

// Fills sector 0. sectors: of the whole card. id: any number, 0 becomes 1. False if the card is too small.
inline bool partition(uint8_t* s, uint32_t sectors, uint32_t id) {
  if (sectors < PART_LEAST) return false;
  const uint32_t size = (sectors - PART_START - 2048) / 2048 * 2048;   // whole megabytes, and at least one is left free at the end
  memset(s, 0, 512);
  put32(s + 440, id ? id : 1);
  uint8_t* p = s + 446;
  chs(p + 1, PART_START);
  p[4] = 0x0C;                                             // FAT32. The FAT library corrects it for a small card
  chs(p + 5, PART_START + size - 1);
  put32(p + 8, PART_START);
  put32(p + 12, size);
  s[510] = 0x55; s[511] = 0xAA;
  return true;
}

}  // namespace cardfmt
