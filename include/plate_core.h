// Is there a print on the parked plate? Works on the printer camera's picture at 1/8 size.
// The plate is gold, most prints are not. How gold a pixel is shows in its blue compared with its
// brightness. Cameras shift colours, so that is judged between two things in the same picture: the
// plate itself and the grey plastic of the printer's base.
// Tested with an A1 mini, its plain and its logo plate, and grey and white filament.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace plate {

static const int W = 210, H = 135;                   // 1680x1080 / 8
enum See { CANT_TELL, EMPTY, PRINT };

struct Look {
  See see = CANT_TELL;
  float fit = 0, height = 0;                         // how well the plate's edges fit; how high the head is parked
  float contrast = 0;                                // between the plate and the printer's base
  int largest = 0, total = 0;                        // marked pixels
  int patch = 0, colored = 0;                        // largest patch much lighter or darker than the plate around it; how much of it has another colour too
};

// How blue every pixel is for its brightness, as a logarithm times 40: a shift in the camera's colours
// adds the same amount everywhere. Gold is negative, grey about 0. out: W * H floats.
inline const float* linear() {
  static float lin[256];
  if (lin[255] == 0)
    for (int i = 0; i < 256; i++) { float v = i / 255.0f; lin[i] = v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f); }
  return lin;
}
inline void blueness(const uint8_t* rgb, float* out) {
  const float* lin = linear();
  for (int i = 0; i < W * H; i++, rgb += 3) {
    float r = lin[rgb[0]], g = lin[rgb[1]], b = lin[rgb[2]];
    out[i] = 40 * logf(((0.019334f * r + 0.119193f * g + 0.950227f * b) / 1.088754f + 0.002f) / (0.212671f * r + 0.715160f * g + 0.072169f * b + 0.002f));
  }
}

struct Pt { float x, y; };

// The parked plate's corners: back left, back right, front right, front left. The camera rides on the
// arm, so the plate sinks in the picture with the height of the print: h = 0 is a flat one, 1 about 4 cm.
inline void corners(float h, Pt q[4]) {
  static const Pt FLAT[4] = {{43.1f, 69.4f}, {106.9f, 70}, {88.4f, 161.6f}, {-10.4f, 113}};
  static const Pt TALL[4] = {{44.75f, 81.5f}, {107.5f, 82.75f}, {95.4f, 175}, {2.5f, 127.75f}};
  for (int i = 0; i < 4; i++) {
    q[i].x = FLAT[i].x + h * (TALL[i].x - FLAT[i].x);
    q[i].y = FLAT[i].y + h * (TALL[i].y - FLAT[i].y);
  }
}

inline bool at(const float* b, float x, float y, float& v) {
  int c = (int)lroundf(x), r = (int)lroundf(y);
  if (c < 0 || c >= W || r < 0 || r >= H) return false;
  v = b[r * W + c];
  return true;
}

// Mean step in blueness across the plate's edges, outside minus inside. good: edges that are clearly there.
inline float fit(const float* b, float h, int& good) {
  Pt q[4], m = {0, 0};
  corners(h, q);
  for (auto& p : q) { m.x += p.x / 4; m.y += p.y / 4; }
  float sum = 0;
  int n = 0;
  good = 0;
  for (int e = 0; e < 4; e++) {
    Pt a = q[e], z = q[(e + 1) % 4];
    float dx = z.x - a.x, dy = z.y - a.y, len = sqrtf(dx * dx + dy * dy), nx = -dy / len, ny = dx / len;
    if (nx * (m.x - a.x) + ny * (m.y - a.y) < 0) { nx = -nx; ny = -ny; }
    float es = 0;
    int en = 0;
    for (int i = 0; i < 36; i++) {
      float s = 0.06f + 0.88f * i / 35, x = a.x + s * dx, y = a.y + s * dy, in, out;
      if (!at(b, x + 2.5f * nx, y + 2.5f * ny, in) || !at(b, x - 2.5f * nx, y - 2.5f * ny, out)) continue;
      float d = out - in;
      es += d > 6 ? 6 : d < -6 ? -6 : d;
      en++;
    }
    sum += es;
    n += en;
    if (en >= 6 && es / en >= 1.6f) good++;
  }
  return n ? sum / n : 0;
}

// Median of the base's grey plastic. false: not even, so something covers it.
inline bool grey(const float* b, float h, float& out) {
  int cy = (int)lroundf(105.4f + 13.9f * (h - 0.2f)), n = 0;
  float v[200];
  for (int y = cy - 3; y <= cy + 3; y += 2)
    for (int x = 125; x < 170; x += 1) if (n < 200 && y >= 0 && y < H) v[n++] = b[y * W + x];
  if (n < 90) return false;
  for (int i = 1; i < n; i++) { float t = v[i]; int j = i; for (; j > 0 && v[j - 1] > t; j--) v[j] = v[j - 1]; v[j] = t; }
  out = v[n / 2];
  return v[n * 9 / 10] - v[n / 10] < 5;
}

