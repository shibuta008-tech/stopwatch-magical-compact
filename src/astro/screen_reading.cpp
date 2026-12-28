// 鑑定文: 左右スワイプ（または♥/★ のボタン）でセクション切替、上下スワイプでスクロール
#include <cmath>

#include "prefectures.h"
#include "screens.h"

namespace screens {

using namespace ui;

namespace {

constexpr int kTextTop = 100;
constexpr int kTextBottom = 384;

int gIndex = 0;
TextView gView;
LovyanGFX* gGfx = nullptr;  // 折り返し計算用

void showSection(App& a, int i) {
  gIndex = i;
  gView.setText(*gGfx, a.sections[gIndex].body);
}

void enter(App& a, LovyanGFX& g) {
  gGfx = &g;
  // テキスト領域の上端・下端どちらでも欠けない幅
  int left = std::max(chordLeft(kTextTop, 24), chordLeft(kTextBottom, 24));
  gView.setArea(left, kTextTop, kW - 2 * left, kTextBottom - kTextTop);
  showSection(a, 0);
}

void next(App& a) {
  horo::vibrate(20);
  if (gIndex + 1 < static_cast<int>(a.sections.size())) showSection(a, gIndex + 1);
  else a.go(ScreenId::Home);
}

void prev(App& a) {
  horo::vibrate(15, 120);
  if (gIndex > 0) showSection(a, gIndex - 1);
  else a.go(ScreenId::Home);
}

void update(App& a, const InputState& in) {
  if (in.btnAHold) {
    a.go(ScreenId::Home);
    return;
  }
  if (in.btnBClick) return next(a);
  if (in.btnAClick) return prev(a);

  if (in.hasTouch && in.touch.wasFlicked()) {
    int dx = in.touch.distanceX();
    int dy = in.touch.distanceY();
    if (std::abs(dx) > 70 && std::abs(dx) > std::abs(dy) * 2) {
      return dx < 0 ? next(a) : prev(a);
    }
  }
  gView.update(in);
}

void draw(App& a, LovyanGFX& g) {
  const auto& s = a.sections[gIndex];
  drawCentered(g, horo::profileName(a.profile(), a.current), 30, kDim, fontSmall());
  drawCentered(g, s.title, 62, kGold, fontTitle());
  g.drawFastHLine(kCX - 60, 84, 120, kFaint);
  gView.draw(g);

  // ページ位置の点
  int n = static_cast<int>(a.sections.size());
  int spacing = 18;
  int x0 = kCX - (n - 1) * spacing / 2;
  for (int i = 0; i < n; ++i) {
    if (i == gIndex) g.fillCircle(x0 + i * spacing, 414, 5, kGold);
    else g.fillCircle(x0 + i * spacing, 414, 3, kFaint);
  }
  drawHint(g, "★ 前へ　♥ 次へ");
}

}  // namespace

const Screen kReading{enter, update, draw};

}  // namespace screens
