// The picture on the round screen. Also drawn on the Mac (tools/preview).
#pragma once
#include <M5GFX.h>
#include <math.h>

#include "../marks.h"

namespace face {

static constexpr int SIZE = 466;

struct State {
  float shift = 0;       // semitones
  float level = 0;       // of the voice, 0..1
  bool getReady = false; // the canceller is learning
  int volume = 0;        // %
  bool volumeLit = false; // it is being changed
  const char* error = nullptr;
};

inline uint16_t mix(uint32_t a, uint32_t b, float t) {
  const auto c = [&](int s) { return (uint8_t)(((a >> s) & 255) + ((int)((b >> s) & 255) - (int)((a >> s) & 255)) * t); };
  return lgfx::color565(c(16), c(8), c(0));
}

// The way back to the menu: a button below the middle
static constexpr int BACK_Y = 345, BACK_W = 112, BACK_H = 48;
inline bool onBack(int x, int y) { return abs(x - SIZE / 2) <= BACK_W / 2 + 8 && abs(y - BACK_Y) <= BACK_H / 2 + 6; }

inline void draw(M5Canvas& c, const State& s) {
  constexpr int M = SIZE / 2, R1 = 218, R0 = 192, RM = (R0 + R1) / 2;
  constexpr float TURN = 135;  // degrees from the middle to either end
  constexpr uint32_t LOW_ = 0x3D9BFF, HIGH_ = 0xFF8A3D, PLAIN = 0xE8E8E8;
  const float t = s.shift / 12;
  const uint32_t tint = s.shift > 0 ? HIGH_ : s.shift < 0 ? LOW_ : PLAIN;
  const uint16_t col = mix(tint, tint, 0), back = lgfx::color565(84, 86, 96), grey = lgfx::color565(176, 180, 190);
  const auto x = [&](float deg, float r) { return M + r * cosf(deg * (float)M_PI / 180); };
  const auto y = [&](float deg, float r) { return M + r * sinf(deg * (float)M_PI / 180); };

  c.fillScreen(marks::BACK);
  // the ring: from the top to the left for lower, to the right for higher
  c.fillArc(M, M, R0, R1, 270 - TURN, 270 + TURN, back);
  for (float e : { 270 - TURN, 270 + TURN }) c.fillCircle(x(e, RM), y(e, RM), (R1 - R0) / 2, back);
  const float to = 270 + TURN * t;
  if (t > 0) c.fillArc(M, M, R0, R1, 270, to, col);
  if (t < 0) c.fillArc(M, M, R0, R1, to, 270, col);
  if (t < -0.98f || t > 0.98f) c.fillCircle(x(to, RM), y(to, RM), (R1 - R0) / 2, col);
  c.fillRect(M - 1, M - R1 - 0, 3, R1 - R0, grey);
  c.fillSmoothCircle(x(to, RM), y(to, RM), 23, marks::BACK);
  c.fillSmoothCircle(x(to, RM), y(to, RM), 18, TFT_WHITE);

  // the voice: a disc that grows with it
  const float lv = s.level < 0 ? 0 : s.level > 1 ? 1 : s.level;
  c.fillSmoothCircle(M, M, 104 + (int)(58 * sqrtf(lv)), mix(0x303030, tint, 0.16f + 0.2f * sqrtf(lv)));

  c.setTextDatum(middle_center);
  c.setFont(&fonts::lgfxJapanGothicP_28);
  c.fillSmoothRoundRect(M - BACK_W / 2, BACK_Y - BACK_H / 2, BACK_W, BACK_H, BACK_H / 2, lgfx::color565(96, 100, 114));
  c.setTextColor(TFT_WHITE);
  c.drawString("戻る", M, BACK_Y);
  if (s.error || s.getReady) {
    c.setFont(&fonts::lgfxJapanGothicP_32);
    c.drawString(s.error ? s.error : "準備中", M, M);
    return;
  }
  char b[24];
  const int n = (int)lroundf(s.shift);
  snprintf(b, sizeof(b), n ? "%+d" : "0", n);
  c.setFont(&fonts::DejaVu72);
  c.drawString(b, M, M - 24);
  c.setFont(&fonts::lgfxJapanGothicP_32);
  c.setTextColor(col);
  c.drawString(s.shift > 0 ? "高い声" : s.shift < 0 ? "低い声" : "そのまま", M, M + 48);

  c.setTextColor(s.volumeLit ? (uint16_t)TFT_WHITE : grey);
  snprintf(b, sizeof(b), "音量 %d%%", s.volume);
  c.drawString(b, M, 412);
}

}  // namespace face
