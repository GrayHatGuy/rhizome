// The card below the file system: answers, or not.
#pragma once
#include <stdint.h>
#include "SPI.h"
typedef int sdcard_type_t;
#define CARD_UNKNOWN 4
inline uint8_t sdcard_init(uint8_t, SPIClass*, int) { return 0; }
inline uint8_t sdcard_uninit(uint8_t) { return 0; }
inline sdcard_type_t sdcard_type(uint8_t) { return 0; }
inline uint32_t sdcard_num_sectors(uint8_t) { return 0; }
inline bool sd_read_raw(uint8_t, uint8_t*, uint32_t) { return false; }
inline bool sd_write_raw(uint8_t, uint8_t*, uint32_t) { return false; }
extern "C" inline uint8_t ff_disk_initialize(uint8_t) { return 1; }
