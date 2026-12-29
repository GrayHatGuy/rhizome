// Which filament a print used, and running totals per type and colour. Portable, tested in test/host.
#pragma once
#include <ArduinoJson.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "reel_words.h"

namespace fil {

// ArduinoJson keeps only the address of a const char array, as if it were a fixed text. Everything that goes into a JSON
// document from a const object must be copied like this.
inline std::string copy(const char* s) { return s; }

struct Spool {
  char type[20] = "", color[7] = "";                 // "PLA", "9B9EA0"; empty = not known
  bool operator==(const Spool& o) const { return !strcmp(type, o.type) && !strcmp(color, o.color); }
};

// Keeps only what is safe in the log and on the page. False if there is no usable type.
inline bool set(Spool& s, const char* type, const char* color) {
  s = Spool();
  size_t n = 0;
  for (; type && *type && n < sizeof(s.type) - 1; type++)
    if (isalnum((unsigned char)*type) || strchr(" -+._", *type)) s.type[n++] = *type;
  while (n && s.type[n - 1] == ' ') n--;
  s.type[n] = 0;
  if (!n) return false;
  if (color && *color == '#') color++;
  if (!color || strlen(color) < 6) return true;
  for (int i = 0; i < 6; i++) if (!isxdigit((unsigned char)color[i])) return true;
  for (int i = 0; i < 6; i++) s.color[i] = toupper((unsigned char)color[i]);
  return true;
}

// The spool the printer is printing from. False if it doesn't say.
inline bool active(JsonVariantConst p, Spool& s) {
  s = Spool();
  JsonArrayConst units = p["ams"]["ams"].as<JsonArrayConst>();
  int now = p["ams"]["tray_now"].isNull() ? 255 : p["ams"]["tray_now"].as<int>();
  JsonVariantConst t;
  if (now == 254 || units.size() == 0) t = p["vt_tray"];
  else if (now < 254) {
    int unit = now >= 128 ? now : now / 4, slot = now >= 128 ? 0 : now % 4;     // an AMS HT has one slot, id 128 and up
    for (JsonVariantConst u : units)
      if (u["id"].as<int>() == unit)
        for (JsonVariantConst x : u["tray"].as<JsonArrayConst>()) if (x["id"].as<int>() == slot) t = x;
  }
  return !t.isNull() && set(s, t["tray_type"] | "", t["tray_color"] | "");
}

// "PLA Translucent", "PLA+" and "PLA" are the same material, "PLA-CF" isn't: the printer knows only that much for certain.
inline bool sameMaterial(const Spool& a, const Spool& b) {
  const size_t n = strcspn(a.type, " +"), m = strcspn(b.type, " +");
  return n && n == m && !strncasecmp(a.type, b.type, n);
}

// What one print used, by the time spent printing from each spool.
struct Mix {
  static const int MAX = 6;
  Spool spool[MAX];
  uint32_t ms[MAX] = {0};
  int n = 0;
  void add(const Spool& s, uint32_t dt) {
    if (!s.type[0]) return;
    int i = 0;
    while (i < n && !(spool[i] == s)) i++;
    if (i == MAX) i = MAX - 1;
    else if (i == n) { spool[i] = s; ms[i] = 0; n++; }
    ms[i] += dt;
  }
  float share(int i) const {
    double t = 0;
    for (int k = 0; k < n; k++) t += ms[k];
    return t > 0 ? ms[i] / t : 1.0f / n;
  }
  void save(JsonArray a) const {
    for (int i = 0; i < n; i++) { JsonArray x = a.add<JsonArray>(); x.add(copy(spool[i].type)); x.add(copy(spool[i].color)); x.add(ms[i]); }
  }
  void load(JsonVariantConst a) {
    n = 0;
    for (JsonVariantConst x : a.as<JsonArrayConst>()) { Spool s; if (set(s, x[0] | "", x[1] | "")) add(s, x[2].as<uint32_t>()); }
  }
};

// One decimal, rounded the way the log does it, so the dashboard and the log never differ.
inline double oneDecimal(double g) {
  char b[32];
  snprintf(b, sizeof(b), "%.1f", g);
  return atof(b);
}

// A stopped print is counted by its progress, and as nothing if it never got to its first layer:
// the printer already reports a few percent while it heats and levels.
inline double usedGrams(double grams, bool finished, int progress, bool printed) {
  if (!(grams > 0) || (!finished && !printed)) return 0;
  return finished ? grams : grams * (progress < 0 ? 0 : progress > 100 ? 100 : progress) / 100.0;
}

inline std::vector<std::string> cells(const std::string& line) {
  std::vector<std::string> o(1);
  bool q = false;
  for (size_t i = 0; i < line.size(); i++) {
    char c = line[i];
    if (c == '\r' || c == '\n') continue;
    if (q) {
      if (c != '"') o.back() += c;
      else if (i + 1 < line.size() && line[i + 1] == '"') { o.back() += '"'; i++; }
      else q = false;
    } else if (c == '"') q = true;
    else if (c == ',') o.emplace_back();
    else o.back() += c;
  }
  return o;
}
inline std::vector<std::string> split(const std::string& s) {        // "PLA;PETG"
  std::vector<std::string> o(1);
  for (char c : s) if (c == ';') o.emplace_back(); else o.back() += c;
  return o;
}

// Without a letter that was cut in half at the end (names are kept to 127 bytes, and to 63 before 1.5.5).
inline std::string whole(std::string s) {
  size_t i = s.size(), back = 0;
  while (i && back < 4 && ((unsigned char)s[i - 1] & 0xC0) == 0x80) { i--; back++; }
  if (!i) return s;
  unsigned char c = s[i - 1];
  size_t need = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
  if (need > back) s.resize(i - 1);
  return s;
}
// A browser sends the cut-off letter in an old row back as U+FFFD.
inline bool sameName(const std::string& log, std::string page) {
  if (log == page) return true;
  while (page.size() >= 3 && !page.compare(page.size() - 3, 3, "\xEF\xBF\xBD")) page.resize(page.size() - 3);
  return whole(log) == page;
}

struct Used { Spool spool; double grams; };
struct Total { Spool spool; double grams = 0; int prints = 0; char since[11] = ""; };

inline int column(const std::vector<std::string>& head, const char* k) {
  for (size_t i = 0; i < head.size(); i++) if (head[i] == k) return i;
  return -1;
}
inline std::string cell(const std::vector<std::string>& head, const std::vector<std::string>& row, const char* k) {
  int i = column(head, k);
  return i >= 0 && i < (int)row.size() ? row[i] : "";
}

// The filaments of one row of jobs.csv. Rows from before 1.3.0 have a weight but no filament.
inline std::vector<Used> readRow(const std::vector<std::string>& head, const std::vector<std::string>& row) {
  double g = usedGrams(atof(cell(head, row, "filament_g").c_str()), cell(head, row, "result") == "finished", atoi(cell(head, row, "progress").c_str()),
                        cell(head, row, "printing_s") != "0");
  if (g > 100000) g = 0;
  std::vector<std::string> ty = split(cell(head, row, "filament_type")), co = split(cell(head, row, "filament_color")), us = split(cell(head, row, "filament_used_g"));
  std::vector<Used> o;
  for (size_t i = 0; i < ty.size(); i++) {
    Used u;
    set(u.spool, ty[i].c_str(), i < co.size() ? co[i].c_str() : "");
    u.grams = ty.size() == 1 ? g : i < us.size() ? atof(us[i].c_str()) : 0;
    o.push_back(u);
  }
  return o;
}

// The same line with other filaments in its last three columns; the rest stays as it was, letter by letter.
inline std::string writeRow(const std::string& line, int typeColumn, const std::vector<Used>& used) {
  std::vector<Used> l;                               // the same filament twice becomes one
  for (const Used& u : used) {
    size_t i = 0;
    while (i < l.size() && !(l[i].spool == u.spool)) i++;
    if (i < l.size()) l[i].grams += u.grams; else l.push_back(u);
  }
  size_t end = line.size();
  while (end && (line[end - 1] == '\n' || line[end - 1] == '\r')) end--;
  int commas = 0;
  bool q = false;
  size_t at = 0;
  for (; at < end && commas < typeColumn; at++) {
    if (line[at] == '"') q = !q;
    else if (line[at] == ',' && !q) commas++;
  }
  std::string o = line.substr(0, at);
  for (; commas < typeColumn; commas++) o += ',';
  std::string ty, co, us;
  for (size_t i = 0; i < l.size(); i++) {
    char b[24];
    if (i) { ty += ';'; co += ';'; us += ';'; }
    ty += l[i].spool.type;
    if (l[i].spool.color[0]) co += std::string("#") + l[i].spool.color;
    snprintf(b, sizeof(b), "%.1f", l[i].grams);
    if (l[i].grams > 0) us += b;
  }
  if (!ty.empty()) o += '"' + std::string(strchr("+-", ty[0]) ? "'" : "") + ty + '"';
  return o + "," + co + "," + us + "\r\n";
}

// A correction to the log.
struct Edit {
  Spool from, to;
  std::string end, name;                             // one print; both empty = every print the counter of "from" covers
  bool whole = false;                                // with both empty: every print in the log, also from before a reset
  bool link = false;                                 // with both empty: also from now on, see Totals::Link
};

// Counters are always added up from jobs.csv. Only where each one starts is kept: the row at its last reset, and,
// if someone entered it, how much was on the spool at that moment.
struct Totals {
  static const size_t MAX = 24, MAX_RESETS = 40, MAX_LINKS = 40;
  static constexpr double MAX_START = 20000, FULL = 1000;
  struct Reset { Spool spool; uint32_t row; };
  std::vector<Total> list, whole;                    // since each reset, and the whole log
  std::vector<Reset> resets;
  // grams: on the spool when its counter started. size: what a full one holds, which the percentage is of.
  struct Stock { Spool spool; double grams, size; };
  std::vector<Stock> stock;
  // The printer knows a filament only as a type and a colour from a short list. Someone tells the hub once what it really
  // is: "from" is what the printer reports, "to" what is logged and counted. The reported one never shows up again.
  struct Link { Spool from, to; };
  std::vector<Link> links;
  struct Reel { Spool spool; uint32_t n; };          // the reel each counter is for: its number on this hub, shown as a word
  std::vector<Reel> reels;
  // A reel that was taken off keeps its count and waits on the shelf. Its use is still added up from the log: the rows from its
  // times on the printer. "on": it is back, and these are only its earlier times; the counter of its filament has the rest.
  struct Span { uint32_t after, to; };               // the rows after the first number, up to the second
  struct Kept { Spool spool; uint32_t n = 0; double grams = 0, size = 0; bool on = false; std::vector<Span> spans; Total sum; };
  std::vector<Kept> kept;
  // With one spool holder and no AMS, the reel someone put on stays on until someone says otherwise. The color the printer reports doesn't
  // tell: Bambu Studio sends its own with a print (seen on 2026-12-28). Only another material does.
  Spool onReel;
  bool single = false;                               // no AMS is reported. Set by the caller, not saved
  uint32_t lastReel = 0, seed = 0;                   // seed: picks the words, see reelWord()
  uint32_t all = 0, rows = 0;                        // all: row at the last reset of everything

