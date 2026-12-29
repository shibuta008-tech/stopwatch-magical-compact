// The clock: big round digits, the date on a ribbon, a tiara, lace around it all. Also drawn on the Mac (tools/preview).
#pragma once
#include <M5GFX.h>
#include <math.h>
#include <stdio.h>

#include <algorithm>

#include "../marks.h"
#include "../menu_face.h"
#include "clock_logic.h"

namespace clockface {

using namespace menuface;  // the colours of the case
using princessclock::Now;
constexpr int M = SIZE / 2;
constexpr int TIME_Y = 218, DATE_Y = 330, HINT_Y = 392;
constexpr uint16_t soft = rgb(0xFBC4D9);  // the dots on the pink

// A digit is a line through these points, in a box of 48 x 100, drawn round and thick
struct Stroke {
  static constexpr int MOST = 64;
  struct P { float x, y; } p[MOST];
  bool jump[MOST];  // the pen was lifted before this point
  int n = 0;
  void to(float x, float y, bool lift = false) { if (n < MOST) { p[n] = { x, y }; jump[n] = lift || !n; ++n; } }
  void arc(float cx, float cy, float rx, float ry, int from, int till, bool lift = false) {  // degrees, clockwise from the right
    const int steps = std::max(1, abs(till - from) / 18);
    for (int i = 0; i <= steps; ++i) {
      const float a = (from + (till - from) * i / (float)steps) * (float)M_PI / 180;
      to(cx + rx * cosf(a), cy + ry * sinf(a), lift && !i);
    }
  }
  void turn() { for (int i = 0; i < n; ++i) { p[i].x = 48 - p[i].x; p[i].y = 100 - p[i].y; } }
};
inline Stroke digit(int d) {
  Stroke s;
  switch (d) {
    case 0: s.arc(24, 24, 24, 24, 180, 360); s.arc(24, 76, 24, 24, 0, 180); s.to(0, 24); break;
    case 1: s.to(9, 17); s.to(27, 0); s.to(27, 100); break;
    case 2: s.arc(24, 24, 24, 24, 190, 395); s.to(0, 100); s.to(48, 100); break;
    case 3: s.arc(23, 23, 22, 23, 200, 450); s.arc(22, 73, 26, 27, 270, 515); break;
    case 4: s.to(35, 100); s.to(35, 0); s.to(0, 68); s.to(48, 68); break;
    case 5: s.to(43, 0); s.to(8, 0); s.to(4, 45); s.arc(22, 68, 26, 32, 225, 505); break;
    case 6:
    case 9:
      s.arc(48, 72, 48, 72, 260, 180); s.arc(24, 72, 24, 28, 180, 540);
      if (d == 9) s.turn();
      break;
    case 7: s.to(0, 0); s.to(48, 0); s.to(17, 100); break;
    default: s.arc(24, 23, 20, 23, 90, 450); s.arc(24, 73, 24, 27, 270, 630, true);
  }
  return s;
}
constexpr float SCALE = 1.16f, THICK = 10.8f, EDGE = 5;  // half the line, the white around it

inline uint16_t mix(uint16_t a, uint16_t b, float t) {  // t: of b
  const auto f = [&](int sh, int m) { const int x = a >> sh & m, y = b >> sh & m; return (int)lroundf(x + (y - x) * t) << sh; };
  return (uint16_t)(f(11, 31) | f(5, 63) | f(0, 31));
}

// x, y: its middle. By the distance to the line: smooth edges at any place
inline void drawDigit(M5Canvas& c, int d, float x, float y, uint16_t top, uint16_t bottom, uint16_t edge) {
  const Stroke s = digit(d);
  const float x0 = x - 24 * SCALE, y0 = y - 50 * SCALE, far = THICK + EDGE + 1;
  for (int py = (int)(y0 - far); py <= y0 + 100 * SCALE + far; ++py) {
    const float f = std::max(0.0f, std::min(1.0f, (py - y0) / (100 * SCALE)));
    const uint16_t col = mix(top, bottom, f);
    int near[Stroke::MOST], m = 0;  // only the lines this row can touch
    const float v = (py - y0) / SCALE, reach = far / SCALE;
    for (int i = 1; i < s.n; ++i) {
      if (!s.jump[i] && std::min(s.p[i - 1].y, s.p[i].y) - reach <= v && std::max(s.p[i - 1].y, s.p[i].y) + reach >= v) near[m++] = i;
    }
    for (int px = (int)(x0 - far); px <= x0 + 48 * SCALE + far; ++px) {
      const float u = (px - x0) / SCALE;
      float best = 1e9f;
      for (int q = 0; q < m; ++q) {
        const int i = near[q];
        const float ax = s.p[i - 1].x, ay = s.p[i - 1].y, bx = s.p[i].x - ax, by = s.p[i].y - ay;
        const float l = bx * bx + by * by;
        const float t = l > 0 ? std::max(0.0f, std::min(1.0f, ((u - ax) * bx + (v - ay) * by) / l)) : 0;
        const float ex = u - ax - t * bx, ey = v - ay - t * by;
        best = std::min(best, ex * ex + ey * ey);
      }
      const float dist = sqrtf(best) * SCALE;
      const float in = THICK + 0.5f - dist, out = THICK + EDGE + 0.5f - dist;
      if (out <= 0) continue;
      if (in >= 1) c.drawPixel(px, py, col);
      else if (in > 0) c.drawPixel(px, py, mix(edge, col, in));
      else c.drawPixel(px, py, out >= 1 ? edge : mix((uint16_t)c.readPixel(px, py), edge, out));
    }
  }
}

inline void tiara(M5Canvas& c, int x, int y) {
  static constexpr int PX[5] = { -56, -30, 0, 30, 56 }, PY[5] = { -14, -28, -42, -28, -14 };
  for (int i = 0; i < 5; ++i) {
    const int w = i == 2 ? 17 : 14;
    const int bx = PX[i] * 8 / 10, by = abs(PX[i]) / 14;
    c.fillTriangle(x + bx - w, y + 12 - by, x + bx + w, y + 12 - by, x + PX[i], y + PY[i], gold);
  }
  for (int q = -52; q <= 52; ++q) c.fillSmoothCircle(x + q, y + 14 - q * q / 520, 4, gold);
  for (int i = 0; i < 5; ++i) {
    c.fillSmoothCircle(x + PX[i], y + PY[i], i == 2 ? 8 : 6, cream);
    c.fillSmoothCircle(x + PX[i], y + PY[i], i == 2 ? 6 : 4, i == 2 ? jewel : gold);
  }
  marks::heart(c, x, y - 4, 13, cream);
  marks::heart(c, x, y - 4, 10, jewel);
}

inline void ribbon(M5Canvas& c, int x, int y, int w) {
  for (int k : { -1, 1 }) {  // the ends, behind
    const int in = x + k * (w / 2 - 14), end = x + k * (w / 2 + 24);
    c.fillRect(std::min(in, end), y - 13, abs(end - in), 38, gold);
    c.fillTriangle(end, y - 13, end, y + 24, end - k * 15, y + 6, pink);
  }
  c.fillSmoothRoundRect(x - w / 2, y - 24, w, 48, 16, gold);
  c.fillSmoothRoundRect(x - w / 2 + 3, y - 21, w - 6, 42, 13, cream);
}

// The ground of it all, drawn once: dots (none behind small letters), lace, tiara
inline void ground(M5Canvas& c) {
  c.fillScreen(pink);
  for (int row = -7; row <= 7; ++row) for (int k = -5; k <= 5; ++k) {
    const int x = M + k * 58 + (row & 1) * 29, y = M + row * 32;
    const auto under = [&](int at, int w) { return abs(y - at) < 18 && abs(x - M) < w; };
    if (under(HINT_Y, 142) || under(TIME_Y, 165)) continue;
    if ((row + 7) % 4 == 0 && (k + 5) % 2) marks::heart(c, x, y, 7, soft);
    else c.fillSmoothCircle(x, y, 4, soft);
  }
  c.fillArc(M, M, 340, 224, 0, 360, cream);
  for (int i = 0; i < 40; ++i) {
    const float a = i * (float)M_PI / 20;
    c.fillSmoothCircle(M + (int)lroundf(224 * sinf(a)), M - (int)lroundf(224 * cosf(a)), 19, cream);
  }
  for (int i = 0; i < 40; ++i) {
    const float a = i * (float)M_PI / 20;
    c.fillSmoothCircle(M + (int)lroundf(211 * sinf(a)), M - (int)lroundf(211 * cosf(a)), 2, i % 10 ? soft : gold);
  }
  tiara(c, M, 92);
}

// What stands still for a minute. hint: what the buttons do
inline void still(M5Canvas& c, M5Canvas& back, const Now& n, bool set, bool hint) {
  const auto s = set ? princessclock::shift(n.hour, n.minute) : princessclock::Shift{ 0, 0 };
  const int X = M + s.x, Y = s.y;
  if (s.x || s.y) c.fillScreen(cream);  // its edge is lace
  back.pushSprite(&c, s.x, s.y);
  if (set) {
    const int d[4] = { n.hour / 10, n.hour % 10, n.minute / 10, n.minute % 10 };
    static constexpr float AT[4] = { -151, -65, 65, 151 };
    const float left = d[0] ? 0 : -43;  // 9:05 has three digits: in the middle all the same
    for (int i = d[0] ? 0 : 1; i < 4; ++i) drawDigit(c, d[i], X + AT[i] + left, TIME_Y + Y, rgb(0xFF4F96), rgb(0xC4146A), TFT_WHITE);
  }
  c.setTextDatum(middle_center);
  c.setTextColor(ink);
  c.setFont(&fonts::lgfxJapanGothicP_28);
  if (set) {
    static constexpr const char* DAY[7] = { "日", "月", "火", "水", "木", "金", "土" };
    char t[64];
    snprintf(t, sizeof t, "%d年%d月%d日（%s）", n.year, n.month, n.day, DAY[princessclock::weekday(n.year, n.month, n.day)]);
    ribbon(c, X, DATE_Y + Y, c.textWidth(t) + 26);
    c.drawString(t, X, DATE_Y + Y);
  } else {
    c.drawString("時計を合わせてください", X, TIME_Y + Y);
  }
  if (hint || !set) {
    c.setFont(&fonts::lgfxJapanGothicP_20);
    marks::text(c, "★ メニュー　♥ 時計合わせ", X, HINT_Y + Y, gold, jewel);
  } else {
    marks::star(c, X - 36, HINT_Y + Y - 2, 11, gold);
    marks::heart(c, X, HINT_Y + Y, 13, jewel);
    marks::star(c, X + 36, HINT_Y + Y - 2, 11, gold);
  }
}

// What moves: the hearts between the hours and the minutes beat, a heart goes along the lace once a minute.
// sec: of the minute, with its fraction
inline void moving(M5Canvas& c, const Now& n, float sec) {
  const auto s = princessclock::shift(n.hour, n.minute);
  const float f = sec - floorf(sec), beat = expf(-7 * f);
  const int x = M + s.x + (n.hour < 10 ? -43 : 0);
  for (int k : { -1, 1 }) {
    const int y = TIME_Y + s.y + k * 27;
    marks::heart(c, x, y, 15 + 4 * beat, TFT_WHITE);
    marks::heart(c, x, y, 11 + 4 * beat, jewel);
  }
  const float a = sec * (float)M_PI / 30;
  const int hx = M + s.x + (int)lroundf(215 * sinf(a)), hy = M + s.y - (int)lroundf(215 * cosf(a));
  marks::heart(c, hx, hy, 15, TFT_WHITE);
  marks::heart(c, hx, hy, 12, jewel);
}

}  // namespace clockface
