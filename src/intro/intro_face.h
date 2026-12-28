// The compact opens, in one of three ways: a heart that sends out stars, a flower that blooms to a music box, a star with
// wings. Light gathers, it appears, it opens, and all turns to the menu's pink.
// Drawn from the time alone, so it keeps up with the sound however fast the screen is. Also drawn on the Mac.
#pragma once
#include <M5GFX.h>
#include <math.h>

#include <algorithm>

#include "../marks.h"

namespace introface {


static constexpr int SIZE = 466, M = SIZE / 2, KINDS = 3;
// The sound (tools/intro_sound.py) follows these
static constexpr float HEART = 0.8f, BURST = 1.2f, CLOSE = 2.7f, END = 3.2f;  // seconds

constexpr uint16_t rgb(uint32_t v) { return (uint16_t)((v >> 8 & 0xF800) | (v >> 5 & 0x07E0) | (v >> 3 & 0x1F)); }
constexpr uint16_t NIGHT[3] = { rgb(0x28103C), rgb(0x3E0C30), rgb(0x0E1848) }, RAY[3] = { rgb(0x3C1A56), rgb(0x5C1848), rgb(0x1C2C70) };
constexpr uint16_t PINK = rgb(0xF5A3C3), HOT = rgb(0xFF5CAA), JEWEL = rgb(0xE0246E),
                   GOLD = rgb(0xFFCC44), CREAM = rgb(0xFFF3DC), AMBER = rgb(0xE89A20), LILAC = rgb(0xC9A0FF);

// A part of the screen, drawn on as if it were the whole: what is not in it is left out. Small enough for the fast memory
struct Band {
  M5Canvas& c;
  int top, h;
  bool in(float a, float b) const { return b >= top && a < top + h; }
  void fillScreen(uint16_t col) { c.fillScreen(col); }
  // Rows of its own: the library's go through all rows of a shape, also those outside
  void row(int y, int a, int b, uint16_t col) {  // y in the band
    a = std::max(a, 0);
    b = std::min(b, SIZE - 1);
    if (a > b) return;
    uint16_t* const p = (uint16_t*)c.getBuffer() + (y - top) * SIZE;
    std::fill(p + a, p + b + 1, (uint16_t)(col << 8 | col >> 8));
  }
  void fillCircle(int x, int y, int r, uint16_t col) {
    for (int k = std::max(y - r, top); k <= std::min(y + r, top + h - 1); ++k) {
      const int w = (int)sqrtf(r * r + r * 0.8f - (k - y) * (k - y));
      row(k, x - w, x + w, col);
    }
  }
  void fillSmoothCircle(int x, int y, int r, uint16_t col) { if (in(y - r - 1, y + r + 1)) c.fillSmoothCircle(x, y - top, r, col); }
  void fillEllipse(int x, int y, int a, int b, uint16_t col) { if (in(y - b, y + b)) c.fillEllipse(x, y - top, a, b, col); }
  void fillArc(int x, int y, int r0, int r1, float a, float b, uint16_t col) { if (in(y - r1 - 1, y + r1 + 1)) c.fillArc(x, y - top, r0, r1, a, b, col); }
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t col) {
    if (y0 > y1) { std::swap(x0, x1); std::swap(y0, y1); }
    if (y1 > y2) { std::swap(x1, x2); std::swap(y1, y2); }
    if (y0 > y1) { std::swap(x0, x1); std::swap(y0, y1); }
    if (!in(y0, y2)) return;
    const float l = y2 > y0 ? (float)(x2 - x0) / (y2 - y0) : 0, m = y1 > y0 ? (float)(x1 - x0) / (y1 - y0) : 0,
                n = y2 > y1 ? (float)(x2 - x1) / (y2 - y1) : 0;
    for (int y = std::max(y0, top); y <= std::min(y2, top + h - 1); ++y) {
      const float a = x0 + l * (y - y0) + 0.5f, b = (y < y1 || y1 == y2 ? (y == y1 && y0 != y1 ? x1 : x0 + m * (y - y0)) : x1 + n * (y - y1)) + 0.5f;
      row(y, (int)std::min(a, b), (int)std::max(a, b), col);
    }
  }
};

inline float ramp(float t, float a, float b) { return t <= a ? 0 : t >= b ? 1 : (t - a) / (b - a); }
inline float out(float u) { return 1 - (1 - u) * (1 - u) * (1 - u); }  // fast, then slower
inline float some(int i, int k) {                                      // 0..1, always the same for the same i, k
  uint32_t h = (uint32_t)i * 374761393u + (uint32_t)k * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return (float)((h ^ (h >> 16)) & 0xFFFF) / 65536.0f;
}