  uint32_t start(const Spool& s) const {
    for (const Reset& r : resets) if (r.spool == s && r.row > all) return r.row;
    return all;
  }
  static Total* find(std::vector<Total>& l, const Spool& s) { for (Total& t : l) if (t.spool == s) return &t; return nullptr; }
  Total* find(const Spool& s) { return find(list, s); }
  static void add(std::vector<Total>& l, const Spool& s, double g, int prints, const char* day) {
    Total* t = find(l, s);
    if (!t && l.size() >= MAX && s.type[0]) return add(l, Spool(), g, prints, day);
    if (!t) { l.emplace_back(); t = &l.back(); t->spool = s; }
    t->grams += g;
    t->prints += prints;
    if (day[0] && (!t->since[0] || strncmp(day, t->since, 10) < 0)) snprintf(t->since, sizeof(t->since), "%.10s", day);
  }
  // Rows are numbered from 1. Call for every row, in order, after begin().
  void begin() { list.clear(); whole.clear(); for (Kept& k : kept) k.sum = Total(); }
  static bool within(const Kept& k, uint32_t n) { for (const Span& p : k.spans) if (n > p.after && n <= p.to) return true; return false; }
  static void addTo(Total& t, double g, int prints, const char* day) {
    t.grams += g;
    t.prints += prints;
    if (day[0] && (!t.since[0] || strncmp(day, t.since, 10) < 0)) snprintf(t.since, sizeof(t.since), "%.10s", day);
  }
  Kept* keptReel(uint32_t n) { for (Kept& k : kept) if (k.n == n) return &k; return nullptr; }
  const Kept* earlier(const Spool& s) const { for (const Kept& k : kept) if (k.on && k.spool == s) return &k; return nullptr; }
  void addRow(uint32_t n, const std::vector<std::string>& head, const std::vector<std::string>& row) {
    std::string end = cell(head, row, "end");
    for (const Used& u : readRow(head, row)) {
      if (!(u.grams > 0)) continue;
      add(whole, u.spool, u.grams, 1, end.c_str());
      if (n > start(u.spool)) add(list, u.spool, u.grams, 1, end.c_str());
      else for (Kept& k : kept) if (k.spool == u.spool && within(k, n)) { addTo(k.sum, u.grams, 1, end.c_str()); break; }
    }
  }
  bool finish(uint32_t n) {                          // true if there is something new to save
    bool cleared = n < rows;                         // the log was deleted or replaced: old starting points mean nothing
    if (cleared) { resets.clear(); stock.clear(); kept.clear(); all = 0; }
    bool changed = n != rows;
    rows = n;
    return changed;
  }
  // What was on the spool when its counter started, in grams. 0 = not known.
  double startGrams(const Spool& s) const {
    for (const Stock& x : stock) if (x.spool == s) return x.grams;
    return 0;
  }
  double sizeGrams(const Spool& s) const {
    for (const Stock& x : stock) if (x.spool == s) return x.size;
    return 0;
  }
  bool setStart(const Spool& s, double g, double size = 0) {   // g 0 = forget it; size 0 = as it was, or 1 kg
    if (!(g >= 0 && g <= MAX_START) || !(size >= 0 && size <= MAX_START) || (g > 0 && !s.type[0])) return false;
    size_t i = 0;
    while (i < stock.size() && !(stock[i].spool == s)) i++;
    if (!(g > 0)) { if (i < stock.size()) stock.erase(stock.begin() + i); return true; }
    if (i == stock.size()) {
      if (i >= MAX) return false;
      stock.push_back(Stock{s, g, FULL});
    }
    stock[i].grams = oneDecimal(g);
    if (size > 0) stock[i].size = oneDecimal(size);
    if (stock[i].size < stock[i].grams) stock[i].size = stock[i].grams;   // more than full can't be
    return true;
  }
  bool stays(const Spool& s) const { return single && s.type[0] && reel(onReel) && sameMaterial(s, onReel); }
  void putOn(const Spool& s) { if (single) onReel = reel(s) ? s : Spool(); }
  Spool real(const Spool& s) const {
    if (stays(s)) return onReel;
    for (const Link& l : links) if (l.from == s) return l.to;
    return s;
  }
  Mix real(const Mix& m) const {
    Mix o;
    for (int i = 0; i < m.n; i++) o.add(real(m.spool[i]), m.ms[i]);
    return o;
  }
  void unlink(const Spool& from) {
    for (size_t i = 0; i < links.size(); i++) if (links[i].from == from) { links.erase(links.begin() + i); return; }
  }
  void link(const Spool& from, const Spool& to) {
    if (!from.type[0] || !to.type[0]) return;
    unlink(from);
    if (from == to) return;
    if (links.size() >= MAX_LINKS) links.erase(links.begin());
    links.push_back(Link{from, to});
  }
  // A counter got its right name, and the next prints should follow. If it already was a name, whatever led to it leads to
  // the new one. Otherwise it is what the printer reports.
  void relink(const Spool& from, const Spool& to) {
    bool named = false, back = false;                // back: a correction was undone
    for (Link& l : links) if (l.to == from) { l.to = to; named = true; }
    for (size_t i = links.size(); i--;) if (links[i].from == links[i].to) { links.erase(links.begin() + i); back = true; }
    // A plain type such as "PLA" can be both: a name someone chose, and what the printer says next time (2026-12-29).
    if (!named || (!back && !strchr(from.type, ' ') && real(from) == from)) link(from, to);
  }
  uint32_t reel(const Spool& s) const {
    for (const Reel& r : reels) if (r.spool == s) return r.n;
    return 0;
  }
  void setReel(const Spool& s, uint32_t n) {         // 0 = none
    for (size_t i = 0; i < reels.size(); i++) if (reels[i].spool == s) { reels.erase(reels.begin() + i); break; }
    if (!n) return;
    if (reels.size() >= MAX_RESETS) reels.erase(reels.begin());
    reels.push_back(Reel{s, n});
  }
  // A new reel: what the printer reports is this filament from now on, its counter starts at zero with this much on it, and it
  // gets a number. All of it or nothing. Returns the number, 0 = not possible.
  // keep: the reel of this filament that was in use goes on the shelf, otherwise it is gone.
  uint32_t newReel(const Spool& reported, const Spool& s, double g, double size, bool keep = false) {
    if (!s.type[0]) return 0;
    Totals t = *this;
    if (keep && t.inUse(s) && !t.shelve(s)) return 0;
    t.forgetReel(t.reel(s));
    t.link(reported, s);
    t.setStart(s, 0);
    if (!t.setStart(s, g, size)) return 0;
    t.setRow(s, rows);
    for (size_t i = 0; i < t.list.size(); i++) if (t.list[i].spool == s) { t.list.erase(t.list.begin() + i); break; }
    t.setReel(s, ++t.lastReel);
    t.putOn(s);
    *this = t;
    return lastReel;
  }
  bool inUse(const Spool& s) const {
    if (reel(s) || startGrams(s) > 0) return true;
    for (const Total& t : list) if (t.spool == s) return true;
    return false;
  }
  void forgetReel(uint32_t n) {
    for (size_t i = 0; n && i < kept.size(); i++) if (kept[i].n == n) { kept.erase(kept.begin() + i); return; }
  }
  // The reel in use goes on the shelf, with what it has used. False if there is none, or no room.
  bool shelve(const Spool& s) {
    if (!s.type[0] || !inUse(s)) return false;
    uint32_t n = reel(s);
    Kept* k = n ? keptReel(n) : nullptr;
    if (!k) {
      if (kept.size() >= MAX) return false;
      if (!n) n = ++lastReel;                        // a counter from before there were words
      kept.emplace_back();
      k = &kept.back();
      k->spool = s;
      k->n = n;
    }
    k->grams = startGrams(s);
    k->size = sizeGrams(s);
    k->on = false;
    if (rows > start(s)) k->spans.push_back(Span{start(s), rows});
    if (const Total* t = find(s)) addTo(k->sum, t->grams, t->prints, t->since);
    clearCounter(s);
    setReel(s, 0);
    return true;
  }
  void clearCounter(const Spool& s) {
    setStart(s, 0);
    setRow(s, rows);
    for (size_t i = 0; i < list.size(); i++) if (list[i].spool == s) { list.erase(list.begin() + i); break; }
  }
  // This reel is on the printer now, which reports it as "reported". Another one of the same filament goes on the shelf.
  // A reel that is in use: picking it only says what the printer's report means, so it can be done during a print too.
  bool reelInUse(uint32_t n) const {
    for (const Reel& r : reels) if (n && r.n == n) return true;
    return false;
  }
  bool pick(const Spool& reported, uint32_t n) {
    if (!n || !reported.type[0]) return false;
    for (const Reel& r : reels) if (r.n == n) { const Spool s = r.spool; link(reported, s); putOn(s); return true; }
    if (!keptReel(n)) return false;
    Totals t = *this;
    const Spool s = t.keptReel(n)->spool;
    if (t.inUse(s) && !t.shelve(s)) return false;
    Kept* k = t.keptReel(n);
    k->on = true;
    t.clearCounter(s);
    if (k->grams > 0) t.setStart(s, k->grams, k->size);
    t.setReel(s, n);
    t.link(reported, s);
    t.putOn(s);
    *this = t;
    return true;
  }
  bool removeReel(uint32_t n) {                      // empty or given away. Its prints stay in the log
    Kept* k = keptReel(n);
    if (!k || k->on) return false;
    forgetReel(n);
    return true;
  }
  void moveStart(const Spool& from, const Spool& to, bool every = false) {   // the counter was corrected to another filament; every: the whole log
    for (size_t i = 0; i < kept.size(); i++) {
      if (!(kept[i].spool == from) || !(every || kept[i].on)) continue;
      if (kept[i].on && reel(to)) {                  // two counters become one: that reel gets the earlier times as well
        if (Kept* k = keptReel(reel(to))) k->spans.insert(k->spans.end(), kept[i].spans.begin(), kept[i].spans.end());
        else { Kept c = kept[i]; c.n = reel(to); c.spool = to; kept[i] = c; continue; }
        kept.erase(kept.begin() + i--);
      } else kept[i].spool = to;
    }
    if (onReel == from) onReel = to;
    if (uint32_t n = reel(from)) { setReel(from, 0); if (!reel(to)) setReel(to, n); }
    double g = startGrams(from), size = sizeGrams(from);
    setStart(from, 0);
    if (g > 0 && !(startGrams(to) > 0) && setStart(to, g, size)) setRow(to, start(from));
  }
  void setRow(const Spool& s, uint32_t row) {        // its counter starts after this row
    size_t i = 0;
    while (i < resets.size() && !(resets[i].spool == s)) i++;
    if (i == resets.size()) {
      if (i >= MAX_RESETS) { resets.erase(resets.begin()); i--; }
      resets.push_back(Reset{s, row});
    }
    resets[i].row = row;
  }
  // The counters since each reset, with the spools that have a start weight but no print yet.
  std::vector<Total> shown() const {
    std::vector<Total> l = list;
    for (const Stock& x : stock) if (!find(l, x.spool)) { l.emplace_back(); l.back().spool = x.spool; }
    for (const Kept& k : kept) if (k.on && !find(l, k.spool)) { l.emplace_back(); l.back().spool = k.spool; }
    return l;
  }
  bool reset(const Spool& s) {                       // also forgets the start weight: that was the old spool
    if (!find(s) && !(startGrams(s) > 0) && !earlier(s)) return false;
    forgetReel(reel(s));
    setStart(s, 0);
    setRow(s, rows);
    if (s.type[0]) setReel(s, ++lastReel);
    for (size_t i = 0; i < list.size(); i++) if (list[i].spool == s) { list.erase(list.begin() + i); break; }
    return true;
  }
  void resetAll() { resets.clear(); stock.clear(); list.clear(); reels.clear(); kept.clear(); all = rows; }

