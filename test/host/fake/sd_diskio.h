// The card below the file system: answers, or not.
#pragma once
#include <stdint.h>
#include <map>
#include <string>
#include "SPI.h"
typedef int sdcard_type_t;
#define CARD_UNKNOWN 4
uint8_t sdcard_init(uint8_t, SPIClass*, int);
inline uint8_t sdcard_uninit(uint8_t) { return 0; }
sdcard_type_t sdcard_type(uint8_t);
struct RawCard { uint32_t sectors = 0; std::map<uint32_t, std::string> s; int writes = 0, failAt = -1, inits = 0; };
extern RawCard rawCard;
inline uint32_t sdcard_num_sectors(uint8_t) { return rawCard.sectors; }
inline bool sd_read_raw(uint8_t, uint8_t*, uint32_t) { return false; }
inline bool sd_write_raw(uint8_t, uint8_t* b, uint32_t n) { if (rawCard.writes++ == rawCard.failAt) return false; rawCard.s[n].assign((char*)b, 512); return true; }
extern "C" inline uint8_t ff_disk_initialize(uint8_t) { return 1; }