// Connected pixels that have this bit in the mask: the largest group and all of them. Clears the bit.
// with: how many of the largest group also have the other bit.
inline void blobs(uint8_t* mask, uint16_t* stack, uint8_t bit, int& largest, int& total, uint8_t other = 0, int* with = nullptr) {
  for (int i = 0; i < W * H; i++) {
    if (!(mask[i] & bit)) continue;
    int n = 0, top = 0, o = 0;
    stack[top++] = i;
    mask[i] &= ~bit;
    while (top) {
      int k = stack[--top], x = k % W, y = k / W;
      n++;
      if (mask[k] & other) o++;
      for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
          int u = x + dx, v = y + dy;
          if (u < 0 || u >= W || v < 0 || v >= H || !(mask[v * W + u] & bit)) continue;
          mask[v * W + u] &= ~bit;
          stack[top++] = v * W + u;
        }
    }
    total += n;
    if (n > largest) { largest = n; if (with) *with = o; }
  }
}

// The bare plate changes slowly from one side to the other: a curved surface through its pixels, that leaves out
// what doesn't belong to it. Pixels with this bit in the mask; value(i): of pixel i.
struct Surface {
  float c[6] = {0, 0, 0, 0, 0, 0};
  static void terms(int i, float t[6]) {
    float x = (i % W - 55) / 50.0f, y = (i / W - 105) / 30.0f;
    t[0] = 1; t[1] = x; t[2] = y; t[3] = x * x; t[4] = x * y; t[5] = y * y;
  }
  float at(int i) const { float t[6], s = 0; terms(i, t); for (int k = 0; k < 6; k++) s += c[k] * t[k]; return s; }
  template <class V> bool fit(const uint8_t* mask, uint8_t bit, V value) {
    float spread = 1e6f;                             // the first round counts every pixel the same
    for (int round = 0; round < 10; round++) {
      float a[6][7] = {{0}};
      for (int y = 0; y < H; y += 2)
        for (int x = 0; x < W; x += 2) {
          int i = y * W + x;
          if (!(mask[i] & bit)) continue;
          float t[6], v = value(i), r = (v - at(i)) / (2 * spread), w = round ? 1 / (1 + r * r) : 1;
          w *= w;
          terms(i, t);
          for (int j = 0; j < 6; j++) { for (int k = 0; k < 6; k++) a[j][k] += w * t[j] * t[k]; a[j][6] += w * t[j] * v; }
        }
      for (int p = 0; p < 6; p++) {                  // solve
        int best = p;
        for (int j = p + 1; j < 6; j++) if (fabsf(a[j][p]) > fabsf(a[best][p])) best = j;
        if (fabsf(a[best][p]) < 1e-3f) return false;
        for (int k = 0; k < 7; k++) { float t = a[p][k]; a[p][k] = a[best][k]; a[best][k] = t; }
        for (int j = 0; j < 6; j++) if (j != p) { float f = a[j][p] / a[p][p]; for (int k = p; k < 7; k++) a[j][k] -= f * a[p][k]; }
      }
      for (int k = 0; k < 6; k++) c[k] = a[k][6] / a[k][k];
      int hist[200] = {0}, n = 0, k = 0;             // middle of the distances to it, in steps of 0.1
      for (int y = 0; y < H; y += 2)
        for (int x = 0; x < W; x += 2) {
          int i = y * W + x;
          if (!(mask[i] & bit)) continue;
          float d = fabsf(value(i) - at(i)) * 10;
          hist[d < 199 ? (int)d : 199]++;
          n++;
        }
      for (int s = 0; k < 199 && (s += hist[k]) * 2 < n; k++) {}
      spread = (k + 1) * 0.148f;
      if (spread < 0.3f) spread = 0.3f;
    }
    return true;
  }
};

