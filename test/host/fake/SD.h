// A card in memory. Like the real core: 4 KB are kept back until close(), and an error at close() is not reported.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <string>
#define FILE_READ "r"
#define FILE_WRITE "w"
#define FILE_APPEND "a"
#define CARD_NONE 0
struct PowerLoss {};
struct Card {
  std::map<std::string, std::string> f;
  int ops = 0, dieAt = -1;                           // power is lost at this change to the card
  bool dead = false, present = true, failClose = false;
  long badAt = -1;                                   // reading badFile fails from here on
  std::string badFile;
  std::function<void()> onRead;
  void op() { if (dead) throw PowerLoss(); if (ops++ == dieAt) { dead = true; throw PowerLoss(); } }
};
extern Card sdCard;
struct FakeFile {
  std::string p, buf, was;
  bool w = false, open = true;
  size_t pos = 0;
  void close() {
    if (!open) return;
    open = false;
    if (w && !sdCard.dead && sdCard.present && !sdCard.failClose) sdCard.f[p] += buf;
  }
  ~FakeFile() { close(); }
};
struct File {
  std::shared_ptr<FakeFile> i;
  operator bool() const { return i && i->open; }
  size_t size() { return !*this ? 0 : i->w ? sdCard.f[i->p].size() + i->buf.size() : i->was.size(); }
  size_t position() { return i->pos; }
  bool seek(size_t n) { i->pos = n; return true; }
  int available() { return *this ? (int)(i->was.size() - i->pos) : 0; }
  int read() { uint8_t c; return read(&c, 1) == 1 ? c : -1; }
  size_t read(uint8_t* b, size_t n) {
    if (!*this) return 0;
    if (sdCard.onRead) { auto f = sdCard.onRead; sdCard.onRead = nullptr; f(); }
    if (sdCard.badAt >= 0 && i->p == sdCard.badFile && (long)i->pos >= sdCard.badAt) return 0;
    size_t m = std::min(n, i->was.size() - i->pos);
    memcpy(b, i->was.data() + i->pos, m);
    i->pos += m;
    return m;
  }
  size_t readBytes(char* b, size_t n) { return read((uint8_t*)b, n); }
  size_t readBytesUntil(char t, char* b, size_t n) { size_t k = 0; while (k < n) { int c = read(); if (c < 0 || c == t) break; b[k++] = c; } return k; }
  size_t write(const uint8_t* b, size_t n) { if (!*this) return 0; i->buf.append((const char*)b, n); return n; }
  size_t write(uint8_t c) { return write(&c, 1); }
  size_t print(const char* s) { return write((const uint8_t*)s, strlen(s)); }
  void close() { if (*this && i->w) sdCard.op(); if (i) i->close(); i.reset(); }
};
struct FakeSd {
  uint64_t used = 0;
  bool begin(int, struct FakeSpi&, int, const char*, int, bool = false) { return sdCard.present; }
  void end() {}
  int cardType() { return 1; }
  uint64_t totalBytes() { return 32ull << 30; }
  uint64_t usedBytes() { return used; }
  bool exists(const char* p) { return sdCard.present && (sdCard.f.count(p) || !strcmp(p, "/rhizome")); }
  bool mkdir(const char*) { return true; }
  bool remove(const char* p) { sdCard.op(); return sdCard.f.erase(p) > 0; }
  bool rename(const char* a, const char* b) {
    sdCard.op();
    if (!sdCard.f.count(a) || sdCard.f.count(b)) return false;
    sdCard.f[b] = sdCard.f[a];
    sdCard.f.erase(a);
    return true;
  }
  File open(const char* p, const char* m) {
    File f;
    if (!sdCard.present || (m[0] == 'r' && !sdCard.f.count(p))) return f;
    f.i = std::make_shared<FakeFile>();
    f.i->p = p;
    if (m[0] == 'r') { f.i->was = sdCard.f[p]; return f; }
    f.i->w = true;
    try { sdCard.op(); } catch (PowerLoss&) { f.i->open = false; throw; }
    if (m[0] == 'w') sdCard.f[p] = ""; else sdCard.f[p];
    return f;
  }
};
extern FakeSd SD;
