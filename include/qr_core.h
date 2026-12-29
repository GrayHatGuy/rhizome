// A QR code for the setup network on the hub's own screen. One size only: version 3 (29 x 29 squares), level M (15 % may be
// unreadable), up to 42 bytes. That is what fits 64 rows at 2 dots a square. Portable, tested in test/host.
#pragma once
#include <stdint.h>
#include <string.h>

namespace qr {

static const int N = 29, MOST = 42, DATA = 44, CHECK_BYTES = 26;

struct Code {
  uint8_t dark[N][N];                                // 1 = dark

  bool make(const char* text) {                      // false: too long
    size_t len = strlen(text);
    if (len > MOST) return false;
    uint8_t cw[DATA + CHECK_BYTES] = {0};
    int bit = 0;
    auto put = [&](uint32_t v, int n) { while (n--) { cw[bit >> 3] |= (v >> n & 1) << (7 - (bit & 7)); bit++; } };
    put(4, 4);                                       // bytes
    put(len, 8);
    for (size_t i = 0; i < len; i++) put((uint8_t)text[i], 8);
    int used = (bit + 4 + 7) / 8;                    // four zero bits end it
    for (int i = used < DATA ? used : DATA, k = 0; i < DATA; i++, k++) cw[i] = k & 1 ? 0x11 : 0xEC;
    check(cw);

    uint8_t fixed[N][N];
    memset(dark, 0, sizeof(dark));
    memset(fixed, 0, sizeof(fixed));
    auto set = [&](int r, int c, bool d) { if (r >= 0 && c >= 0 && r < N && c < N) { dark[r][c] = d; fixed[r][c] = 1; } };
    auto ring = [&](int r, int c, int most) {        // squares in squares: three corners, and a small one
      for (int y = -most; y <= most; y++)
        for (int x = -most; x <= most; x++) { int d = far(y, x); set(r + y, c + x, most == 4 ? d != 2 && d != 4 : d != 1); }
    };
    for (int i = 0; i < N; i++) { set(6, i, !(i & 1)); set(i, 6, !(i & 1)); }
    ring(3, 3, 4); ring(3, N - 4, 4); ring(N - 4, 3, 4); ring(22, 22, 2);
    format(set, 0);

    bit = 0;                                         // two columns at a time, up and down, from the right
    for (int right = N - 1; right > 0; right -= 2) {
      if (right == 6) right--;
      bool up = ((right + 1) & 2) == 0;
      for (int i = 0; i < N; i++)
        for (int c = right; c > right - 2; c--) {
          int r = up ? N - 1 - i : i;
          if (fixed[r][c]) continue;
          dark[r][c] = bit < (DATA + CHECK_BYTES) * 8 ? cw[bit >> 3] >> (7 - (bit & 7)) & 1 : 0;
          bit++;
        }
    }
    int best = 0;
    long least = -1;
    for (int m = 0; m < 8; m++) {                    // the pattern over it that leaves the fewest large areas
      mask(fixed, m); format(set, m);
      long p = penalty();
      if (least < 0 || p < least) { least = p; best = m; }
      mask(fixed, m);
    }
    mask(fixed, best);
    format(set, best);
    return true;
  }

private:
  static int far(int y, int x) { y = y < 0 ? -y : y; x = x < 0 ? -x : x; return y > x ? y : x; }
  static uint8_t mul(uint8_t a, uint8_t b) {
    int r = 0;
    for (int i = 7; i >= 0; i--) { r = r << 1 ^ (r >> 7) * 0x11D; r ^= (b >> i & 1) * a; }
    return r;
  }
  static void check(uint8_t* cw) {                   // Reed-Solomon
    uint8_t div[CHECK_BYTES] = {0}, root = 1, *rem = cw + DATA;
    div[CHECK_BYTES - 1] = 1;
    for (int i = 0; i < CHECK_BYTES; i++) {
      for (int j = 0; j < CHECK_BYTES; j++) { div[j] = mul(div[j], root); if (j + 1 < CHECK_BYTES) div[j] ^= div[j + 1]; }
      root = mul(root, 2);
    }
    for (int i = 0; i < DATA; i++) {
      uint8_t f = cw[i] ^ rem[0];
      memmove(rem, rem + 1, CHECK_BYTES - 1);
      rem[CHECK_BYTES - 1] = 0;
      for (int j = 0; j < CHECK_BYTES; j++) rem[j] ^= mul(div[j], f);
    }
  }
  template <class F> static void format(F& set, int m) {   // level M is 00
    int rem = m;
    for (int i = 0; i < 10; i++) rem = rem << 1 ^ (rem >> 9) * 0x537;
    int f = (m << 10 | rem) ^ 0x5412;
    auto b = [&](int i) { return (f >> i & 1) != 0; };
    for (int i = 0; i <= 5; i++) set(i, 8, b(i));
    set(7, 8, b(6)); set(8, 8, b(7)); set(8, 7, b(8));
    for (int i = 9; i < 15; i++) set(8, 14 - i, b(i));
    for (int i = 0; i < 8; i++) set(8, N - 1 - i, b(i));
    for (int i = 8; i < 15; i++) set(N - 15 + i, 8, b(i));
    set(N - 8, 8, true);
  }
  void mask(const uint8_t fixed[N][N], int m) {
    for (int r = 0; r < N; r++)
      for (int c = 0; c < N; c++) {
        bool on = false;
        switch (m) {
          case 0: on = (r + c) % 2 == 0; break;
          case 1: on = r % 2 == 0; break;
          case 2: on = c % 3 == 0; break;
          case 3: on = (r + c) % 3 == 0; break;
          case 4: on = (r / 2 + c / 3) % 2 == 0; break;
          case 5: on = r * c % 2 + r * c % 3 == 0; break;
          case 6: on = (r * c % 2 + r * c % 3) % 2 == 0; break;
          case 7: on = ((r + c) % 2 + r * c % 3) % 2 == 0; break;
        }
        if (on && !fixed[r][c]) dark[r][c] ^= 1;
      }
  }
  long penalty() const {
    long p = 0;
    for (int way = 0; way < 2; way++)
      for (int a = 0; a < N; a++) {
        int run = 0, last = -1;
        for (int b = 0; b < N; b++) {
          int v = way ? dark[b][a] : dark[a][b];
          run = v == last ? run + 1 : 1;
          last = v;
          if (run == 5) p += 3; else if (run > 5) p++;
        }
      }
    for (int r = 0; r + 1 < N; r++)
      for (int c = 0; c + 1 < N; c++)
        if (dark[r][c] == dark[r][c + 1] && dark[r][c] == dark[r + 1][c] && dark[r][c] == dark[r + 1][c + 1]) p += 3;
    return p;
  }
};

}  // namespace qr
