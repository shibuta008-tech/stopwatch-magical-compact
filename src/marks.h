// The buttons as the compact case marks them: ★ the yellow one, ♥ the blue one (their colours are hidden in the case).
// The fonts have no ♥, so both are drawn.
#pragma once
#include <M5GFX.h>
#include <math.h>
#include <string.h>

#include <string>

namespace marks {

constexpr uint16_t BACK = 0x3186;                // behind every screen but the menu: a dark grey (0x303030)
constexpr uint16_t GOLD = 0xFE67, RED = 0xF9AC;  // the marks on it

inline void star(lgfx::LovyanGFX& c, float x, float y, float r, uint16_t col) {
  float px[10], py[10];
  for (int i = 0; i < 10; ++i) {
    const float q = i % 2 ? 0.46f * r : r, a = i * (float)M_PI / 5;
    px[i] = x + q * sinf(a);
    py[i] = y - q * cosf(a);
  }
  for (int i = 0; i < 10; ++i) c.fillTriangle(x, y, px[i], py[i], px[(i + 1) % 10], py[(i + 1) % 10], col);
}

// r: about half its width
template <class C> void heart(C& c, float x, float y, float r, uint16_t col) {
  const int d = lroundf(r * 0.47f), q = lroundf(r * 0.55f), top = lroundf(y - r * 0.32f);
  c.fillSmoothCircle(x - d, top, q, col);
  c.fillSmoothCircle(x + d, top, q, col);
  c.fillTriangle(x - r * 0.93f, y - r * 0.02f, x + r * 0.93f, y - r * 0.02f, x, y + r * 0.95f, col);
  c.fillTriangle(x - d, top, x + d, top, x, y + r * 0.3f, col);
}

// A line around x, y in the font and colour set, its ★ and ♥ drawn. Returns its width; draw = false: only that
inline int text(lgfx::LovyanGFX& c, const char* s, int x, int y, uint16_t gold = GOLD, uint16_t red = RED, bool draw = true) {
  constexpr int W = 25;  // of a mark
  int at = 0;
  if (draw) {
    at = x - text(c, s, x, y, gold, red, false) / 2;
    c.setTextDatum(lgfx::middle_left);
  }
  const int from = at;
  while (*s) {
    const bool g = !strncmp(s, "★", 3), h = !strncmp(s, "♥", 3);
    if (g || h) {
      if (draw && g) star(c, at + W / 2, y, 12.5f, gold);
      if (draw && h) heart(c, at + W / 2, y, 11, red);
      at += W;
      s += 3;
      continue;
    }
    const char *a = strstr(s, "★"), *b = strstr(s, "♥");
    const char* e = a && (!b || a < b) ? a : b ? b : s + strlen(s);
    const std::string t(s, e);
    if (draw) c.drawString(t.c_str(), at, y);
    at += c.textWidth(t.c_str());
    s = e;
  }
  if (draw) c.setTextDatum(lgfx::middle_center);
  return at - from;
}

}  // namespace marks
