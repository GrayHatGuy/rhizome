// Checks a firmware file while it arrives. Every Rhizome build carries "RHIZOME-FW:<version>;BOARD:<board>;".
// Before 1.4 there was no board in it, and only the XIAO ESP32S3.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace upd {

static const int MARK_LEN = 11;                      // "RHIZOME-FW:"

struct Check {
  const char* mark;                                  // the running build's own mark: the text isn't written here a second time
  char version[16] = "";
  char board[24] = "xiao_s3";
  size_t got = 0;
  bool bad = false;
  const char* mine;                                  // the running build's board
  Check(const char* m, const char* b) : mark(m), mine(b) {}

  // false: this can't be Rhizome firmware, stop.
  bool feed(const uint8_t* p, size_t n) {
    for (size_t i = 0; i < n && got + i < 24; i++) head[got + i] = p[i];
    got += n;
    if (got >= 24 && !headSeen) {
      headSeen = true;
      // ESP image: magic E9, chip 9 = ESP32-S3
      bad = head[0] != 0xE9 || (head[12] | head[13] << 8) != 9;
    }
    for (size_t i = 0; i < n && !done && !bad; i++) {
      char c = p[i];
      if (version[0]) {                              // right after the version: the board, or something else in an older file
        static const char B[] = "BOARD:";
        const int BL = sizeof(B) - 1;
        if (bn < BL) { if (c == B[bn]) bn++; else done = true; }
        else if (c == ';') { if (bn > BL) { memcpy(board, b, bn - BL); board[bn - BL] = 0; } done = true; }
        else if (((c >= '0' && c <= '9') || c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) && bn - BL < (int)sizeof(board) - 1) { b[bn - BL] = c; bn++; }
        else { strcpy(board, "?"); done = true; }
        continue;
      }
      if (hit < MARK_LEN) hit = c == mark[hit] ? hit + 1 : c == mark[0] ? 1 : 0;
      else if (c == ';' && vn) { memcpy(version, v, vn); version[vn] = 0; }
      else if (((c >= '0' && c <= '9') || c == '.' || c == '-' || (c >= 'a' && c <= 'z')) && vn < (int)sizeof(version) - 1) v[vn++] = c;
      else { hit = vn = 0; }
    }
    return !bad;
  }
  const char* problem(size_t size) const {
    if (bad || got < 24) return "That isn't firmware for this board";
    if (got != size) return "The file didn't arrive completely";
    if (!version[0]) return "That isn't Rhizome firmware, or it's older than 1.2";
    if (strcmp(board, mine)) return "That firmware is for another board";
    return nullptr;
  }
 private:
  uint8_t head[24] = {0};
  bool headSeen = false;
  bool done = false;
  int hit = 0, vn = 0, bn = 0;
  char v[16], b[24];
};

// A signed file ends with 80 bytes: this text, then the signature of everything before it. Older versions ignore them.
struct Tail {
  static const int SIZE = 80, TEXT = 16;
  static const char* text() { return "RHIZOME-SIGNED-1"; }
  size_t body;                                       // how much comes before them
  size_t got = 0;
  uint8_t t[SIZE];
  explicit Tail(size_t size) : body(size > SIZE ? size - SIZE : 0) { memset(t, 0, sizeof(t)); }
  // Takes the next piece of the file. Returns how much of it belongs to the signed part.
  size_t feed(const uint8_t* p, size_t n) {
    size_t mine = got >= body ? 0 : body - got < n ? body - got : n;
    for (size_t i = mine; i < n; i++) { size_t k = got + i - body; if (k < SIZE) t[k] = p[i]; }
    got += n;
    return mine;
  }
  bool there() const { return body && got == body + SIZE && !memcmp(t, text(), TEXT); }
  const uint8_t* signature() const { return t + TEXT; }
};

}  // namespace upd