template <class C> void star(C& c, float x, float y, float r, float turn, uint16_t col) {
  float px[10], py[10];
  for (int i = 0; i < 10; ++i) {
    const float q = i % 2 ? 0.46f * r : r, a = turn + i * (float)M_PI / 5;
    px[i] = x + q * sinf(a);
    py[i] = y - q * cosf(a);
  }
  for (int i = 0; i < 10; ++i) c.fillTriangle(x, y, px[i], py[i], px[(i + 1) % 10], py[(i + 1) % 10], col);
}

template <class C> void sparkle(C& c, float x, float y, float r, uint16_t col) {
  const float w = r * 0.16f + 0.6f;
  c.fillTriangle(x, y - r, x - w, y, x + w, y, col);
  c.fillTriangle(x, y + r, x - w, y, x + w, y, col);
  c.fillTriangle(x - r, y, x, y - w, x, y + w, col);
  c.fillTriangle(x + r, y, x, y - w, x, y + w, col);
}

constexpr uint16_t TINT[5] = { CREAM, GOLD, PINK, LILAC, HOT };
constexpr float TAU = 2 * (float)M_PI;

// Jumps up at 0 and settles at 1
inline float spring(float u) { return u <= 0 ? 0 : 1 - expf(-9 * u) * cosf(17 * u); }

template <class C> void ring(C& c, float t, float at, uint16_t col) {  // of light, running out
  const float u = ramp(t, at, at + 0.55f);
  if (u <= 0 || u >= 1) return;
  const int r = (int)(60 + 190 * out(u)), w = (int)(12 * (1 - u)) + 1;
  c.fillArc(M, M, r, r + w, 0, 360, col);
}

template <class C> void rays(C& c, float t, uint16_t col) {
  const float shine = out(ramp(t, HEART, HEART + 0.35f));
  if (shine <= 0) return;
  for (int i = 0; i < 12; ++i) {
    const float a = i * TAU / 12 + t * 0.5f, w = 0.13f * shine;
    c.fillTriangle(M, M, M + 340 * cosf(a - w), M + 340 * sinf(a - w), M + 340 * cosf(a + w), M + 340 * sinf(a + w), col);
  }
}

template <class C> void sky(C& c, float t) {  // stars far away
  for (int i = 0; i < 26; ++i) {
    const float a = some(i, 1) * TAU, r = 60 + 165 * some(i, 2), s = sinf(t * (3 + 4 * some(i, 3)) + some(i, 4) * TAU);
    if (s > 0) sparkle(c, M + r * cosf(a), M + r * sinf(a), 2 + 6 * s, TINT[i % 4]);
  }
}

template <class C> void gather(C& c, float t, bool hearts) {
  for (int i = 0; i < 34; ++i) {
    const float at = 0.42f * some(i, 5), u = ramp(t, at, at + 0.42f);
    if (u <= 0 || u >= 1) continue;
    const float r = 240 * (1 - u * u), a = some(i, 6) * TAU + 2.2f * u, x = M + r * cosf(a), y = M + r * sinf(a);
    if (hearts && i % 2) marks::heart(c, x, y, 5 + 7 * (1 - u), TINT[2 + i % 3]);
    else sparkle(c, x, y, 7 + 11 * (1 - u), TINT[i % 5]);
  }
}

template <class C> void glow(C& c, float t, uint16_t rim, uint16_t mid) {
  const float g = ramp(t, 0.15f, HEART) * (1 - ramp(t, HEART, HEART + 0.12f));
  if (g <= 0) return;
  c.fillSmoothCircle(M, M, (int)(44 * g) + 2, rim);
  c.fillSmoothCircle(M, M, (int)(32 * g) + 1, mid);
  c.fillSmoothCircle(M, M, (int)(20 * g) + 1, CREAM);
}

template <class C> void flash(C& c, float t) {
  const float f = ramp(t, HEART - 0.04f, HEART + 0.02f) * (1 - ramp(t, HEART + 0.05f, HEART + 0.2f));
  if (f > 0) for (int i = 0; i < 8; ++i) {
    const float a = i * TAU / 8 + 0.39f, r = 235 * f;
    c.fillTriangle(M + 7 * sinf(a), M - 7 * cosf(a), M - 7 * sinf(a), M + 7 * cosf(a), M + r * cosf(a), M + r * sinf(a), CREAM);
  }
}

