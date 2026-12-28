// The vocoder's two pictures: the circle of fifths, and the settings behind its middle. Also drawn on the Mac.
#pragma once
#include <M5GFX.h>
#include <math.h>
#include <stdio.h>

#include "../marks.h"
#include "circle.h"

namespace vocoderface {

static constexpr int SIZE = 466, M = SIZE / 2;

struct State {
  int sounding = circle::NONE;
  bool hold = false, getReady = false;
  float level = 0;  // of the voice, 0..1
  int volume = 5, mic = 100, lowpass = 51;  // tenths; %; %: 51 is 3 kHz, 100 = none
  const char* error = nullptr;
};

constexpr uint16_t rgb(uint32_t v) { return (uint16_t)((v >> 8 & 0xF800) | (v >> 5 & 0x07E0) | (v >> 3 & 0x1F)); }
// the compact's colours, as in the menu
constexpr uint16_t pink = rgb(0xF5A3C3), cream = rgb(0xFFF3DC), gold = rgb(0xFFCB45), jewel = rgb(0xE0246E), ink = rgb(0x8A1448),
                   sky = rgb(0x9FD8F5), white = 0xFFFF, chip = rgb(0x5A5A62), pale = rgb(0x6A5560), grey = rgb(0xB4B4BE);

inline void gear(M5Canvas& c, int x, int y, uint16_t t, uint16_t back) {
  for (int k = 0; k < 8; ++k) {
    const float a = k * (float)M_PI / 4;
    c.drawWideLine(x, y, x + 15 * cosf(a), y + 15 * sinf(a), 3.5f, t);
  }
  c.fillSmoothCircle(x, y, 12, t);
  c.fillSmoothCircle(x, y, 5, back);
}

inline void sector(M5Canvas& c, int s, bool lit) {
  const bool minor = circle::minor(s), odd = s % 2;
  const float r0 = minor ? circle::R0 : circle::R1, r1 = minor ? circle::R1 : circle::R2, a = 30 * (s % 12) - 90;
  const uint16_t col = lit ? gold : minor ? (odd ? white : sky) : odd ? pink : cream;
  c.fillArc(M, M, r0 + 2, r1 - 1, a - 14.6f, a + 14.6f, col);
  const float r = (r0 + r1) / 2 + (minor ? 1 : 2), t = a * (float)M_PI / 180;
  if (minor) c.setFont(&fonts::FreeSansBold12pt7b);
  else c.setFont(&fonts::FreeSansBold18pt7b);
  c.setTextDatum(middle_center);
  c.setTextColor(ink);
  c.drawString(circle::name(s), M + r * cosf(t), M + r * sinf(t));
}

inline void middle(M5Canvas& c, const State& s) {
  const float lv = s.level < 0 ? 0 : s.level > 1 ? 1 : s.level;
  const int w = (int)(9 * sqrtf(lv));  // a ring that grows with the voice
  c.fillSmoothCircle(M, M, circle::R0 - 2, marks::BACK);
  if (w) c.fillSmoothCircle(M, M, circle::R0 - 2, gold);
  c.fillSmoothCircle(M, M, circle::R0 - 4 - w, chip);
  c.setTextDatum(middle_center);
  c.setTextColor(TFT_WHITE);
  if (s.error || s.getReady) {
    c.setFont(&fonts::lgfxJapanGothicP_24);
    c.drawString(s.error ? s.error : "準備中", M, M);
    return;
  }
  gear(c, M, M - 30, TFT_WHITE, chip);
  c.setFont(&fonts::lgfxJapanGothicP_24);
  c.drawString("設定", M, M + 4);
  c.setFont(&fonts::lgfxJapanGothicP_20);
  c.setTextColor(s.hold ? gold : grey);
  marks::text(c, "♥のばす", M, M + 32, marks::GOLD, s.hold ? marks::RED : grey);
}

inline void draw(M5Canvas& c, const State& s) {
  c.fillScreen(marks::BACK);
  for (int i = 0; i < circle::CHORDS; ++i) sector(c, i, i == s.sounding);
  middle(c, s);
}

// ---- the settings
enum Hit { NOTHING = -1, VOLUME = 0, MIC, LOWPASS, CLOSE };
static constexpr int STEP = 30, BAR_X = M - 5 * STEP, BAR_Y = 126, MIC_Y = 208, LOW_Y = 290, BAR_W = 300, MIC_MIN = 10;
static constexpr int CLOSE_Y = 372, CLOSE_W = 140, CLOSE_H = 46;
inline int tenths(int x) { const int v = (int)lroundf((x - BAR_X) / (float)STEP + 0.3f); return v < 0 ? 0 : v > 10 ? 10 : v; }
inline int percent(int x) { const int v = (x - (M - BAR_W / 2)) * 100 / BAR_W; return v < 0 ? 0 : v > 100 ? 100 : v; }
inline int hit(int x, int y) {
  if (abs(y - BAR_Y) <= 30 && abs(x - M) <= 5 * STEP + 30) return VOLUME;
  if (abs(x - M) <= BAR_W / 2 + 40 && abs(y - MIC_Y) <= 30) return MIC;
  if (abs(x - M) <= BAR_W / 2 + 40 && abs(y - LOW_Y) <= 30) return LOWPASS;
  if (abs(x - M) <= CLOSE_W / 2 + 6 && abs(y - CLOSE_Y) <= CLOSE_H / 2 + 6) return CLOSE;
  return NOTHING;
}

inline void slider(M5Canvas& c, int y, int percent) {
  const int x0 = M - BAR_W / 2, x = x0 + BAR_W * percent / 100;
  c.fillSmoothRoundRect(x0 - 5, y - 5, BAR_W + 10, 11, 5, chip);
  c.fillSmoothRoundRect(x0 - 5, y - 5, x - x0 + 10, 11, 5, sky);
  c.fillSmoothCircle(x, y, 16, TFT_WHITE);
}

inline void settings(M5Canvas& c, const State& s) {
  char b[48];
  c.fillScreen(marks::BACK);
  c.setTextDatum(middle_center);
  c.setTextColor(marks::GOLD);
  c.setFont(&fonts::lgfxJapanGothicP_28);
  c.drawString("設定", M, 50);
  c.setFont(&fonts::lgfxJapanGothicP_20);
  c.setTextColor(grey);
  if (s.volume) snprintf(b, sizeof(b), "音量 %d%%", s.volume * 10);
  else snprintf(b, sizeof(b), "音量 0（音なし）");
  c.drawString(b, M, 92);
  const int hz = (int)(523 * powf(30.593f, s.lowpass / 100.0f));  // (robot::LowPass)
  if (s.lowpass >= 100) snprintf(b, sizeof(b), "ローパスフィルター なし");
  else if (hz < 1000) snprintf(b, sizeof(b), "ローパスフィルター %d Hz", hz / 10 * 10);
  else snprintf(b, sizeof(b), "ローパスフィルター %.1f kHz", hz / 1000.0f);
  c.drawString(b, M, 254);
  snprintf(b, sizeof(b), "マイクの音量 %d%%", s.mic);
  c.drawString(b, M, 172);
  for (int i = 0; i < 10; ++i) marks::heart(c, BAR_X + STEP / 2 + i * STEP, BAR_Y, 13, i < s.volume ? marks::RED : pale);
  slider(c, MIC_Y, s.mic);
  slider(c, LOW_Y, s.lowpass);
  c.fillSmoothRoundRect(M - CLOSE_W / 2, CLOSE_Y - CLOSE_H / 2, CLOSE_W, CLOSE_H, CLOSE_H / 2, jewel);
  c.setTextColor(TFT_WHITE);
  marks::text(c, "★ 閉じる", M, CLOSE_Y);
}

}  // namespace vocoderface