// b, mask and stack: room for W * H values each.
inline Look look(const uint8_t* rgb, float* b, uint8_t* mask, uint16_t* stack) {
  Look l;
  blueness(rgb, b);
  int good = 0;
  for (float h = -0.6f; h <= 2.0f; h += 0.05f) {
    int g;
    float s = fit(b, h, g);
    if (s > l.fit) { l.fit = s; l.height = h; good = g; }
  }
  if (l.fit < 3.2f || good < 3) return l;            // not parked, plate taken off, or something in the way
  // The printer's base, right of the plate, sinks with it.
  float base = 0;
  if (!grey(b, l.height, base)) return l;
  Pt q[4], m = {0, 0};
  corners(l.height, q);
  for (auto& p : q) { m.x += p.x / 4; m.y += p.y / 4; }
  float nx[4], ny[4], c0[4];
  for (int e = 0; e < 4; e++) {
    Pt a = q[e], z = q[(e + 1) % 4];
    float dx = z.x - a.x, dy = z.y - a.y, len = sqrtf(dx * dx + dy * dy);
    nx[e] = -dy / len; ny[e] = dx / len;
    if (nx[e] * (m.x - a.x) + ny[e] * (m.y - a.y) < 0) { nx[e] = -nx[e]; ny[e] = -ny[e]; }
    c0[e] = nx[e] * a.x + ny[e] * a.y + 2.5f;
  }
  // The plate, without its outer 2 pixels, and its colour: the most golden quarter of it.
  int area = 0, hist[128] = {0};
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      bool in = true;
      for (int e = 0; e < 4 && in; e++) in = nx[e] * x + ny[e] * y >= c0[e];
      bool inner = in;                               // one more pixel off the edge, that is lighter or darker by itself
      for (int e = 0; e < 4 && inner; e++) inner = nx[e] * x + ny[e] * y >= c0[e] + 1;
      mask[y * W + x] = in ? inner ? 1 | 8 : 1 : 0;
      if (!in) continue;
      area++;
      int k = (int)((b[y * W + x] - base) * 2) + 112;  // half units, -56 to +8
      hist[k < 0 ? 0 : k > 127 ? 127 : k]++;
    }
  int k = 0;
  for (int n = 0; k < 127 && (n += hist[k]) * 4 < area; k++) {}
  float gold = base + (k - 112) / 2.0f;
  l.contrast = base - gold;
  if (area < 1500 || l.contrast < 8) return l;       // no gold to be seen: another plate, or bad light
  // Marked: clearly not the plate's gold (bit 2). Doubtful: about half way (bit 4). A part that big isn't a print for
  // sure, but the plate isn't called empty with it. In mixed light a grey part can land there.
  float limit = 0.57f * base + 0.43f * gold, doubt = 0.5f * base + 0.5f * gold;
  // Lighter (16) or darker (16) than the plate around it, by about half, and of another colour (32). The base can't be
  // trusted for this: in daylight it looks blue, and a white part then seems as golden as the plate.
  const float* lin = linear();
  auto light = [&](int i) { const uint8_t* p = rgb + 3 * i; return 40 * logf(0.212671f * lin[p[0]] + 0.715160f * lin[p[1]] + 0.072169f * lin[p[2]] + 0.002f); };
  Surface sl, sb;
  if (!sl.fit(mask, 8, light) || !sb.fit(mask, 8, [&](int i) { return b[i]; })) return l;
  for (int i = 0; i < W * H; i++) {
    uint8_t m = 0;
    if (mask[i] & 1) m = (b[i] > limit ? 2 : 0) | (b[i] > doubt ? 4 : 0);
    if (mask[i] & 8) { float d = light(i) - sl.at(i); m |= (d > 15 || d < -20 ? 16 : 0) | (b[i] - sb.at(i) > 2 ? 32 : 0); }
    mask[i] = m;
  }
  int doubtful = 0, ignored = 0;
  blobs(mask, stack, 2, l.largest, l.total);
  blobs(mask, stack, 4, doubtful, ignored);
  blobs(mask, stack, 16, l.patch, ignored, 32, &l.colored);
  // A patch of the plate's own colour may be a shadow: that is "can't tell".
  if (l.largest >= 16 || (l.patch >= 40 && l.colored >= 12)) l.see = PRINT;
  else if (l.largest <= 4 && l.total <= 8 && doubtful < 12 && l.patch < 25) l.see = EMPTY;
  return l;
}

// What to do with a look. CLEAR without anyone asking only ends the reminder: that the plate is clean is for a person
// to say. Even for that the camera must have seen this print there first. Not if it already looked empty before: then
// there is something the camera can't see, and what it saw later may have been a tool or a hand.
struct Judge {
  enum Act { WAIT, CLEAR, KEEP };
  bool seen = false, blind = false;                  // blind: it looked empty while the print was still there
  int empties = 0;
  void reset() { seen = blind = false; empties = 0; }
  void note(See s) { if (s == PRINT) { seen = !blind; empties = 0; } else if (s == EMPTY && !seen) blind = true; }
  Act judge(See s, bool asked) {                     // asked: someone just said the plate is clean
    note(s);
    if (s == PRINT) return asked ? KEEP : WAIT;
    if (asked) return CLEAR;
    if (s == CANT_TELL) { empties = 0; return WAIT; }
    return seen && ++empties >= 2 ? CLEAR : WAIT;
  }
};

}  // namespace plate