// The heart springs up, beats, and swells as twelve gold stars fly out to a ring
template <class C> void heart(C& c, float t) {
  gather(c, t, false);
  glow(c, t, HOT, PINK);
  ring(c, t, HEART, CREAM);
  ring(c, t, BURST, PINK);
  ring(c, t, BURST + 0.16f, GOLD);
  const float go = ramp(t, BURST, BURST + 0.7f);
  if (go > 0) {
    const float e = out(go), r = 60 + 122 * e, turn = 1.9f * e + 0.55f * (t - BURST);
    for (int i = 0; i < 12; ++i) {
      const float a = i * TAU / 12 + turn, z = i % 2 ? 15 : 22, beat = 1 + 0.16f * sinf(9 * t + i * 2.1f);
      star(c, M + r * cosf(a), M + r * sinf(a), z * e * beat, 9.6f * (1 - e) + 0.35f * sinf(3 * t + i), GOLD);
    }
  }
  for (int i = 0; i < 40; ++i) {  // small lights fly past them
    const float at = BURST + 0.75f * some(i, 7) * some(i, 7), u = ramp(t, at, at + 0.7f + 0.5f * some(i, 8));
    if (u <= 0 || u >= 1) continue;
    const float a = some(i, 9) * TAU + 0.6f * u, r = 50 + 205 * out(u), z = (9 + 9 * some(i, 10)) * (1 - u) + 1;
    if (i % 4 == 0) marks::heart(c, M + r * cosf(a), M + r * sinf(a), z, i % 8 ? PINK : HOT);
    else sparkle(c, M + r * cosf(a), M + r * sinf(a), z * 1.4f, TINT[i % 5]);
  }
  const float beat = t > BURST ? 0.16f * expf(-5 * (t - BURST)) + 0.045f * sinf(7.5f * (t - BURST)) : 0;
  const float r = 84 * spring(t - HEART) * (1 + beat);
  if (r <= 3) return;
  marks::heart(c, M, M, r + 7, CREAM);
  marks::heart(c, M, M, r, JEWEL);
  marks::heart(c, M, M - 1, r * 0.86f, HOT);
  c.fillEllipse(M - r * 0.45f, M - r * 0.42f, r * 0.15f, r * 0.1f, CREAM);
  c.fillSmoothCircle(M - r * 0.2f, M - r * 0.56f, (int)(r * 0.05f) + 1, CREAM);
}

// A flower blooms. With every note of the music box one of eight stars lights up, with its last chord all of them
template <class C> void flower(C& c, float t) {
  static constexpr float NOTE = 0.15f, CHORD = BURST + 1.22f;
  gather(c, t, true);
  glow(c, t, JEWEL, HOT);
  ring(c, t, HEART, PINK);
  ring(c, t, CHORD, GOLD);
  ring(c, t, CHORD + 0.1f, CREAM);
  for (int i = 0; i < 24; ++i) {  // petals in the wind
    const float at = BURST - 0.2f + 1.2f * some(i, 7), u = t - at;
    if (u <= 0) continue;
    const float x = SIZE * some(i, 9) + 26 * sinf(3 * u + i), y = -20 + (150 + 130 * some(i, 8)) * u;
    marks::heart(c, x, y, 6 + 5 * some(i, 10), i % 3 ? PINK : LILAC);
  }
  const float all = t > CHORD ? expf(-4 * (t - CHORD)) : 0;
  if (t > HEART + 0.15f) for (int i = 0; i < 8; ++i) {
    const float a = (i - 2) * TAU / 8, x = M + 186 * cosf(a), y = M + 186 * sinf(a), u = t - BURST - i * NOTE;
    if (u <= 0) { c.fillSmoothCircle(x, y, 4, PINK); continue; }
    const float now = expf(-6 * u), z = 21 * spring(u) * (1 + 0.45f * all);
    if (now > 0.12f) for (int k = 0; k < 6; ++k) {
      const float b = k * TAU / 6 + 0.5f, r = 20 + 34 * (1 - now);
      sparkle(c, x + r * cosf(b), y + r * sinf(b), 11 * now, CREAM);
    }
    star(c, x, y, z + 5, 0.25f * sinf(4 * t + i), CREAM);
    star(c, x, y, z, 0.25f * sinf(4 * t + i), GOLD);
  }
  const float g = spring(t - HEART) * (1 + 0.14f * all + 0.02f * sinf(8 * t));
  if (g <= 0.05f) return;
  const float in = spring(t - HEART - 0.14f), turn = 0.35f * (t - HEART) - 1.2f * expf(-4 * (t - HEART));
  const auto petals = [&](float far, float r, float turn, uint16_t col) {
    for (int i = 0; i < 8; ++i) {
      const float a = i * TAU / 8 + turn;
      c.fillSmoothCircle(M + far * cosf(a), M + far * sinf(a), (int)r, col);
    }
  };
  petals(82 * g, 41 * g, turn, CREAM);
  petals(82 * g, 36 * g, turn, HOT);
  if (in > 0.05f) {
    petals(48 * g * in, 32 * g * in, turn + TAU / 16, PINK);
    c.fillSmoothCircle(M, M, (int)(44 * g * in), CREAM);
    marks::heart(c, M, M + 1, 29 * g * in, JEWEL);
    c.fillSmoothCircle(M - 12 * g * in, M - 11 * g * in, 4, CREAM);
  }
}

