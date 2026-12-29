// Plate check with drawn pictures, and the firmware file check.
#include <iostream>
#include <random>
#include <string>
#include <vector>
#include "plate_core.h"
#include "update_core.h"
using namespace plate;
static int ok = 0, bad = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL line " << __LINE__ << ": " #x "\n"; bad++; } else ok++; } while (0)
struct Rgb { float r, g, b; };
static std::vector<uint8_t> draw(float h, std::vector<std::vector<float>> parts, Rgb part, Rgb tint = {1, 1, 1}, bool parked = true, Rgb base = {180, 188, 192}) {
  std::mt19937 gen(7); std::normal_distribution<float> noise(0, 3);
  std::vector<uint8_t> v(W * H * 3); Pt q[4]; corners(h, q);
  if (!parked) for (auto& p : q) p.x += 60;
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
    Rgb c = {95, 102, 104};                                                  // tent
    bool in = true;
    for (int e = 0; e < 4; e++) { Pt a = q[e], z = q[(e + 1) % 4]; if ((z.x - a.x) * (y - a.y) - (z.y - a.y) * (x - a.x) < 0) in = false; }
    float by = 105.4f + 13.9f * (h - 0.2f);
    if (!in && x > 112 && y > by - 10) c = base;                              // the printer's base
    if (in) { float s = 0.8f + 0.4f * y / H; c = {165 * s, 158 * s, 128 * s}; }
    for (auto& p : parts) if (x >= p[0] && x < p[0] + p[2] && y >= p[1] && y < p[1] + p[3]) c = part;
    float n = noise(gen); float o[3] = {c.r * tint.r + n, c.g * tint.g + n, c.b * tint.b + n};
    for (int i = 0; i < 3; i++) v[(y * W + x) * 3 + i] = o[i] < 0 ? 0 : o[i] > 255 ? 255 : o[i];
  }
  return v;
}
static Look see(const std::vector<uint8_t>& v) {
  static std::vector<float> b(W * H); static std::vector<uint8_t> m(W * H); static std::vector<uint16_t> s(W * H);
  return look(v.data(), b.data(), m.data(), s.data());
}
int main() {
  const Rgb GREY = {150, 156, 158}, WHITE = {225, 230, 232}, RED = {190, 40, 45}, BLACK = {30, 31, 33}, GOLD = {170, 162, 131};
  for (float h : {-0.1f, 0.2f, 0.85f, 1.3f}) {
    CHECK(see(draw(h, {}, GREY)).see == EMPTY);
    for (Rgb c : {GREY, WHITE, BLACK}) { Look l = see(draw(h, {{60, 92 + 10 * h, 9, 9}}, c)); CHECK(l.see == PRINT); CHECK(fabsf(l.height - h) < 0.2f); }
    for (Rgb t : {Rgb{1.08f, 1, 0.92f}, Rgb{0.95f, 1, 1.05f}, Rgb{0.6f, 0.6f, 0.6f}}) {                    // other light
      CHECK(see(draw(h, {{60, 92 + 10 * h, 9, 9}}, GREY, t)).see != EMPTY); CHECK(see(draw(h, {}, GREY, t)).see != PRINT); }
  }
  CHECK(see(draw(0.2f, {}, GREY, {1, 1, 1}, false)).see == CANT_TELL);                                        // not parked
  CHECK(see(draw(0.2f, {{0, 60, 120, 75}}, GREY)).see == CANT_TELL);                                          // plate taken off
  CHECK(see(std::vector<uint8_t>(W * H * 3, 0)).see == CANT_TELL); CHECK(see(std::vector<uint8_t>(W * H * 3, 255)).see == CANT_TELL);
  { std::mt19937 g(1); std::vector<uint8_t> v(W * H * 3); for (int k = 0; k < 50; k++) { for (auto& x : v) x = g(); CHECK(see(v).see == CANT_TELL); } }

  // A shade between the plate's gold and the base's grey: never "empty".
  for (float f : {0.0f, 0.25f, 0.5f, 0.6f, 0.75f, 1.0f}) {
    Rgb c = {165 + f * 15, 158 + f * 30, 128 + f * 64}; Look l = see(draw(0.85f, {{60, 100, 20, 12}}, c));
    if (f >= 0.6f) CHECK(l.see != EMPTY); if (f == 1) CHECK(l.see == PRINT); if (f == 0) CHECK(l.see == EMPTY);
  }

  // Daylight: the base looks blue, so a part's grey is nearer to the plate's gold than to the base. Seen on 2026-12-28.
  for (float h : {0.2f, 0.85f, 1.1f}) {
    const Rgb DAY = {185, 215, 255};
    CHECK(see(draw(h, {}, GREY, {1, 1, 1}, true, DAY)).see == EMPTY);
    for (Rgb c : {Rgb{250, 252, 250}, Rgb{60, 62, 62}}) { Look l = see(draw(h, {{60, 92 + 10 * h, 9, 9}}, c, {1, 1, 1}, true, DAY)); CHECK(l.see == PRINT && l.largest < 16); }
    // a shadow is darker, and has the plate's own colour: not a print, and not empty
    CHECK(see(draw(h, {{60, 92 + 10 * h, 12, 9}}, {110, 105, 85}, {1, 1, 1}, true, DAY)).see == CANT_TELL);
  }

  Judge j;                                                                                                     // a print it can't see is never cleared
  CHECK(j.judge(EMPTY, false) == Judge::WAIT && j.judge(EMPTY, false) == Judge::WAIT && j.judge(EMPTY, false) == Judge::WAIT);
  CHECK(see(draw(0.2f, {{60, 95, 9, 9}}, GOLD)).see == EMPTY);                                                 // gold filament: this is why
  CHECK(j.judge(PRINT, false) == Judge::WAIT && j.judge(EMPTY, false) == Judge::WAIT && j.judge(EMPTY, false) == Judge::WAIT);      // it looked empty before: a colour the camera can't see
  j.reset(); CHECK(j.judge(PRINT, false) == Judge::WAIT && j.judge(EMPTY, false) == Judge::WAIT && j.judge(EMPTY, false) == Judge::CLEAR);
  j.reset(); j.judge(PRINT, false); j.judge(EMPTY, false); j.judge(CANT_TELL, false); CHECK(j.judge(EMPTY, false) == Judge::WAIT);    // a hand in the picture
  CHECK(j.judge(PRINT, true) == Judge::KEEP && j.judge(EMPTY, true) == Judge::CLEAR && j.judge(CANT_TELL, true) == Judge::CLEAR);
  (void)RED;

  const char MARK[] = "RHIZOME-FW:1.2.0;";
  const char* mine = "xiao_s3";
  auto fw = [&](std::string mark, int chip = 9, size_t n = 200000) { std::string s(n, '\0'); std::mt19937 g(3); for (auto& c : s) c = g(); s[0] = (char)0xE9; s[12] = chip; s[13] = 0; s.replace(90001, mark.size(), mark); return s; };
  auto run = [&](const std::string& s, size_t step, size_t size, std::string* ver = nullptr) -> std::string {
    upd::Check c(MARK, mine); for (size_t i = 0; i < s.size(); i += step) if (!c.feed((const uint8_t*)s.data() + i, std::min(step, s.size() - i))) break;
    if (ver) *ver = c.version; const char* e = c.problem(size); return e ? e : ""; };
  std::string v;
  for (size_t step : {1, 7, 1000, 4096, 90005}) { auto s = fw("RHIZOME-FW:1.3.0-rc1;"); CHECK(run(s, step, s.size(), &v) == "" && v == "1.3.0-rc1"); }
  { auto s = fw("RHIZOME-RHIZOME-FW:2.0.10;"); CHECK(run(s, 4096, s.size(), &v) == "" && v == "2.0.10"); }
  { auto s = fw("hello"); CHECK(run(s, 4096, s.size()).find("isn't Rhizome") != std::string::npos); }
  { auto s = fw(MARK, 0); CHECK(run(s, 4096, s.size()).find("this board") != std::string::npos); }                    // plain ESP32
  { auto s = fw(MARK); s[0] = 'P'; CHECK(run(s, 4096, s.size()).find("this board") != std::string::npos); }
  { auto s = fw(MARK); CHECK(run(s.substr(0, 150000), 4096, s.size()).find("completely") != std::string::npos); CHECK(run("", 1, 0) != ""); }
  { auto s = fw("RHIZOME-FW:1.2.0\"; RHIZOME-FW:aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa;"); run(s, 4096, s.size(), &v); CHECK(v.size() < 16); }
  auto two = [&](const std::string& mark, size_t step) { auto s = fw(mark + std::string(1, '\0')); return run(s, step, s.size(), &v); };
  for (size_t step : {1, 5, 4096}) {
    mine = "xiao_s3";
    CHECK(two("RHIZOME-FW:1.4.0;BOARD:xiao_s3;", step) == "" && v == "1.4.0");
    CHECK(two("RHIZOME-FW:1.4.0;BOARD:s3_4mb;", step).find("another board") != std::string::npos);
    CHECK(two("RHIZOME-FW:1.4.0;BOARD:xiao_s3x;", step).find("another board") != std::string::npos);
    CHECK(two("RHIZOME-FW:1.3.11;", step) == "" && v == "1.3.11");                                          // older: always a XIAO
    CHECK(two("RHIZOME-FW:1.4.0;BOARD:aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa;", step) != "");
    mine = "s3_4mb";
    CHECK(two("RHIZOME-FW:1.4.0;BOARD:s3_4mb;", step) == "");
    CHECK(two("RHIZOME-FW:1.4.0;BOARD:My_Board2;", step).find("another board") != std::string::npos);
    CHECK(two("RHIZOME-FW:1.3.11;", step).find("another board") != std::string::npos);
  }
  // The 80 bytes at the end of a signed file. An older hub reads past them and still finds the version and the board.
  for (size_t step : {1, 79, 80, 81, 4096}) {
    mine = "xiao_s3";
    std::string f = fw("RHIZOME-FW:1.7.0;BOARD:xiao_s3;"), sig(64, 's'), all = f + upd::Tail::text() + sig, body;
    upd::Tail t(all.size());
    for (size_t k = 0; k < all.size(); k += step) { size_t n = std::min(step, all.size() - k); body += all.substr(k, t.feed((const uint8_t*)all.data() + k, n)); }
    CHECK(t.there() && body == f && !memcmp(t.signature(), sig.data(), 64) && run(all, step, all.size(), &v) == "" && v == "1.7.0");
    upd::Tail u(f.size()); for (size_t k = 0; k < f.size(); k += step) u.feed((const uint8_t*)f.data() + k, std::min(step, f.size() - k)); CHECK(!u.there());
    upd::Tail c(all.size()); for (size_t k = 0; k + step < all.size(); k += step) c.feed((const uint8_t*)all.data() + k, step); CHECK(!c.there());    // broke off
  }
  { upd::Tail t(80), z(0); std::string x = std::string(upd::Tail::text()) + std::string(64, 's'); CHECK(t.feed((const uint8_t*)x.data(), 80) == 0 && !t.there() && !z.there()); }
  std::cout << ok << " passed, " << bad << " failed\n"; return bad != 0;
}
