// The menu on the round screen. Also drawn on the Mac (tools/preview).
#pragma once
#include <M5GFX.h>
#include <math.h>
#include <stdio.h>

#include <algorithm>

#include "marks.h"

namespace menuface {

static constexpr int SIZE = 466, ROWS = 5;
static constexpr int ROW_W = 348, ROW_H = 60, ROW_GAP = 7;

inline int rowY(int i) { return 93 + i * (ROW_H + ROW_GAP); }  // its middle
inline int rowAt(int x, int y) {
  if (x < (SIZE - ROW_W) / 2 || x > (SIZE + ROW_W) / 2) return -1;
  for (int i = 0; i < ROWS; ++i) if (abs(y - rowY(i)) <= (ROW_H + ROW_GAP) / 2) return i;
  return -1;
}

// the colours of the compact case the watch sits in: its body, its cream disc, its gold frame and stars, its heart jewel
constexpr uint16_t rgb(uint32_t v) { return (uint16_t)((v >> 8 & 0xF800) | (v >> 5 & 0x07E0) | (v >> 3 & 0x1F)); }
constexpr uint16_t pink = rgb(0xF5A3C3), cream = rgb(0xFFF3DC), gold = rgb(0xE6B43C), jewel = rgb(0xE0246E),
                   deep = rgb(0xBE8210),  // the gold, to be seen on cream
                   ink = rgb(0x8A1448), pale = rgb(0xF6CBD4);

inline void background(M5Canvas& c) {
  c.fillScreen(pink);
  for (int d : { -27, 27 }) {  // small stars along the frame
    const float a = d * (float)M_PI / 180;
    marks::star(c, SIZE / 2 + 217 * sinf(a), SIZE / 2 - 217 * cosf(a), 11, gold);
  }
  marks::heart(c, SIZE / 2, 37, 18, jewel);
}

inline void draw(M5Canvas& c, int cur) {
  static constexpr const char* NAME[ROWS] = { "プリンセスボイス", "プリンセスDJ", "プリンセス占い", "プリンセスギグワーク", "プリンセス設定" };
  background(c);
  c.setFont(&fonts::lgfxJapanGothicP_24);
  for (int i = 0; i < ROWS; ++i) {
    const int y = rowY(i), x0 = (SIZE - ROW_W) / 2, xi = x0 + 42;
    c.fillSmoothRoundRect(x0, y - ROW_H / 2, ROW_W, ROW_H, 22, i == cur ? gold : cream);
    if (i == cur) c.fillSmoothRoundRect(x0 + 5, y - ROW_H / 2 + 5, ROW_W - 10, ROW_H - 10, 17, jewel);
    const uint16_t back = i == cur ? jewel : cream, t = i == cur ? cream : i % 2 ? deep : jewel;
    if (i == 0) {
      static constexpr int H[5] = { 7, 15, 22, 12, 7 };
      for (int k = 0; k < 5; ++k) c.fillSmoothRoundRect(xi - 20 + k * 9, y - H[k], 5, 2 * H[k], 2, t);
    } else if (i == 1) {
      c.fillSmoothCircle(xi, y, 22, t);
      c.fillSmoothCircle(xi, y, 18, back);
      c.fillSmoothCircle(xi, y, 8, t);
      c.fillSmoothCircle(xi, y, 2, back);
    } else if (i == 2) {
      c.fillSmoothRoundRect(xi - 15, y - 23, 30, 46, 5, t);
      c.fillSmoothRoundRect(xi - 12, y - 20, 24, 40, 3, back);
      for (int k = 0; k < 4; ++k) {
        const float a = k * (float)M_PI / 2, b = a + (float)M_PI / 2;
        c.fillTriangle(xi + 12 * cosf(a), y + 12 * sinf(a), xi + 5 * cosf((a + b) / 2), y + 5 * sinf((a + b) / 2), xi, y, t);
        c.fillTriangle(xi + 12 * cosf(b), y + 12 * sinf(b), xi + 5 * cosf((a + b) / 2), y + 5 * sinf((a + b) / 2), xi, y, t);
      }
    } else if (i == 3) {
      c.fillTriangle(xi, y - 23, xi - 7, y - 9, xi + 7, y - 9, t);
      c.fillRect(xi - 7, y - 6, 15, 23, t);
      c.fillRect(xi - 7, y + 20, 15, 4, t);
    } else {
      for (int k = 0; k < 8; ++k) {
        const float a = k * (float)M_PI / 4;
        c.drawWideLine(xi, y, xi + 18 * cosf(a), y + 18 * sinf(a), 4, t);
      }
      c.fillSmoothCircle(xi, y, 16, t);
      c.fillSmoothCircle(xi, y, 7, back);
    }
    c.setTextDatum(middle_left);
    c.setTextColor(i == cur ? TFT_WHITE : ink);
    c.drawString(NAME[i], xi + 36, y);
  }
  c.setFont(&fonts::lgfxJapanGothicP_24);
  c.setTextColor(ink);
  marks::text(c, "★ 選ぶ　♥ 決定", SIZE / 2, 417, gold, jewel);
}

// The settings: how loud the effects are, in ten hearts
static constexpr int BAR_Y = 268, STEP = 32, BAR_X = SIZE / 2 - 5 * STEP, BACK_Y = 354;
inline bool onBar(int x, int y) { return abs(y - BAR_Y) <= 38 && x >= BAR_X - 30 && x <= BAR_X + 10 * STEP + 30; }
inline int barAt(int x) { return std::max(0, std::min(10, (int)lroundf((x - BAR_X) / (float)STEP + 0.3f))); }
inline bool onBack(int x, int y) { return abs(x - SIZE / 2) <= 80 && abs(y - BACK_Y) <= 30; }

inline void settings(M5Canvas& c, int tenths) {
  char b[16];
  background(c);
  c.setTextDatum(middle_center);
  c.setTextColor(ink);
  c.setFont(&fonts::lgfxJapanGothicP_28);
  c.drawString("プリンセス設定", SIZE / 2, 84);
  c.fillSmoothRoundRect(SIZE / 2 - 184, 112, 368, 200, 28, gold);
  c.fillSmoothRoundRect(SIZE / 2 - 180, 116, 360, 192, 24, cream);
  c.setFont(&fonts::lgfxJapanGothicP_24);
  c.drawString("エフェクトの音量", SIZE / 2, 146);
  c.setTextColor(jewel);
  if (tenths) {
    snprintf(b, sizeof(b), "%d%%", tenths * 10);
    c.setFont(&fonts::DejaVu56);
    c.drawString(b, SIZE / 2, 204);
  } else {
    c.setFont(&fonts::lgfxJapanGothicP_40);
    c.drawString("音なし", SIZE / 2, 204);
  }
  for (int i = 0; i < 10; ++i) marks::heart(c, BAR_X + STEP / 2 + i * STEP, BAR_Y, 14, i < tenths ? jewel : pale);
  c.fillSmoothRoundRect(SIZE / 2 - 66, BACK_Y - 25, 132, 50, 25, jewel);
  c.setFont(&fonts::lgfxJapanGothicP_28);
  c.setTextColor(TFT_WHITE);
  c.drawString("戻る", SIZE / 2, BACK_Y);
  c.setFont(&fonts::lgfxJapanGothicP_24);
  c.setTextColor(ink);
  marks::text(c, "★ 小さく　♥ 大きく", SIZE / 2, 417, gold, jewel);
}

}  // namespace menuface
