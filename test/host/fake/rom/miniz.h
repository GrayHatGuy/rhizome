#pragma once
#include <zlib.h>
#include <cstdint>
#include <cstring>
struct tinfl_decompressor { int x; };
#define TINFL_FLAG_HAS_MORE_INPUT 1
#define TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF 2
inline void tinfl_init(tinfl_decompressor*) {}
inline void tinfl_decompress(tinfl_decompressor*, const uint8_t* in, size_t* il, uint8_t*, uint8_t* out, size_t* ol, int) {
  z_stream z;
  memset(&z, 0, sizeof(z));
  inflateInit2(&z, -15);
  z.next_in = (Bytef*)in; z.avail_in = *il; z.next_out = out; z.avail_out = *ol;
  inflate(&z, Z_SYNC_FLUSH);
  *ol = z.total_out;
  inflateEnd(&z);
}
