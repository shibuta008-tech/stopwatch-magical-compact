#pragma once
// 丸型 466x466 AMOLED 向けの共通部品

#include <M5GFX.h>

#include <string>
#include <vector>

#include "../marks.h"
#include "horo.h"

namespace ui {

// ── 画面寸法 ───────────────────────────────────────────
constexpr int kW = 466;
constexpr int kH = 466;
constexpr int kCX = 233;
constexpr int kCY = 233;
constexpr int kR = 233;

// 丸画面で高さ y の行に使える左右の端（余白 margin 込み）
int chordLeft(int y, int margin = 16);
int chordRight(int y, int margin = 16);

// ── 色（RGB565）。背景は元の「星読み」と同じ夜空（drawBackground）、飾りはケースの金とピンク
constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
constexpr uint16_t kBg = rgb(10, 20, 52);        // 夜空の代表色（区切り線などに使う）
constexpr uint16_t kText = rgb(235, 232, 245);
constexpr uint16_t kDim = rgb(164, 166, 192);
constexpr uint16_t kFaint = rgb(76, 88, 136);
constexpr uint16_t kGold = rgb(240, 200, 110);
constexpr uint16_t kAccent = rgb(250, 176, 206);
constexpr uint16_t kToday = rgb(140, 200, 255);   // 今日の星
constexpr uint16_t kButton = rgb(34, 48, 102);
constexpr uint16_t kButtonHi = rgb(160, 40, 96);
constexpr uint16_t kPrimary = rgb(112, 26, 66);
constexpr uint16_t kPicker = rgb(68, 40, 92);
constexpr uint16_t kHarmony = rgb(90, 150, 255);
constexpr uint16_t kTension = rgb(255, 95, 95);
// エレメント色（火・地・風・水）
constexpr uint16_t kElementColor[4] = {rgb(150, 45, 40), rgb(60, 110, 50), rgb(150, 125, 40),
                                       rgb(40, 75, 150)};

// ── フォント ───────────────────────────────────────────
const lgfx::IFont* fontSmall();   // 20px
const lgfx::IFont* fontBody();    // 24px
const lgfx::IFont* fontTitle();   // 28px
const lgfx::IFont* fontLarge();   // 40px

// ── 文字列 ─────────────────────────────────────────────
// 幅 width に収まるように折り返す（"\n" で強制改行、句読点は行頭に来ないよう調整）
std::vector<std::string> wrapText(LovyanGFX& g, const std::string& text, int width);

void drawCentered(LovyanGFX& g, const std::string& s, int y, uint16_t color,
                  const lgfx::IFont* font);

// ボタンの働き（★ と ♥ の印つき）を画面の下に小さく
void drawHint(LovyanGFX& g, const char* s, int y = 438);

// 濃いグレーの背景と、かすかな星
// 夜空の背景（上が濃紺、下がやや明るい青のグラデーションと、かすかな星）
void drawBackground(LovyanGFX& g);

// 時間のかかる処理の前に「計算中」を即座に表示する（g は画面用スプライト）
void showBusy(LovyanGFX& g, const char* message);

// ── ボタン ─────────────────────────────────────────────
struct Button {
  int x, y, w, h;
  std::string label;
  bool primary;
  bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  // タッチ判定は見た目より少し広く取る（隣のボタンとの間隔 8px 以上を前提に上下左右 4px）
  bool hit(int px, int py) const {
    return px >= x - 4 && px < x + w + 4 && py >= y - 4 && py < y + h + 4;
  }
};

void drawButton(LovyanGFX& g, const Button& b, bool pressed);

// タッチが離された（クリックされた）位置がボタン内か
bool clicked(const InputState& in, const Button& b);
bool pressing(const InputState& in, const Button& b);

// ── 縦スクロールするテキスト ─────────────────────────────
class TextView {
 public:
  void setArea(int x, int y, int w, int h) { x_ = x, y_ = y, w_ = w, h_ = h; }
  void setText(LovyanGFX& g, const std::string& text);
  void update(const InputState& in);
  void draw(LovyanGFX& g);
  void scrollToTop() { scroll_ = 0, velocity_ = 0; }
  bool dragging() const { return dragging_; }

 private:
  int maxScroll() const;
  int x_ = 0, y_ = 0, w_ = 0, h_ = 0;
  int lineHeight_ = 34;
  std::vector<std::string> lines_;
  float scroll_ = 0;
  float velocity_ = 0;
  bool dragging_ = false;
};

// ── ドラム式ピッカー ─────────────────────────────────────
class DrumPicker {
 public:
  void setItems(const std::vector<std::string>& items, int index);
  void update(const InputState& in);
  void draw(LovyanGFX& g, int centerY);
  int index() const { return index_; }
  void setIndex(int i);
  // ピッカーの操作範囲（y 座標）
  void setTouchRange(int top, int bottom) { top_ = top, bottom_ = bottom; }

 private:
  void step(int delta);
  std::vector<std::string> items_;
  int index_ = 0;
  float offset_ = 0;  // ドラッグ中のずれ（px）
  float velocity_ = 0;
  bool dragging_ = false;
  bool moved_ = false;
  int top_ = 110, bottom_ = 360;
  static constexpr int kItemH = 62;
};

// 外周に12星座の漢字を並べた飾り（bottom より下は省く）
void drawZodiacRing(LovyanGFX& g, int radius, uint16_t color, int bottom = kH);

}  // namespace ui
