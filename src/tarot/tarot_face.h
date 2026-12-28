// The tarot's pictures on the round screen. Also drawn on the Mac (tools/preview).
#pragma once
#include <M5GFX.h>
#include <math.h>
#include <string.h>

#include <vector>

#include "../marks.h"
#include "tarot.h"

namespace tarotface {

using namespace tarot;
static constexpr int SIZE = 466, M = SIZE / 2;
static constexpr int CARD_Y = 214;                   // the card's middle
static constexpr int ROW_W = 330, ROW_H = 76, ROW_GAP = 14;
static constexpr int PAGE_W = 336, PAGE_TOP = 84, PAGE_BOTTOM = 392;  // what of the page is seen between
static constexpr int LINE = 36;

inline uint16_t rgb(int r, int g, int b) { return lgfx::color565(r, g, b); }
inline uint16_t gold() { return rgb(240, 200, 120); }
inline uint16_t grey() { return rgb(176, 180, 190); }
inline uint16_t night() { return rgb(28, 22, 72); }
inline uint16_t dim() { return rgb(70, 66, 112); }

inline int rowY(int i) { return 246 + (i - 1) * (ROW_H + ROW_GAP); }
inline int rowAt(int x, int y) {
  if (x < M - ROW_W / 2 || x > M + ROW_W / 2) return -1;
  for (int i = 0; i < SPREADS; ++i) if (abs(y - rowY(i)) <= (ROW_H + ROW_GAP) / 2) return i;
  return -1;
}

// ---- the texts, broken into lines
struct Line { const char* s; int n; uint8_t kind; };  // kind 0: text, 1: place, 2: card's name, 3: gap
struct Page {
  std::vector<Line> lines;
  int height() const {
    int h = 0;
    for (const Line& l : lines) h += l.kind == 3 ? LINE / 2 : LINE;
    return h;
  }
  int most() const { const int h = height() - (PAGE_BOTTOM - PAGE_TOP); return h > 0 ? h : 0; }  // how far it scrolls
};

inline int letter(const char* s) {  // bytes of one UTF-8 letter
  const uint8_t c = (uint8_t)*s;
  return c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
}
inline bool notFirst(const char* s) {  // may not begin a line
  static constexpr const char* NO[] = { "、", "。", "」", "』", "）", "・", "ー", "！", "？", "ょ", "ゃ", "ゅ", "っ", "ッ", "ャ", "ュ", "ョ", "ァ", "ィ", "ェ", "ォ" };
  for (const char* n : NO) if (!strncmp(s, n, 3)) return true;
  return false;
}
inline void wrap(M5Canvas& c, Page& p, const char* s, uint8_t kind) {
  c.setFont(&fonts::lgfxJapanGothic_24);
  char b[8];
  const char* from = s;
  const char* last = s;  // the letter before s
  int w = 0;
  while (*s) {
    const int n = letter(s);
    memcpy(b, s, n);
    b[n] = 0;
    const int lw = c.textWidth(b);
    if (w + lw > PAGE_W && s > from) {
      const char* cut = notFirst(s) && last > from ? last : s;
      p.lines.push_back({ from, (int)(cut - from), kind });
      from = cut;
      w = cut == s ? 0 : lw;  // (the letters of this font are equally wide)
    }
    w += lw;
    last = s;
    s += n;
  }
  if (s > from) p.lines.push_back({ from, (int)(s - from), kind });
}
inline Page layout(M5Canvas& c, const Spread& sp, const Reading& r) {
  Page p;
  for (int i = 0; i < sp.cards; ++i) {
    const Card& k = CARD[r.card[i]];
    const Side& d = k.side[r.reversed[i]];
    if (i) p.lines.push_back({ "", 0, 3 });
    if (sp.cards > 1) p.lines.push_back({ sp.place[i], (int)strlen(sp.place[i]), 1 });
    p.lines.push_back({ k.name, (int)strlen(k.name), (uint8_t)(r.reversed[i] ? 5 : 4) });
    if (sp.cards == 1) {
      p.lines.push_back({ "", 0, 3 });
      p.lines.push_back({ "いまの状況", (int)strlen("いまの状況"), 1 });
    }
    wrap(c, p, d.text[sp.text[i]], 0);
    if (sp.cards == 1) {
      p.lines.push_back({ "", 0, 3 });
      p.lines.push_back({ "アドバイス", (int)strlen("アドバイス"), 1 });
      wrap(c, p, d.text[ADVICE], 0);
    }
  }
  return p;
}

// ---- the cards
inline void makeBack(M5Canvas& b) {  // b: ART_W_MAX x ART_H
  const int w = b.width(), h = b.height(), cx = w / 2, cy = h / 2;
  const uint16_t line = rgb(96, 82, 168);
  b.fillScreen(night());
  for (int i = -h; i < w; i += 20) { b.drawLine(i, 0, i + h, h, rgb(48, 40, 104)); b.drawLine(i, h, i + h, 0, rgb(48, 40, 104)); }
  b.drawRect(0, 0, w, h, gold());
  b.drawRect(1, 1, w - 2, h - 2, gold());
  b.drawRect(8, 8, w - 16, h - 16, line);
  b.fillSmoothCircle(cx, cy, 50, gold());
  b.fillSmoothCircle(cx, cy, 47, night());
  for (int i = 0; i < 16; ++i) {  // a sun
    const float a = i * (float)M_PI / 8, r = i & 1 ? 32 : 43, d = 0.17f;
    b.fillTriangle(cx + r * cosf(a), cy + r * sinf(a), cx + 20 * cosf(a - d), cy + 20 * sinf(a - d), cx + 20 * cosf(a + d), cy + 20 * sinf(a + d), gold());
  }
  b.fillSmoothCircle(cx, cy, 17, gold());
  b.fillSmoothCircle(cx + 6, cy - 3, 13, night());
  for (int y : { 44, h - 44 }) for (int k = 0; k < 4; ++k) {
    const float a = k * (float)M_PI / 2;
    b.fillTriangle(cx + 15 * cosf(a), y + 15 * sinf(a), cx + 4 * cosf(a + 1.57f), y + 4 * sinf(a + 1.57f), cx + 4 * cosf(a - 1.57f), y + 4 * sinf(a - 1.57f), gold());
  }
}
// The picture of a card, turned round when it is reversed. blob: assets/tarot.bin
inline bool loadArt(M5Canvas& a, const uint8_t* blob, int card, bool reversed) {
  const Card& k = CARD[card];
  a.fillScreen(marks::BACK);
  const int x = (a.width() - k.w) / 2;
  if (!a.drawJpg(blob + k.at, k.size, x, 0)) return false;
  a.drawRect(x, 0, k.w, ART_H, gold());
  if (reversed) {
    uint16_t* p = (uint16_t*)a.getBuffer();
    for (int i = 0, j = a.width() * a.height() - 1; i < j; ++i, --j) { const uint16_t t = p[i]; p[i] = p[j]; p[j] = t; }
  }
  return true;
}

inline void hint(M5Canvas& c, const char* s) {
  c.setFont(&fonts::lgfxJapanGothicP_20);
  c.setTextColor(grey());
  marks::text(c, s, M, 437);
}

inline void home(M5Canvas& c, int cur) {
  c.fillScreen(marks::BACK);
  c.setTextDatum(middle_center);
  c.setFont(&fonts::lgfxJapanGothicP_32);
  c.setTextColor(gold());
  c.drawString("タロット占い", M, 76);
  for (int i = 0; i < SPREADS; ++i) {
    const int y = rowY(i), n = SPREAD[i].cards;
    c.fillSmoothRoundRect(M - ROW_W / 2, y - ROW_H / 2, ROW_W, ROW_H, 24, i == cur ? gold() : dim());
    if (i == cur) c.fillSmoothRoundRect(M - ROW_W / 2 + 4, y - ROW_H / 2 + 4, ROW_W - 8, ROW_H - 8, 20, dim());
    for (int k = 0; k < n; ++k) {
      const int x = M - 96 + (int)((k - (n - 1) / 2.0f) * 28);
      c.fillSmoothRoundRect(x - 12, y - 20, 24, 40, 4, gold());
      c.fillSmoothRoundRect(x - 10, y - 18, 20, 36, 3, night());
      c.fillSmoothCircle(x, y, 4, gold());
    }
    c.setTextColor(TFT_WHITE);
    c.setTextDatum(middle_left);
    c.drawString(SPREAD[i].name, M - 34, y);
    c.setTextDatum(middle_center);
  }
  hint(c, "★ メニュー　♥ 占う");
}

// t: 0..1
inline void shuffle(M5Canvas& c, M5Canvas& back, float t) {
  c.fillScreen(marks::BACK);
  const float way = sinf(t * (float)M_PI);  // apart, and together again
  for (int i = 0; i < 6; ++i) {
    const float a = t * 4 * (float)M_PI + i * (float)M_PI / 3;
    back.pushRotateZoom(&c, M + way * 92 * cosf(a), CARD_Y + way * 46 * sinf(a), way * 24 * sinf(a * 1.5f), 0.62f, 0.62f);
  }
  c.setFont(&fonts::lgfxJapanGothicP_28);
  c.setTextDatum(middle_center);
  c.setTextColor(gold());
  c.drawString("シャッフル中", M, 392);
}

// side: the picture shown (the card's, or the back). wide: 0..1, narrower while it turns
inline void show(M5Canvas& c, const Flow& f, M5Canvas& side, bool open, float wide = 1) {
  const Spread& sp = f.now();
  const Card& k = CARD[f.reading.card[f.pos]];
  const bool rev = f.reading.reversed[f.pos];
  c.fillScreen(marks::BACK);
  c.setTextDatum(middle_center);
  c.setFont(&fonts::lgfxJapanGothicP_28);
  c.setTextColor(gold());
  c.drawString(sp.place[f.pos], M, 42);
  if (wide > 0.99f) side.pushSprite(&c, M - side.width() / 2, CARD_Y - ART_H / 2);
  else if (wide > 0.02f) side.pushRotateZoom(&c, M, CARD_Y, 0, wide, 1);
  for (int i = 0; sp.cards > 1 && i < sp.cards; ++i)
    c.fillSmoothCircle(M + 150, CARD_Y + (int)((i - (sp.cards - 1) / 2.0f) * 24), i == f.pos ? 7 : 4, i == f.pos ? gold() : grey());
  if (!open) {
    c.setTextColor(TFT_WHITE);
    c.drawString("タップでめくる", M, 390);
  } else if (wide > 0.99f) {
    char b[64];
    snprintf(b, sizeof(b), "%s（%s）", k.name, rev ? "逆" : "正");
    c.setTextColor(TFT_WHITE);
    if (c.textWidth(b) > 340) c.setFont(&fonts::lgfxJapanGothicP_24);
    c.drawString(b, M, 378);
    c.setFont(&fonts::lgfxJapanGothicP_24);
    c.setTextColor(gold());
    c.drawString(k.side[rev].keyword, M, 409);
  }
  hint(c, f.pos + 1 < sp.cards || !open ? "★ 戻る　♥ 次へ" : "★ 戻る　♥ 解説");
}

inline void page(M5Canvas& c, const Page& p, int scroll) {
  c.fillScreen(marks::BACK);
  c.setClipRect(0, PAGE_TOP, SIZE, PAGE_BOTTOM - PAGE_TOP);
  c.setTextDatum(top_left);
  c.setFont(&fonts::lgfxJapanGothic_24);
  int y = PAGE_TOP - scroll;
  const int x = M - PAGE_W / 2;
  for (const Line& l : p.lines) {
    if (l.kind == 3) { y += LINE / 2; continue; }
    if (y > PAGE_TOP - LINE && y < PAGE_BOTTOM) {
      char b[160];
      snprintf(b, sizeof(b), l.kind >= 4 ? "%.*s（%s）" : "%.*s", l.n, l.s, l.kind == 5 ? "逆位置" : "正位置");
      c.setTextColor(l.kind == 1 ? gold() : l.kind >= 4 ? rgb(120, 220, 205) : (uint16_t)TFT_WHITE);
      c.drawString(b, x, y + 5);
    }
    y += LINE;
  }
  c.clearClipRect();
  c.setFont(&fonts::lgfxJapanGothicP_28);
  c.setTextDatum(middle_center);
  c.setTextColor(gold());
  c.drawString("解説", M, 46);
  if (p.most() > 0) {  // where it is
    const int h = PAGE_BOTTOM - PAGE_TOP, bar = h * h / p.height();
    c.fillRoundRect(M + PAGE_W / 2 + 22, PAGE_TOP + 40, 5, h - 80, 2, dim());
    c.fillRoundRect(M + PAGE_W / 2 + 22, PAGE_TOP + 40 + (h - 80 - bar * (h - 80) / h) * scroll / p.most(), 5, bar * (h - 80) / h, 2, grey());
    if (scroll < p.most()) c.fillTriangle(M - 9, 401, M + 9, 401, M, 410, grey());
  }
  hint(c, "★ 戻る　♥ 終わる");
}

}  // namespace tarotface
