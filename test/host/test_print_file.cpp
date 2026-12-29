// With arguments: ip port code pin(hex) job   - reads from a test file server.
#include <arpa/inet.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>
#include <zlib.h>
#include "print_file_core.h"
using namespace pf;
static int ok = 0, bad = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL line " << __LINE__ << ": " #x "\n"; bad++; } else ok++; } while (0)
static size_t inflateRaw(const uint8_t* in, size_t n, uint8_t* out, size_t cap) {
  z_stream z; memset(&z, 0, sizeof(z)); inflateInit2(&z, -15);
  z.next_in = (Bytef*)in; z.avail_in = n; z.next_out = out; z.avail_out = cap;
  inflate(&z, Z_SYNC_FLUSH); size_t g = cap - z.avail_out; inflateEnd(&z); return g;
}
#ifdef WITH_FTP
#include "ftp_head.h"
struct Ctx { std::string job; std::vector<uint8_t> buf; Found f; char work[8192]; size_t have = 0; };
int ftp(char** a) {
  Ctx x; x.job = a[5]; x.buf.resize(192 * 1024);
  uint8_t pin[32]; for (int i = 0; i < 32; i++) pin[i] = strtoul(std::string(a[4] + 2 * i, 2).c_str(), nullptr, 16);
  FtpHead h = {a[1], (uint16_t)atoi(a[2]), a[3], pin, []() -> uint32_t { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }, 15000,
    [](void* c, int i, char* o, size_t n) { return candidate(i, "", ((Ctx*)c)->job.c_str(), o, n); },
    [](void* c, size_t have, bool whole) { Ctx* x = (Ctx*)c; x->have = have; return scan(x->buf.data(), have, whole, inflateRaw, x->work, sizeof(x->work), x->f); }, &x};
  const char* e = ftpReadHead(h, x.buf.data(), x.buf.size());
  std::cout << (e ? e : "ok") << " | read " << x.have << " | gcode " << x.f.gcode << " g " << x.f.info.grams << " s " << x.f.info.estimateS << " layers " << x.f.info.layers << " png " << x.f.pngLen << "\n";
  return e != nullptr;
}
#endif
int main(int argc, char** argv) {
#ifdef WITH_FTP
  if (argc > 5) return ftp(argv);
#endif
  CHECK(parseTime(" 1h 11m 9s") == 4269); CHECK(parseTime("2d 3h") == 183600); CHECK(parseTime("9s; x") == 9); CHECK(parseTime("") == 0); CHECK(parseTime("12") == 0);
  CHECK(parseSum(" 37.55\n;") == 37.55f); CHECK(parseSum("1.5,2.5, 3") == 7); CHECK(parseSum("x") == 0);
  Info i; CHECK(parseHeader("; HEADER_BLOCK_START\n; model printing time: 1h 5m 10s; total estimated time: 1h 11m 9s\n; total layer number: 272\n; total filament length [mm] : 12389.20\n; total filament weight [g] : 37.55\n", i));
  CHECK(i.estimateS == 4269 && i.layers == 272 && i.grams == 37.55f && i.metres > 12.38f); CHECK(!parseHeader("G28", i = Info()));
  char p[140]; CHECK(candidate(0, "Owl v2.gcode.3mf", "Owl v2", p, sizeof(p)) && !strcmp(p, "/Owl v2.gcode.3mf"));
  CHECK(candidate(0, "/data/Metadata/plate_1.gcode", "Owl", p, sizeof(p)) && !p[0]); CHECK(candidate(1, "", "a\r\nDELE x", p, sizeof(p)) && !p[0]);
  CHECK(candidate(1, "", "../x", p, sizeof(p)) && !p[0]); CHECK(!candidate(5, "", "x", p, sizeof(p)));
  CHECK(plateIn("/data/Metadata/plate_2.gcode") == 2 && plateIn("Metadata/plate_12.gcode") == 12 && plateIn("Owl.gcode.3mf") == -1 && plateIn("") == -1);
  static char work[8192];
  for (int a = 1; a < argc; a++) {                                  // sample files from make_samples.py
    std::ifstream in(argv[a], std::ios::binary); std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Found f; size_t need = 0; bool many = strstr(argv[a], "many"); const size_t PIC = many ? 36000 : 8184;
    for (size_t n = 0; n <= d.size(); n += 997) { std::vector<uint8_t> cut(d.begin(), d.begin() + n); if (scan(cut.data(), n, false, inflateRaw, work, sizeof(work), f)) { need = n; break; } }
    std::cerr << argv[a] << ": enough after " << need << " of " << d.size() << " bytes, png " << f.pngLen << "\n";
    CHECK(need > 0 && need < (many ? HEAD_CAP : 120000)); CHECK(f.info.grams == 37.55f && f.info.estimateS == 4269); CHECK(f.pngLen == PIC && d[f.png + 100] == 0x22);   // the right plate
    CHECK(f.topLen == 6550 && d[f.top + 100] == 0x33);   // and the same plate from above
    if (many) {                                                     // cut before the G-code: which plate it is isn't known, so no picture
      CHECK(!scan(d.data(), 192 * 1024, false, inflateRaw, work, sizeof(work), f) && !f.gcode && !f.pngLen && !f.topLen);
      CHECK(!scan(d.data(), 192 * 1024, false, inflateRaw, work, sizeof(work), f, 2) && f.pngLen == PIC && d[f.png + 100] == 0x33);   // unless the printer named it
    }
    if (strstr(argv[a], "sizes")) CHECK(!scan(d.data(), 20000, false, inflateRaw, work, sizeof(work), f) && f.pngLen == PIC);   // one plate: its picture is right without the G-code
    if (strstr(argv[a], "plate2")) {                                // it has the G-code of plate 2 and pictures of 1 to 3
      CHECK(scan(d.data(), d.size(), true, inflateRaw, work, sizeof(work), f, 2) && f.info.grams == 37.55f && d[f.png + 100] == 0x22);
      CHECK(!scan(d.data(), d.size(), true, inflateRaw, work, sizeof(work), f, 1) && !f.gcode && f.info.grams == 0 && f.pngLen == 8184 && d[f.png + 100] == 0x33);   // no weight is better than another plate's
      CHECK(!scan(d.data(), d.size(), true, inflateRaw, work, sizeof(work), f, 9) && !f.pngLen);
    }
    for (int k = 0; k < 3000; k++) { std::vector<uint8_t> m(d.begin(), d.begin() + std::min<size_t>(d.size(), 60000)); for (int j = 0; j < 30; j++) m[rand() % m.size()] = rand(); scan(m.data(), m.size(), k & 1, inflateRaw, work, sizeof(work), f); }   // damaged input
  }
  std::cout << ok << " passed, " << bad << " failed\n"; return bad != 0;
}
