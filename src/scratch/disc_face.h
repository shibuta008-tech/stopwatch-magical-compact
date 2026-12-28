// The record on the round screen. Also drawn on the Mac (tools/preview).
#pragma once
#include <M5GFX.h>
#include <math.h>

#include "../marks.h"

namespace discface {

static constexpr int M = 466 / 2, LABEL_R = 72, RING = 120;

struct State {
  bool has = false, playing = false, touching = false;
  float where = 0;      // in the loop, 0..1
  float recording = -1; // seconds, < 0: not
  float most = 10;      // seconds a recording can have
  const uint8_t* peaks = nullptr;  // RING of them: the loop's shape
  const char* error = nullptr;
};

inline bool onLabel(int x, int y) { return hypotf(x - M, y - M) < LABEL_R; }

inline void draw(lgfx::LovyanGFX& c, const State& s) {
  constexpr int R = 180, RR = 192;
  const auto ray = [&](float deg, float r0, float r1, uint16_t col) {
    const float a = deg * (float)M_PI / 180, k = cosf(a), l = sinf(a);
    c.drawLine(M + k * r0, M + l * r0, M + k * r1, M + l * r1, col);
  };
  c.fillScreen(marks::BACK);
  c.fillCircle(M, M, R, 0x18E3);
  for (int r = 80; r < R - 4; r += 7) c.drawCircle(M, M, r, 0x2945);

  // the label is the way back to the menu
  c.fillSmoothCircle(M, M, LABEL_R, s.recording >= 0 ? 0x4000 : s.playing ? 0xE8E4 : 0x9000);
  c.setTextDatum(middle_center);
  c.setTextColor(TFT_WHITE);
  char b[24];
  if (s.recording >= 0) {
    c.setFont(&fonts::lgfxJapanGothicP_28);
    snprintf(b, sizeof(b), "%.1f秒", s.recording);
    c.drawString(b, M, M);
    c.fillArc(M, M, RR + 30, RR + 4, -90, -90 + 360 * fminf(1, s.recording / s.most), TFT_RED);
  } else {
    c.setFont(&fonts::lgfxJapanGothicP_32);
    c.drawString("戻る", M, M);
  }

  if (s.has && s.recording < 0 && s.peaks) {
    for (int k = 0; k < RING; ++k) {
      const float d = -90 + 360.0f * k / RING;
      ray(d, RR + 2, RR + 4 + s.peaks[k] * 26 / 255, (float)k / RING <= s.where ? 0x07FF : 0x0C57);
    }
    // where it plays: one line, from the label over the ring
    const float a = (-90 + 360 * s.where) * (float)M_PI / 180, k = cosf(a), l = sinf(a);
    c.drawWideLine(M + k * (LABEL_R + 5), M + l * (LABEL_R + 5), M + k * (RR + 32), M + l * (RR + 32), 2, TFT_YELLOW);
  }
  const char* t = s.error ? s.error : s.recording >= 0 ? "録音中" : s.playing || s.touching ? nullptr
                : s.has ? "★ 録音　♥ 再生" : "★ を押しながら録音";
  if (t) {
    c.setFont(&fonts::lgfxJapanGothicP_24);
    const int w = marks::text(c, t, 0, 0, 0, 0, false) + 6;
    c.fillRoundRect(M - w / 2, M + 107, w, 30, 10, 0x18E3);
    marks::text(c, t, M, M + 122);
  }
}

}  // namespace discface