  // The corrected line, or an empty string if the edit is not about this row.
  std::string apply(const Edit& e, uint32_t n, const std::vector<std::string>& head, const std::string& line) const {
    int tc = column(head, "filament_type");
    if (tc < 0) return "";
    std::vector<std::string> row = cells(line);
    bool one = !e.end.empty() || !e.name.empty();
    if (one ? cell(head, row, "end") != e.end || !sameName(cell(head, row, "name"), e.name) : !e.whole && n <= start(e.from) && !(earlier(e.from) && within(*earlier(e.from), n))) return "";
    std::vector<Used> u = readRow(head, row);
    bool hit = false;
    for (Used& x : u) if (x.spool == e.from && (one || x.grams > 0)) { x.spool = e.to; hit = true; }
    return hit ? writeRow(line, tc, u) : "";
  }

  // For the page: "filament" since each reset, with what is left, and "filament_total" for the whole log.
  void status(JsonObject o) const {
    for (bool all : {false, true}) {
      JsonArray a = o[all ? "filament_total" : "filament"].to<JsonArray>();
      std::vector<Total> l = all ? whole : shown();
      for (Total& t : l) {
        if (const Kept* k = all ? nullptr : earlier(t.spool)) addTo(t, k->sum.grams, k->sum.prints, k->sum.since);
        JsonObject x = a.add<JsonObject>();
        x["type"] = copy(t.spool.type);
        x["color"] = copy(t.spool.color);
        x["grams"] = oneDecimal(t.grams);
        x["prints"] = t.prints;
        x["since"] = copy(t.since);
        if (uint32_t n = all ? 0 : reel(t.spool)) { x["reel"] = reelWord(n, seed); x["id"] = n; }
        double start = all ? 0 : startGrams(t.spool);
        if (start > 0) { x["start_g"] = start; x["size_g"] = sizeGrams(t.spool); x["left_g"] = oneDecimal(start > t.grams ? start - t.grams : 0); }
      }
    }
    JsonArray h = o["shelf"].to<JsonArray>();
    for (const Kept& k : kept) {
      if (k.on) continue;
      JsonObject x = h.add<JsonObject>();
      x["id"] = k.n;
      x["reel"] = reelWord(k.n, seed);
      x["type"] = copy(k.spool.type);
      x["color"] = copy(k.spool.color);
      x["grams"] = oneDecimal(k.sum.grams);
      x["prints"] = k.sum.prints;
      x["since"] = copy(k.sum.since);
      if (k.grams > 0) { x["start_g"] = k.grams; x["size_g"] = k.size; x["left_g"] = oneDecimal(k.grams > k.sum.grams ? k.grams - k.sum.grams : 0); }
    }
    saveLinks(o["links"].to<JsonArray>());
    if (single && reel(onReel)) { JsonObject x = o["on"].to<JsonObject>(); x["type"] = copy(onReel.type); x["color"] = copy(onReel.color); x["id"] = reel(onReel); x["reel"] = reelWord(reel(onReel), seed); }
  }
  // [what the printer reports: type, colour, what it is: type, colour]
  void saveLinks(JsonArray a) const {
    for (const Link& l : links) {
      JsonArray x = a.add<JsonArray>();
      x.add(copy(l.from.type)); x.add(copy(l.from.color)); x.add(copy(l.to.type)); x.add(copy(l.to.color));
    }
  }
  void save(JsonDocument& d) const {
    d["v"] = 2;
    d["reel"] = lastReel;
    d["seed"] = seed;
    JsonArray n = d["reels"].to<JsonArray>();
    for (const Reel& r : reels) { JsonArray x = n.add<JsonArray>(); x.add(copy(r.spool.type)); x.add(copy(r.spool.color)); x.add(r.n); }
    saveLinks(d["links"].to<JsonArray>());
    JsonArray on = d["on"].to<JsonArray>();          // from 1.7
    on.add(copy(onReel.type)); on.add(copy(onReel.color));
    JsonArray h = d["kept"].to<JsonArray>();         // from 1.7. An older version ignores it, and drops it when it saves
    for (const Kept& k : kept) {
      JsonArray x = h.add<JsonArray>();
      x.add(copy(k.spool.type)); x.add(copy(k.spool.color)); x.add(k.n); x.add(k.grams); x.add(k.size); x.add(k.on);
      for (const Span& p : k.spans) { x.add(p.after); x.add(p.to); }
    }
    d["rows"] = rows;
    d["all"] = all;
    JsonArray a = d["resets"].to<JsonArray>();
    for (const Reset& r : resets) { JsonArray x = a.add<JsonArray>(); x.add(copy(r.spool.type)); x.add(copy(r.spool.color)); x.add(r.row); }
    JsonArray b = d["stock"].to<JsonArray>();
    for (const Stock& s : stock) { JsonArray x = b.add<JsonArray>(); x.add(copy(s.spool.type)); x.add(copy(s.spool.color)); x.add(s.grams); x.add(s.size); }
  }
  bool load(JsonVariantConst d) {                    // 1.3.0 wrote version 1, with sums: not used, the log has it all
    const bool one = single;
    *this = Totals();
    single = one;
    if (d["v"].as<int>() != 2 || !d["resets"].is<JsonArrayConst>()) return false;
    rows = d["rows"];
    all = d["all"];
    lastReel = d["reel"] | 0u;
    seed = d["seed"] | 0u;                           // these four from 1.6.4
    for (JsonVariantConst x : d["reels"].as<JsonArrayConst>()) { Spool s; if (set(s, x[0] | "", x[1] | "")) setReel(s, x[2] | 0u); }
    for (JsonVariantConst x : d["links"].as<JsonArrayConst>()) { Spool a, b; if (set(a, x[0] | "", x[1] | "") && set(b, x[2] | "", x[3] | "")) link(a, b); }
    if (d["on"].is<JsonArrayConst>()) set(onReel, d["on"][0] | "", d["on"][1] | "");
    else if (reels.size() == 1) onReel = reels[0].spool;   // from before: the only one in use
    for (JsonVariantConst x : d["kept"].as<JsonArrayConst>()) {
      Kept k;
      if (!set(k.spool, x[0] | "", x[1] | "") || !(k.n = x[2] | 0u) || keptReel(k.n) || kept.size() >= MAX) continue;
      k.grams = x[3] | 0.0; k.size = x[4] | 0.0; k.on = x[5] | false;
      if (k.on && reel(k.spool) != k.n) k.on = false;   // only if it really is the one in use
      for (size_t i = 6; i + 1 < x.size(); i += 2) { Span p{x[i] | 0u, x[i + 1] | 0u}; if (p.to > p.after) k.spans.push_back(p); }
      kept.push_back(k);
    }
    for (JsonVariantConst x : d["resets"].as<JsonArrayConst>()) { Reset r; set(r.spool, x[0] | "", x[1] | ""); r.row = x[2]; resets.push_back(r); }
    for (JsonVariantConst x : d["stock"].as<JsonArrayConst>()) { Spool s; if (set(s, x[0] | "", x[1] | "")) setStart(s, x[2] | 0.0, x[3] | 0.0); }   // from 1.4.0, the size from 1.5.3
    return true;
  }
};

}  // namespace fil