// Shooting stars, then a great star that spreads its wings while light rains down
template <class C> void wings(C& c, float t) {
  for (int i = 0; i < 9; ++i) {
    const float at = 0.62f * i / 9, u = ramp(t, at, at + 0.38f);
    if (u <= 0 || u >= 1) continue;
    const float x = 160 + 400 * some(i, 11) - 420 * u, y = -30 + 190 * some(i, 12) + 330 * u, l = 90 * (1 - 0.5f * u);
    c.fillTriangle(x - 4, y - 5, x + 4, y + 5, x + 0.786f * l, y - 0.618f * l, i % 2 ? LILAC : CREAM);
    star(c, x, y, 13, 6 * u, GOLD);
  }
  glow(c, t, AMBER, GOLD);
  ring(c, t, HEART, GOLD);
  ring(c, t, BURST, CREAM);
  ring(c, t, BURST + 0.16f, LILAC);
  for (int i = 0; i < 54; ++i) {  // the rain of light
    const float at = BURST + 1.3f * some(i, 7), u = t - at;
    if (u <= 0) continue;
    const float x = SIZE * some(i, 9) + 12 * sinf(4 * u + i), y = -10 + (230 + 150 * some(i, 8)) * u;
    const float z = 5 + 9 * fabsf(sinf(6 * u + i));
    if (i % 5 == 0) star(c, x, y, z, 2 * u, GOLD); else sparkle(c, x, y, z, TINT[i % 4]);
  }
  const float open = spring((t - BURST) * 0.7f) + 0.05f * sinf(7 * (t - BURST));
  if (t > BURST) for (int side = -1; side <= 1; side += 2) {
    for (int pass = 0; pass < 2; ++pass) for (int k = 2; k >= 0; --k) {  // three feathers, a rim behind each wing
      const float lean = (0.42f - 0.36f * k) * open, len = (158 - 30 * k) * open;
      for (int j = 0; j <= 26; ++j) {
        const float u = j / 26.0f, a = lean + 0.38f * u, d = 40 + len * u;
        const float r = (22 - 2.5f * k) * sinf(0.35f + 2.45f * u) + 1.5f;
        c.fillCircle(lroundf(M + side * d * cosf(a)), lroundf(M + 6 - d * sinf(a)), lroundf(r + (pass ? 0 : 5)), pass ? (k == 1 ? rgb(0xFFDDEA) : CREAM) : HOT);
      }
    }
  }
  const float s = spring(t - HEART) * (1 + (t > BURST ? 0.14f * expf(-5 * (t - BURST)) : 0)), r = 92 * s;
  if (r <= 3) return;
  const float turn = 2.6f * expf(-7 * (t - HEART)) + 0.06f * sinf(5 * t);
  star(c, M, M, r + 13, turn, CREAM);
  star(c, M, M, r, turn, AMBER);
  star(c, M, M, r * 0.84f, turn, GOLD);
  marks::heart(c, M, M + 2, r * 0.27f, JEWEL);
  c.fillSmoothCircle(M - r * 0.1f, M - r * 0.09f, (int)(r * 0.04f) + 1, CREAM);
}

template <class C> void draw(C& c, float t, int kind) {
  c.fillScreen(NIGHT[kind]);
  rays(c, t, RAY[kind]);
  sky(c, t);
  if (kind == 0) heart(c, t); else if (kind == 1) flower(c, t); else wings(c, t);
  flash(c, t);
  // the menu's pink opens from the middle
  const float close = ramp(t, CLOSE, END - 0.1f);
  if (close > 0) {
    const int r = (int)(345 * close * close * (3 - 2 * close));
    if (r > 2) { c.fillSmoothCircle(M, M, r + 9, CREAM); c.fillSmoothCircle(M, M, r, PINK); }
  }
}

}  // namespace introface
