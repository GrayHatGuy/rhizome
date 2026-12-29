#pragma once
#include <stddef.h>
#include <stdint.h>

// Reads the first part of a file from the printer over FTPS (port 990). Read-only: sends
// USER, PASS, PBSZ, PROT, TYPE, PASV and RETR, nothing else.
struct FtpHead {
  const char* ip;
  uint16_t port;
  const char* code;
  const uint8_t* pin;                // the printer's certificate; the code is not sent to any other
  uint32_t (*now)();                 // milliseconds
  uint32_t limitMs;
  // Next path to try, "" to skip one, false when there are no more.
  bool (*path)(void* ctx, int i, char* out, size_t n);
  // Called with everything received so far; return true to stop.
  bool (*enough)(void* ctx, size_t have, bool whole);
  void* ctx;
};

// Returns null if a file was read, else what went wrong.
const char* ftpReadHead(const FtpHead& c, uint8_t* buf, size_t cap);
