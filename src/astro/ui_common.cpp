#include "ui_common.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "chart.h"
#include "fill_font.h"

namespace ui {

int chordLeft(int y, int margin) {
  int dy = y - kCY;
  int sq = kR * kR - dy * dy;
  if (sq <= 0) return kCX;
  return kCX - static_cast<int>(std::sqrt(static_cast<float>(sq))) + margin;
}

int chordRight(int y, int margin) { return kW - chordLeft(y, margin); }

namespace {

// IPAゴシック（JIS第1水準まで）にない字（「蠍」など第2水準の漢字）を efont で補う
struct FallbackFont : public lgfx::IFont {
  const lgfx::U8g2font* primary;
  const lgfx::U8g2font* fallback;
  constexpr FallbackFont(const lgfx::U8g2font* p, const lgfx::U8g2font* f)
      : primary(p), fallback(f) {}

  // 描画では updateFontMetric → drawChar の順に呼ばれるので、直前に補った字を覚えておく
  mutable uint16_t lastFallback = 0;

  font_type_t getType() const override { return primary->getType(); }
  void getDefaultMetric(lgfx::FontMetrics* m) const override { primary->getDefaultMetric(m); }
  bool updateFontMetric(lgfx::FontMetrics* m, uint16_t c) const override {
    // updateFontMetric はその字があるときだけ true を返す
    if (primary->updateFontMetric(m, c)) return true;
    if (c >= 0x100 && fallback->updateFontMetric(m, c)) {
      lastFallback = c;
      return true;
    }
    return primary->updateFontMetric(m, c);
  }
  size_t drawChar(lgfx::LGFXBase* gfx, int32_t x, int32_t y, uint16_t c,
                  const lgfx::TextStyle* style, lgfx::FontMetrics* m,
                  int32_t& filled_x) const override {
    if (c == 0 || c != lastFallback) return primary->drawChar(gfx, x, y, c, style, m, filled_x);
    // efont の字は 24px の 1 種類だけなので、行の真ん中に合わせて描く
    lgfx::FontMetrics fm, line;
    fallback->getDefaultMetric(&fm);
    fallback->updateFontMetric(&fm, c);
    primary->getDefaultMetric(&line);
    int32_t shift = static_cast<int32_t>((line.height - fm.height) / 2 * style->size_y);
    return fallback->drawChar(gfx, x, y + shift, c, style, &fm, filled_x);
  }
};

const lgfx::U8g2font kFill{FILL_FONT};  // ★☆蠍 だけの efont（tools/astro_font.py）
const FallbackFont kSmall{&fonts::lgfxJapanGothicP_20, &kFill};
const FallbackFont kBody{&fonts::lgfxJapanGothic_24, &kFill};
const FallbackFont kTitle{&fonts::lgfxJapanGothicP_28, &kFill};
const FallbackFont kLarge{&fonts::lgfxJapanGothicP_40, &kFill};

}  // namespace

const lgfx::IFont* fontSmall() { return &kSmall; }
const lgfx::IFont* fontBody() { return &kBody; }
const lgfx::IFont* fontTitle() { return &kTitle; }
const lgfx::IFont* fontLarge() { return &kLarge; }

namespace {

int utf8Len(unsigned char c) {
  if (c < 0x80) return 1;
  if ((c >> 5) == 0x6) return 2;
  if ((c >> 4) == 0xE) return 3;
  if ((c >> 3) == 0x1E) return 4;
  return 1;
}

bool isNoLineStart(const std::string& ch) {
  static const char* const kChars[] = {"、", "。", "，", "．", "」", "』", "）", "！", "？",
                                       "ー", "ゃ", "ゅ", "ょ", "っ", "ャ", "ュ", "ョ", "ッ", "・", "°"};
  for (const char* c : kChars)
    if (ch == c) return true;
  return false;
}

}  // namespace

std::vector<std::string> wrapText(LovyanGFX& g, const std::string& text, int width) {
  std::vector<std::string> lines;
  std::string line;
  int lineW = 0;
  size_t i = 0;
  while (i < text.size()) {
    int n = utf8Len(static_cast<unsigned char>(text[i]));
    std::string ch = text.substr(i, n);
    i += n;
    if (ch == "\n") {
      lines.push_back(line);
      line.clear();
      lineW = 0;
      continue;
    }
    int cw = g.textWidth(ch.c_str());
    if (lineW + cw > width && !line.empty() && !isNoLineStart(ch)) {
      lines.push_back(line);
      line.clear();
      lineW = 0;
    }
    line += ch;
    lineW += cw;
  }
  if (!line.empty()) lines.push_back(line);
  return lines;
}

void drawCentered(LovyanGFX& g, const std::string& s, int y, uint16_t color,
                  const lgfx::IFont* font) {
  g.setFont(font);
  g.setTextColor(color);
  g.setTextDatum(textdatum_t::middle_center);
  g.drawString(s.c_str(), kCX, y);
  g.setTextDatum(textdatum_t::top_left);
}

namespace {

void paintSky(LovyanGFX& g) {
  // 上 (4,8,30) → 下 (18,34,78)。RGB565 の段差が帯に見えないよう、4x4 の網目で混ぜる
  static constexpr uint8_t kMesh[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  for (int y = 0; y < kH; ++y) {
    const int r = (4 * kH + 14 * y) * 16 / kH, gr = (8 * kH + 26 * y) * 16 / kH, b = (30 * kH + 48 * y) * 16 / kH;
    uint16_t c[4];
    for (int k = 0; k < 4; ++k) {
      const int m = kMesh[y & 3][k];
      c[k] = rgb((r + m * 8) / 16, (gr + m * 4) / 16, (b + m * 8) / 16);
    }
    g.drawFastHLine(0, y, kW, c[0]);
    for (int k = 1; k < 4; ++k) {
      if (c[k] == c[0]) continue;
      for (int x = k; x < kW; x += 4) g.drawPixel(x, y, c[k]);
    }
  }
  // 星: 位置は固定。文字の邪魔にならないよう暗めで少なめ
  uint32_t seed = 20261108;
  for (int i = 0; i < 70; ++i) {
    seed = seed * 1664525u + 1013904223u;
    int x = static_cast<int>((seed >> 8) % kW);
    seed = seed * 1664525u + 1013904223u;
    int y = static_cast<int>((seed >> 8) % kH);
    seed = seed * 1664525u + 1013904223u;
    int b = 70 + static_cast<int>((seed >> 8) % 90);
    int dx = x - kCX, dy = y - kCY;
    if (dx * dx + dy * dy > (kR - 4) * (kR - 4)) continue;
    g.drawPixel(x, y, rgb(b, b, b + 40));
    if (i % 9 == 0) {  // ときどき少し大きい星
      uint16_t dim = rgb(b / 2, b / 2, b / 2 + 30);
      g.drawPixel(x - 1, y, dim);
      g.drawPixel(x + 1, y, dim);
      g.drawPixel(x, y - 1, dim);
      g.drawPixel(x, y + 1, dim);
    }
  }
}

}  // namespace

void drawBackground(LovyanGFX& g) {
  // 一度だけ描いて取っておき、毎回写す
  static M5Canvas sky;
  static bool kept = false;
  if (!kept) {
    sky.setColorDepth(16);
    sky.setPsram(true);
    if (!sky.createSprite(kW, kH)) {
      paintSky(g);
      return;
    }
    paintSky(sky);
    kept = true;
  }
  sky.pushSprite(&g, 0, 0);
}

void showBusy(LovyanGFX& g, const char* message) {
  drawBackground(g);
  drawZodiacRing(g, 214, kFaint);
  drawCentered(g, message, kCY, kGold, fontTitle());
  horo::present(g);
}

void drawHint(LovyanGFX& g, const char* s, int y) {
  g.setFont(fontSmall());
  g.setTextColor(kDim);
  marks::text(g, s, kCX, y);
  g.setTextDatum(textdatum_t::top_left);
}

void drawButton(LovyanGFX& g, const Button& b, bool pressed) {
  g.fillSmoothRoundRect(b.x, b.y, b.w, b.h, b.h / 2, b.primary ? kGold : kFaint);
  g.fillSmoothRoundRect(b.x + 2, b.y + 2, b.w - 4, b.h - 4, b.h / 2 - 2,
                        pressed ? kButtonHi : (b.primary ? kPrimary : kButton));
  g.setFont(fontBody());
  g.setTextColor(b.primary ? TFT_WHITE : kText);
  marks::text(g, b.label.c_str(), b.x + b.w / 2, b.y + b.h / 2 + 1);
  g.setTextDatum(textdatum_t::top_left);
}

bool clicked(const InputState& in, const Button& b) {
  return in.hasTouch && in.touch.wasClicked() && b.hit(in.touch.x, in.touch.y);
}

bool pressing(const InputState& in, const Button& b) {
  return in.hasTouch && in.touch.isPressed() && !in.touch.isDragging() &&
         b.hit(in.touch.x, in.touch.y);
}

// ── TextView ────────────────────────────────────────────

void TextView::setText(LovyanGFX& g, const std::string& text) {
  g.setFont(fontBody());
  lineHeight_ = g.fontHeight() + 10;
  lines_ = wrapText(g, text, w_);
  scrollToTop();
}

int TextView::maxScroll() const {
  int total = static_cast<int>(lines_.size()) * lineHeight_;
  return total > h_ ? total - h_ + lineHeight_ / 2 : 0;
}

void TextView::update(const InputState& in) {
  if (in.hasTouch && in.touch.isPressed() && in.touch.base_y >= y_ && in.touch.base_y < y_ + h_) {
    if (in.touch.isDragging() || in.touch.isFlicking()) {
      // 縦方向の動きが大きいときだけスクロール（横スワイプはページ送りに使う）
      if (std::abs(in.touch.distanceY()) > std::abs(in.touch.distanceX())) {
        scroll_ -= in.touch.deltaY();
        velocity_ = -in.touch.deltaY();
        dragging_ = true;
      }
    }
  } else {
    dragging_ = false;
    scroll_ += velocity_;
    velocity_ *= 0.9f;
    if (std::fabs(velocity_) < 0.3f) velocity_ = 0;
  }
  float mx = static_cast<float>(maxScroll());
  if (scroll_ < 0) scroll_ = 0, velocity_ = 0;
  if (scroll_ > mx) scroll_ = mx, velocity_ = 0;
}

void TextView::draw(LovyanGFX& g) {
  g.setClipRect(x_, y_, w_, h_);
  g.setFont(fontBody());
  g.setTextDatum(textdatum_t::top_left);
  int first = static_cast<int>(scroll_) / lineHeight_;
  for (int i = first; i < static_cast<int>(lines_.size()); ++i) {
    int y = y_ + i * lineHeight_ - static_cast<int>(scroll_);
    if (y > y_ + h_) break;
    const std::string& s = lines_[i];
    uint16_t color = kText;
    if (s.rfind("■", 0) == 0 || s.rfind("◆", 0) == 0) color = kGold;
    else if (s.rfind("※", 0) == 0) color = kDim;
    g.setTextColor(color);
    g.drawString(s.c_str(), x_, y);
  }
  g.clearClipRect();

  // スクロールバー（右側の円弧に沿わせず、内側に細く）
  int mx = maxScroll();
  if (mx > 0) {
    int barH = h_ * h_ / (h_ + mx);
    int barY = y_ + static_cast<int>((h_ - barH) * (scroll_ / mx));
    g.fillRoundRect(x_ + w_ + 8, barY, 4, barH, 2, kFaint);
  }
}

// ── DrumPicker ──────────────────────────────────────────

void DrumPicker::setItems(const std::vector<std::string>& items, int index) {
  items_ = items;
  offset_ = 0;
  velocity_ = 0;
  setIndex(index);
}

void DrumPicker::setIndex(int i) {
  if (items_.empty()) {
    index_ = 0;
    return;
  }
  if (i < 0) i = 0;
  if (i >= static_cast<int>(items_.size())) i = static_cast<int>(items_.size()) - 1;
  index_ = i;
}

void DrumPicker::step(int delta) {
  int before = index_;
  setIndex(index_ + delta);
  if (index_ == before) {  // 端に到達
    offset_ = 0;
    velocity_ = 0;
  }
}

void DrumPicker::update(const InputState& in) {
  const auto& t = in.touch;
  bool inRange = in.hasTouch && t.base_y >= top_ && t.base_y < bottom_;
  if (inRange && t.isPressed()) {
    if (t.wasPressed()) {
      moved_ = false;
      velocity_ = 0;
    }
    if (t.isDragging() || t.isFlicking()) {
      offset_ += t.deltaY();
      velocity_ = t.deltaY();
      dragging_ = true;
      moved_ = true;
    }
  } else {
    if (inRange && t.wasClicked() && !moved_) {
      // 上下の項目をタップしたら1つずつ動かす
      int center = (top_ + bottom_) / 2;
      if (t.y < center - kItemH / 2) step(-1);
      else if (t.y > center + kItemH / 2) step(+1);
    }
    dragging_ = false;
    if (std::fabs(velocity_) > 0.5f) {
      offset_ += velocity_;
      velocity_ *= 0.93f;
    } else {
      velocity_ = 0;
      offset_ *= 0.6f;  // 中央へ吸着
      if (std::fabs(offset_) < 0.5f) offset_ = 0;
    }
  }
  // 1項目分ずれたら選択を進める（下へドラッグ = 前の値）
  while (offset_ > kItemH / 2.0f) {
    offset_ -= kItemH;
    step(-1);
  }
  while (offset_ < -kItemH / 2.0f) {
    offset_ += kItemH;
    step(+1);
  }
}

void DrumPicker::draw(LovyanGFX& g, int centerY) {
  g.fillRoundRect(kCX - 140, centerY - kItemH / 2, 280, kItemH, 14, kPicker);
  g.setTextDatum(textdatum_t::middle_center);
  for (int k = -3; k <= 3; ++k) {
    int i = index_ + k;
    if (i < 0 || i >= static_cast<int>(items_.size())) continue;
    int y = centerY + k * kItemH + static_cast<int>(offset_);
    if (y < top_ + 14 || y > bottom_ + 20) continue;
    bool center = std::abs(y - centerY) < kItemH / 2;
    g.setFont(center ? fontLarge() : fontTitle());
    int dist = std::abs(y - centerY);
    uint8_t v = static_cast<uint8_t>(std::max(60, 230 - dist));
    g.setTextColor(center ? kGold : rgb(v, v, v + 20 > 255 ? 255 : v + 20));
    g.drawString(items_[i].c_str(), kCX, y);
  }
  g.setTextDatum(textdatum_t::top_left);
}

void drawZodiacRing(LovyanGFX& g, int radius, uint16_t color, int bottom) {
  g.setFont(fontSmall());
  g.setTextColor(color);
  g.setTextDatum(textdatum_t::middle_center);
  for (int i = 0; i < 12; ++i) {
    float a = (180.0f - i * 30.0f - 15.0f) * static_cast<float>(M_PI) / 180.0f;
    int x = kCX + static_cast<int>(radius * std::cos(a));
    int y = kCY - static_cast<int>(radius * std::sin(a));
    if (y < bottom) g.drawString(astro::signKanji(i), x, y);
  }
  g.setTextDatum(textdatum_t::top_left);
}

}  // namespace ui
