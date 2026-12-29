#include "ftp_head.h"
#include <memory>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tls_link.h"

namespace {
struct Control {
  TlsLink link;
  char buf[256];
  size_t have = 0;

  // One line without its line end. Long lines are cut.
  bool line(char* out, size_t cap) {
    size_t n = 0;
    while (true) {
      char* e = (char*)memchr(buf, '\n', have);
      size_t take = e ? e - buf : have;
      for (size_t i = 0; i < take && n < cap - 1; i++) if (buf[i] != '\r') out[n++] = buf[i];
      size_t used = e ? take + 1 : take;
      memmove(buf, buf + used, have - used);
      have -= used;
      if (e) { out[n] = 0; return true; }
      int r = link.read(buf, sizeof(buf));
      if (r <= 0) return false;
      have = r;
    }
  }
  int reply(char* text, size_t cap) {                // skips the first lines of "230-..." replies
    for (int i = 0; i < 40; i++) {
      if (!line(text, cap)) return -1;
      if (strlen(text) >= 3 && text[0] >= '1' && text[0] <= '5' && (text[3] == ' ' || !text[3])) return atoi(text);
    }
    return -1;
  }
  bool send(const char* verb, const char* arg = nullptr) {
    char s[260];
    int n = arg ? snprintf(s, sizeof(s), "%s %s\r\n", verb, arg) : snprintf(s, sizeof(s), "%s\r\n", verb);
    return n > 0 && n < (int)sizeof(s) && link.write(s, n);
  }
  int cmd(const char* verb, const char* arg, char* text, size_t cap) { return send(verb, arg) ? reply(text, cap) : -1; }
};
}  // namespace

const char* ftpReadHead(const FtpHead& c, uint8_t* buf, size_t cap) {
  static const char* const LOST = "The printer's file server closed the connection";
  uint32_t t0 = c.now();
  std::unique_ptr<Control> ctl(new Control);         // too big for a small task stack
  char t[200];
  if (!ctl->link.connect(c.ip, c.port, 4000)) return "The printer's file server is not reachable";
  if (!ctl->link.startTls(c.pin)) return ctl->link.wrongCert() ? "Printer certificate changed" : LOST;
  if (ctl->reply(t, sizeof(t)) != 220) return LOST;
  int r = ctl->cmd("USER", "bblp", t, sizeof(t));
  if (r == 331) r = ctl->cmd("PASS", c.code, t, sizeof(t));
  if (r != 230) return r == 530 ? "The printer's file server refused the access code" : LOST;
  if (ctl->cmd("PBSZ", "0", t, sizeof(t)) != 200 || ctl->cmd("PROT", "P", t, sizeof(t)) != 200 ||
      ctl->cmd("TYPE", "I", t, sizeof(t)) != 200) return LOST;

  char path[220];
  for (int i = 0; c.path(c.ctx, i, path, sizeof(path)); i++) {
    if (!path[0]) continue;
    if (c.now() - t0 > c.limitMs) return "Reading the print file took too long";
    if (ctl->cmd("PASV", nullptr, t, sizeof(t)) != 227) return LOST;
    int a[6];
    const char* p = strchr(t, '(');
    if (!p || sscanf(p, "(%d,%d,%d,%d,%d,%d)", a, a + 1, a + 2, a + 3, a + 4, a + 5) != 6 ||
        a[4] < 0 || a[4] > 255 || a[5] < 0 || a[5] > 255) return LOST;
    std::unique_ptr<TlsLink> data(new TlsLink);      // always to the printer itself, whatever address it names
    if (!data->connect(c.ip, a[4] * 256 + a[5], 4000)) return LOST;
    r = ctl->cmd("RETR", path, t, sizeof(t));
    if (r >= 500) continue;                          // no such file: try the next place
    if (r != 150 && r != 125) return LOST;
    if (!data->startTls(c.pin)) return data->wrongCert() ? "Printer certificate changed" : LOST;
    size_t have = 0, checked = 0;
    while (have < cap) {
      if (c.now() - t0 > c.limitMs) return "Reading the print file took too long";
      int n = data->read(buf + have, cap - have < 4096 ? cap - have : 4096);
      if (n < 0) return LOST;
      if (n == 0) { c.enough(c.ctx, have, true); return nullptr; }
      have += n;
      if (have - checked >= 16384) { checked = have; if (c.enough(c.ctx, have, false)) return nullptr; }
    }
    c.enough(c.ctx, have, false);
    return nullptr;
  }
  return "The print file was not found on the printer";
}
