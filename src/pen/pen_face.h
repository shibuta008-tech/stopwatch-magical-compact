// The pen factory on the round screen. Also drawn on the Mac (tools/preview). The pen, the press and the payslip look as
// they do in the CoreS3 scratch firmware.
#pragma once
#include <M5GFX.h>
#include <math.h>
#include <stdio.h>

#include <algorithm>

#include "../marks.h"
#include "pen_game.h"

namespace penface {

static constexpr int SIZE = 466, M = SIZE / 2;
constexpr uint16_t rgb(uint32_t v) { return (uint16_t)((v >> 8 & 0xF800) | (v >> 5 & 0x07E0) | (v >> 3 & 0x1F)); }
constexpr uint16_t BODY = rgb(0x2D6CDF), BODY_DARK = rgb(0x1C4596), GRIP = rgb(0x707074), CONE = rgb(0xC8CCD0),
                   NIB = rgb(0x909090), CLIP = rgb(0xE0E4E8), BELT = rgb(0x606064), BELT_LINE = rgb(0x98989C),
                   BELT_BASE = rgb(0x18181A), PRESS = rgb(0x8C9098), PRESS_DARK = rgb(0x5C6068), BAD = rgb(0xFF5050),
                   GOOD = rgb(0x40D050), DIM = rgb(0xB0B4BE);

// The pen's own frame: x right, y down, its tip at -y, turned clockwise
struct Frame {
  float cx, cy, cs, sn;
  void quad(M5Canvas& c, float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, uint16_t col) const {
    const float px[4] = { x0, x1, x2, x3 }, py[4] = { y0, y1, y2, y3 };
    int X[4], Y[4];
    for (int i = 0; i < 4; ++i) {
      X[i] = (int)lroundf(cx + px[i] * cs - py[i] * sn);
      Y[i] = (int)lroundf(cy + px[i] * sn + py[i] * cs);
    }
    c.fillTriangle(X[0], Y[0], X[1], Y[1], X[2], Y[2], col);
    c.fillTriangle(X[0], Y[0], X[2], Y[2], X[3], Y[3], col);
  }
  void rect(M5Canvas& c, float x0, float y0, float x1, float y1, uint16_t col) const { quad(c, x0, y0, x1, y0, x1, y1, x0, y1, col); }
};

inline void cap(M5Canvas& c, const Frame& f, float top) {
  using pengame::CAP_H;
  f.rect(c, -17, top + 7, 17, top + CAP_H, BODY);
  f.rect(c, -12, top, 12, top + 7, BODY);
  f.rect(c, -17, top + CAP_H - 7, 17, top + CAP_H, BODY_DARK);
  f.rect(c, 15, top + 10, 21, top + 52, CLIP);
}

inline void pen(M5Canvas& c, const pengame::Game& g) {
  constexpr float h = pengame::PEN_HALF;
  const Frame f{ g.x, pengame::PEN_CY, cosf(g.rot), sinf(g.rot) };
  f.quad(c, -1, -h, 1, -h, 5, -h + 17, -5, -h + 17, NIB);
  f.quad(c, -5, -h + 17, 5, -h + 17, 14, -h + 43, -14, -h + 43, CONE);
  f.rect(c, -14, -h + 43, 14, -h + 78, GRIP);
  f.rect(c, -14, -h + 78, 14, h - 12, BODY);
  f.rect(c, -9, -h + 86, -4, h - 20, BODY_DARK);
  f.rect(c, -12, h - 12, 12, h, BODY_DARK);
  if (g.seated) cap(c, f, -h - 5);
}

// pop: 0..1 since a pen got its cap, else < 0
inline void game(M5Canvas& c, const pengame::Game& g, float pop) {
  using namespace pengame;
  char b[48];
  c.fillScreen(marks::BACK);
  const int head = (int)lroundf(capTop(g.cap));
  c.fillRect(M - 7, 0, 14, std::max(0, head - 10), PRESS);
  c.fillRect(M - 52, 0, 104, 18, PRESS_DARK);
  c.fillRect(M - 28, head - 10, 56, 10, PRESS);

  c.fillRect(0, (int)BELT_Y, SIZE, 20, BELT);
  for (float x = 34 - fmodf(g.belt, 34); x < SIZE; x += 34) c.fillRect((int)x, (int)BELT_Y + 4, 3, 12, BELT_LINE);
  c.fillRect(0, (int)BELT_Y + 20, SIZE, 6, BELT_BASE);
  pen(c, g);
  if (g.state != SEND || g.cap < 0.02f) cap(c, Frame{ (float)M, 0, 1, 0 }, capTop(g.cap));  // (sent off: the next one waits above)

  c.setTextDatum(middle_center);
  c.setFont(&fonts::lgfxJapanGothicP_28);
  if (g.blocked > 0) {
    const int y = (int)(PEN_CY - PEN_HALF);
    c.drawWideLine(M + 40, y - 16, M + 72, y + 16, 3, BAD);
    c.drawWideLine(M + 72, y - 16, M + 40, y + 16, 3, BAD);
    c.setTextColor(BAD);
    c.drawString("向きが逆です", M, 392);
  } else {
    c.setTextColor(TFT_WHITE);
    snprintf(b, sizeof(b), "%lu 本　¥%ld", (unsigned long)g.made, (long)g.yen());
    c.drawString(b, M, 392);
  }
  if (pop >= 0 && pop < 1) {
    c.setTextColor(GOOD);
    snprintf(b, sizeof(b), "+¥%ld", (long)YEN_PER_PEN);
    c.drawString(b, M + 92, 170 - (int)(40 * pop));
  }
  c.setTextColor(DIM);
  c.setFont(&fonts::lgfxJapanGothicP_24);
  c.drawString("裏返す", 88, 210);
  c.drawString("タッチ", 88, 182);
  marks::text(c, "★ 終わる　♥ 次へ", M, 426);
}

inline void slip(M5Canvas& c, uint32_t made, uint32_t sec, uint32_t allMade, int32_t allNet) {
  constexpr int L = 88, R = SIZE - 88;
  constexpr uint16_t PAPER = rgb(0xF4F1E6), INK = rgb(0x202020), SOFT = rgb(0x707070), RULE = rgb(0xB8B4A8), RED = rgb(0xC02020);
  const pengame::Slip s = pengame::slip((int32_t)made * pengame::YEN_PER_PEN);
  char b[64];
  c.fillScreen(PAPER);
  const auto text = [&](const char* t, int x, int y, const lgfx::IFont* f, uint16_t col, textdatum_t d) {
    c.setFont(f);
    c.setTextDatum(d);
    c.setTextColor(col);
    c.drawString(t, x, y);
  };
  const auto row = [&](const char* name, int32_t yen, int y, const lgfx::IFont* f) {
    text(name, L, y, f, INK, middle_left);
    snprintf(b, sizeof(b), "%s¥%ld", yen < 0 ? "-" : "", labs((long)yen));
    text(b, R, y, f, yen < 0 ? RED : INK, middle_right);
  };
  const auto *f28 = &fonts::lgfxJapanGothicP_28, *f24 = &fonts::lgfxJapanGothicP_24, *f20 = &fonts::lgfxJapanGothicP_20;
  text("労働明細書", M, 52, f28, INK, middle_center);
  c.fillRect(L, 74, R - L, 3, INK);
  text("ペン工場", L, 96, f24, INK, middle_left);
  snprintf(b, sizeof(b), "%lu分%02lu秒", (unsigned long)(sec / 60), (unsigned long)(sec % 60));
  text(b, R, 96, f20, SOFT, middle_right);
  c.fillRect(L, 114, R - L, 1, RULE);
  row("ペンの組み立て", s.gross, 136, f24);
  snprintf(b, sizeof(b), "%lu 本 × ¥%ld", (unsigned long)made, (long)pengame::YEN_PER_PEN);
  text(b, L, 162, f20, SOFT, middle_left);
  c.fillRect(L, 180, R - L, 1, RULE);
  row("総支給額", s.gross, 198, f20);
  row("税金 10%", -s.tax, 224, f20);
  row("社会保障費 10%", -s.social, 250, f20);
  c.fillRect(L, 268, R - L, 2, INK);
  c.fillRect(L, 273, R - L, 2, INK);
  row("差引支給額", s.net, 298, f28);
  snprintf(b, sizeof(b), "これまで %lu 本　¥%ld", (unsigned long)allMade, (long)allNet);
  text(b, M, 336, f20, SOFT, middle_center);
  c.fillSmoothRoundRect(M - 90, 364, 180, 52, 16, INK);
  text("閉じる", M, 390, f24, TFT_WHITE, middle_center);
}

}  // namespace penface
