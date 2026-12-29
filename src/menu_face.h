// The menu on the round screen. Also drawn on the Mac (tools/preview).
#pragma once
#include <M5GFX.h>
#include <math.h>
#include <stdio.h>

#include <algorithm>

#include "marks.h"

namespace menuface {

static constexpr int SIZE = 466, ROWS = 8;
static constexpr int CARD_W = 238, CARD_H = 256;             // one app
static constexpr int STRIP_Y = 88, STRIP_H = 304, CARD_Y = 136;  // the part that moves; the cards' middle in it
static constexpr int DOTS_Y = 287;                           // in it as well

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

// What an app is, in one colour: k times the size it had in the list
inline void icon(LovyanGFX& c, int i, int x, int y, float k, uint16_t t, uint16_t back) {
  const auto n = [&](float v) { return (int)lroundf(v * k); };
  if (i == 0) {
    static constexpr int H[5] = { 6, 13, 19, 10, 6 };
    for (int q = 0; q < 5; ++q) c.fillSmoothRoundRect(x + n(-20 + q * 9), y - n(H[q]), n(5), n(2 * H[q]), n(2), t);
  } else if (i == 1) {  // the circle of chords
    for (int q = 0; q < 12; ++q) {
      const float a = q * (float)M_PI / 6;
      c.fillSmoothCircle(x + n(16 * sinf(a)), y - n(16 * cosf(a)), n(3.4f), q % 2 ? gold : t);
    }
    c.fillSmoothCircle(x, y, n(7), t);
  } else if (i == 2) {
    c.fillSmoothCircle(x, y, n(19), t);
    c.fillSmoothCircle(x, y, n(15), back);
    c.fillSmoothCircle(x, y, n(7), t);
    c.fillSmoothCircle(x, y, n(2), back);
  } else if (i == 3) {
    c.fillSmoothRoundRect(x - n(13), y - n(20), n(26), n(40), n(5), t);
    c.fillSmoothRoundRect(x - n(10.5f), y - n(17.5f), n(21), n(35), n(3), back);
    for (int q = 0; q < 8; ++q) {
      const float a = q * (float)M_PI / 4, b = a + (float)M_PI / 4, r = q % 2 ? 4 : 11, r2 = q % 2 ? 11 : 4;
      c.fillTriangle(x + n(r * cosf(a)), y + n(r * sinf(a)), x + n(r2 * cosf(b)), y + n(r2 * sinf(b)), x, y, t);
    }
  } else if (i == 4) {  // a ringed planet
    c.fillSmoothCircle(x, y, n(13), t);
    for (float q = -1.2f; q <= 1.2f; q += 0.5f / k) c.drawEllipse(x, y, n(22 + q / 2), n(6 + q), t);
    c.fillRect(x - n(12), y - n(7), n(24), n(5), t);
    c.fillSmoothCircle(x + n(15), y - n(14), n(3), t);
  } else if (i == 5) {
    c.fillTriangle(x, y - n(20), x - n(6), y - n(8), x + n(6), y - n(8), t);
    c.fillRect(x - n(6), y - n(5), 2 * n(6) + 1, n(19), t);
    c.fillRect(x - n(6), y + n(16), 2 * n(6) + 1, n(4), t);
  } else if (i == 6) {  // a clock with a bow
    for (int q : { -1, 1 }) c.fillTriangle(x, y - n(16), x + q * n(13), y - n(22), x + q * n(13), y - n(10), gold);
    c.fillSmoothCircle(x, y + n(2), n(17), t);
    c.fillSmoothCircle(x, y + n(2), n(13), back);
    c.drawWideLine(x, y + n(2), x, y - n(6), 1.6f * k, t);
    c.drawWideLine(x, y + n(2), x + n(6), y + n(5), 1.6f * k, t);
    c.fillSmoothCircle(x, y - n(16), n(3.6f), gold);
  } else {
    for (int q = 0; q < 8; ++q) {
      const float a = q * (float)M_PI / 4;
      c.drawWideLine(x, y, x + n(16 * cosf(a)), y + n(16 * sinf(a)), 4 * k, t);
    }
    c.fillSmoothCircle(x, y, n(14), t);
    c.fillSmoothCircle(x, y, n(6), back);
  }
}

// x, y: its middle. lit: it was chosen
inline void card(LovyanGFX& c, int i, int x, int y, bool lit = false) {
  static constexpr const char* NAME[ROWS] = { "ボイス", "ボコーダー", "DJ", "占い", "占星術", "ギグワーク", "時計", "設定" };
  const uint16_t back = lit ? jewel : cream;
  c.fillSmoothRoundRect(x - CARD_W / 2, y - CARD_H / 2, CARD_W, CARD_H, 34, gold);
  c.fillSmoothRoundRect(x - CARD_W / 2 + 5, y - CARD_H / 2 + 5, CARD_W - 10, CARD_H - 10, 29, back);
  icon(c, i, x, y - 42, 2.9f, lit ? cream : i % 2 ? deep : jewel, back);
  c.setTextDatum(middle_center);
  c.setTextColor(lit ? (uint16_t)TFT_WHITE : ink);
  c.setFont(&fonts::lgfxJapanGothicP_24);
  c.drawString("プリンセス", x, y + 50);
  c.setFont(&fonts::lgfxJapanGothicP_32);
  c.drawString(NAME[i], x, y + 88);
}

// The cards are drawn once and then only moved
struct Cards {
  M5Canvas one[ROWS];
  bool begin() {
    for (int i = 0; i < ROWS; ++i) {
      one[i].setColorDepth(16);
      one[i].setPsram(true);
      if (!one[i].createSprite(CARD_W, CARD_H)) return false;
      one[i].fillScreen(pink);
      card(one[i], i, CARD_W / 2, CARD_H / 2);
    }
    return true;
  }
};

// The part that moves, or a band of it: s is SIZE wide, its first line is line top of the strip. at: the card in the
// middle (Swipe)
inline void strip(M5Canvas& s, Cards& cards, float at, float pitch, int top = 0) {
  s.fillScreen(pink);
  const int mid = (int)lroundf(at);
  for (int k = mid - 1; k <= mid + 1; ++k) {
    const int i = (k % ROWS + ROWS) % ROWS;
    cards.one[i].pushSprite(&s, SIZE / 2 + (int)lroundf((k - at) * pitch) - CARD_W / 2, CARD_Y - CARD_H / 2 - top);
  }
  if (top + s.height() <= DOTS_Y - 10) return;
  for (int i = 0; i < ROWS; ++i) {
    const int x = SIZE / 2 + (2 * i - ROWS + 1) * 11;
    if (i == (mid % ROWS + ROWS) % ROWS) marks::heart(s, x, DOTS_Y - top, 9, jewel);
    else s.fillSmoothCircle(x, DOTS_Y - top, 4, cream);
  }
}

// What stands still
inline void draw(M5Canvas& c) {
  background(c);
  c.setFont(&fonts::lgfxJapanGothicP_24);
  c.setTextColor(ink);
  marks::text(c, "★ 次へ　♥ 決定", SIZE / 2, 418, gold, jewel);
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
