// 今日の運勢（トランジット）: 左右スワイプ（または♥/★ のボタン）でページ切替、上下スワイプでスクロール
//   ♥長押し: 時計合わせ / ★長押し: ホームへ
#include <cmath>
#include <cstdio>

#include "screens.h"
#include "transit_reading.h"

namespace screens {

using namespace ui;

namespace {

constexpr int kTextTop = 100;
constexpr int kTextBottom = 384;

int gIndex = 0;
TextView gView;
LovyanGFX* gGfx = nullptr;
std::string gDate;

void showSection(App& a, int i) {
  gIndex = i;
  gView.setText(*gGfx, a.transitSections[gIndex].body);
}

void enter(App& a, LovyanGFX& g) {
  gGfx = &g;
  gIndex = 0;
  if (!a.hasCurrent()) {
    a.go(ScreenId::Home);
    return;
  }
  LocalTime now;
  if (!horo::readClock(&now)) {
    a.afterClock = ScreenId::Transit;
    a.go(ScreenId::Clock);
    return;
  }
  bool needCompute = !a.transitValid || a.transit.year != now.year ||
                     a.transit.month != now.month || a.transit.day != now.day;
  if (needCompute) showBusy(g, "星の動きを計算中…");
  horo::ensureTodayTransit(a);
  char date[24];
  snprintf(date, sizeof date, "・%d/%d", now.month, now.day);
  gDate = horo::profileName(a.profile(), a.current) + date;
  int left = std::max(chordLeft(kTextTop, 24), chordLeft(kTextBottom, 24));
  gView.setArea(left, kTextTop, kW - 2 * left, kTextBottom - kTextTop);
  showSection(a, 0);
}

void next(App& a) {
  horo::vibrate(20);
  if (gIndex + 1 < static_cast<int>(a.transitSections.size())) showSection(a, gIndex + 1);
  else a.go(ScreenId::Home);
}

void prev(App& a) {
  horo::vibrate(15, 120);
  if (gIndex > 0) showSection(a, gIndex - 1);
  else a.go(ScreenId::Home);
}

void update(App& a, const InputState& in) {
  if (a.transitSections.empty()) return;
  if (in.btnAHold) {
    a.go(ScreenId::Home);
    return;
  }
  if (in.btnBHold) {
    horo::vibrate(40);
    a.afterClock = ScreenId::Transit;
    a.go(ScreenId::Clock);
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
  if (!a.transitValid || a.transitSections.empty()) return;
  const auto& s = a.transitSections[gIndex];
  drawCentered(g, gDate, 32, kDim, fontSmall());
  drawCentered(g, s.title, 64, kGold, fontTitle());
  g.drawFastHLine(kCX - 60, 86, 120, kFaint);
  gView.draw(g);

  int n = static_cast<int>(a.transitSections.size());
  int spacing = 18;
  int x0 = kCX - (n - 1) * spacing / 2;
  for (int i = 0; i < n; ++i) {
    if (i == gIndex) g.fillCircle(x0 + i * spacing, 414, 5, kAccent);
    else g.fillCircle(x0 + i * spacing, 414, 3, kFaint);
  }
  drawHint(g, "★ 前へ　♥ 次へ");
}

}  // namespace

const Screen kTransit{enter, update, draw};

}  // namespace screens
