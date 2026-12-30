// Makes a FAT file system in the first partition of a card. In a file of its own: the FAT library's header has a DIR, and so has
// history.cpp.
#include <stdlib.h>
#include "ff.h"
#include "app.h"

// drive: from sdcard_init(), not mounted, with its partition table written. Two copies of the file table, and the data
// starts on a whole 4 MB, as on a card from the shop.
bool cardMakeFat(uint8_t drive, uint32_t sectors) {
  if (drive >= FF_VOLUMES) return false;
  const size_t size = 16384;
  void* work = malloc(size);
  if (!work) return false;
  const char path[] = {(char)('0' + drive), ':', 0};
  MKFS_PARM how = {};
  how.fmt = FM_FAT | FM_FAT32;
  how.n_fat = 2;
  how.align = sectors >= 8388608 ? 8192 : 64;              // from 4 GB. A smaller card gets FAT16, where this makes the table itself longer
  const BYTE was = VolToPart[drive].pt;
  VolToPart[drive].pt = 1;                                 // into the first partition, instead of a new table with the library's own layout
  const FRESULT r = f_mkfs(path, &how, work, size);
  VolToPart[drive].pt = was;                               // 0: when mounting, look for the partition
  free(work);
  if (r != FR_OK) Serial.printf("[sd] formatting failed, FAT library error %d\n", (int)r);
  return r == FR_OK;
}
