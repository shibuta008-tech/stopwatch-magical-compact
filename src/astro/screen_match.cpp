// 相性占い: 今の人と、選んだメンバーの相性
//   相手が1人だけなら選ぶ画面は飛ばす。登録が1人だけなら登録をうながす
//   結果: 左右スワイプ（または♥/★ のボタン）でページ切替、上下スワイプでスクロール、★長押しでホームへ
#include <cmath>
#include <cstdio>

#include "screens.h"

namespace screens {

using namespace ui;

namespace {

enum class Mode { NeedMore, Pick, Result };

constexpr int kTextTop = 100;
constexpr int kTextBottom = 384;
constexpr int kRowX = 74;
constexpr int kRowW = 320;
constexpr int kRowH = 54;
constexpr int kRowTop = 124;
constexpr int kRowStep = 62;

Mode gMode = Mode::Pick;
bool gSkippedPick = false;          // 相手が1人だけで選ぶ画面を飛ばした
int gOthers[kMaxProfiles];          // 選べる相手（profiles の番号）
int gOtherCount = 0;
int gSunSign[kMaxProfiles];
int gIndex = 0;
TextView gView;
LovyanGFX* gGfx = nullptr;

Button gMembers{90, 330, 140, 50, "メンバー", true};
Button gNeedBack{238, 330, 140, 50, "★ 戻る", false};
Button gPickBack{164, 376, 140, 46, "★ 戻る", false};

Button rowButton(int i) { return Button{kRowX, kRowTop + i * kRowStep, kRowW, kRowH, "", false}; }

void showSection(App& a, int i) {
  gIndex = i;
  gView.setText(*gGfx, a.synastrySections[gIndex].body);
}

void showResult(App& a, int slot) {
  horo::computeSynastry(a, slot);
  if (!a.synastryValid) {
    a.go(ScreenId::Home);
    return;
  }
  gMode = Mode::Result;
  showSection(a, 0);
}

void enter(App& a, LovyanGFX& g) {
  gGfx = &g;
  if (!a.hasCurrent()) {
    a.go(ScreenId::Home);
    return;
  }
  int left = std::max(chordLeft(kTextTop, 24), chordLeft(kTextBottom, 24));
  gView.setArea(left, kTextTop, kW - 2 * left, kTextBottom - kTextTop);

  gOtherCount = 0;
  for (int i = 0; i < kMaxProfiles; ++i) {
    if (i == a.current || !a.profiles[i].valid) continue;
    gSunSign[gOtherCount] = horo::chartFor(a.profiles[i]).body[astro::SUN].sign;
    gOthers[gOtherCount++] = i;
  }
  gSkippedPick = gOtherCount == 1;
  if (gOtherCount == 0) gMode = Mode::NeedMore;
  else if (gSkippedPick) showResult(a, gOthers[0]);
  else gMode = Mode::Pick;
}

void backFromResult(App& a) {
  horo::vibrate(15, 120);
  if (gSkippedPick) a.go(ScreenId::Home);
  else gMode = Mode::Pick;
}

void next(App& a) {
  horo::vibrate(20);
  if (gIndex + 1 < static_cast<int>(a.synastrySections.size())) showSection(a, gIndex + 1);
  else a.go(ScreenId::Home);
}

void prev(App& a) {
  if (gIndex > 0) {
    horo::vibrate(15, 120);
    showSection(a, gIndex - 1);
  } else {
    backFromResult(a);
  }
}

void updateResult(App& a, const InputState& in) {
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

void update(App& a, const InputState& in) {
  switch (gMode) {
    case Mode::NeedMore:
      if (clicked(in, gMembers) || in.btnBClick) {
        horo::vibrate(25);
        a.go(ScreenId::Members);
      } else if (clicked(in, gNeedBack) || in.btnAClick) {
        horo::vibrate(15, 120);
        a.go(ScreenId::Home);
      }
      break;

    case Mode::Pick:
      if (clicked(in, gPickBack) || in.btnAClick) {
        horo::vibrate(15, 120);
        a.go(ScreenId::Home);
        return;
      }
      for (int i = 0; i < gOtherCount; ++i) {
        if (!clicked(in, rowButton(i))) continue;
        horo::vibrate(25);
        showResult(a, gOthers[i]);
        return;
      }
      break;

    case Mode::Result:
      if (!a.synastryValid || a.synastrySections.empty()) return;
      updateResult(a, in);
      break;
  }
}

void drawRow(App& a, LovyanGFX& g, int i) {
  Button b = rowButton(i);
  const Profile& p = a.profiles[gOthers[i]];
  g.fillRoundRect(b.x, b.y, b.w, b.h, 14, kButton);
  g.drawRoundRect(b.x, b.y, b.w, b.h, 14, kFaint);
  int cy = b.y + b.h / 2;
  g.setFont(fontBody());
  g.setTextColor(kText);
  g.setTextDatum(textdatum_t::middle_left);
  g.drawString(horo::profileName(p, gOthers[i]).c_str(), b.x + 18, cy);

  char buf[48];
  snprintf(buf, sizeof buf, "%d/%d/%d", p.year, p.month, p.day);
  g.setFont(fontSmall());
  g.setTextDatum(textdatum_t::middle_right);
  g.setTextColor(kAccent);
  g.drawString(astro::signName(gSunSign[i]), b.x + b.w - 16, cy - 12);
  g.setTextColor(kDim);
  g.drawString(buf, b.x + b.w - 16, cy + 12);
  g.setTextDatum(textdatum_t::top_left);
}

void draw(App& a, LovyanGFX& g) {
  switch (gMode) {
    case Mode::NeedMore:
      drawZodiacRing(g, 214, kFaint);
      drawCentered(g, "相性占い", 92, kGold, fontTitle());
      drawCentered(g, "相性占いには", 168, kText, fontBody());
      drawCentered(g, "2人以上の登録が必要です", 204, kText, fontBody());
      drawCentered(g, "メンバー画面から追加できます", 258, kDim, fontSmall());
      drawButton(g, gMembers, false);
      drawButton(g, gNeedBack, false);
      return;

    case Mode::Pick:
      drawCentered(g, "相性占い", 58, kGold, fontTitle());
      drawCentered(g, horo::profileName(a.profile(), a.current) + "と誰の相性を見ますか？", 96, kDim,
                   fontSmall());
      for (int i = 0; i < gOtherCount; ++i) drawRow(a, g, i);
      drawButton(g, gPickBack, false);
      return;

    case Mode::Result: {
      if (!a.synastryValid || a.synastrySections.empty()) return;
      const auto& s = a.synastrySections[gIndex];
      drawCentered(g, a.synastryTitle, 34, kDim, fontSmall());
      drawCentered(g, s.title, 64, kGold, fontTitle());
      g.drawFastHLine(kCX - 60, 86, 120, kFaint);
      gView.draw(g);

      int n = static_cast<int>(a.synastrySections.size());
      int spacing = 18;
      int x0 = kCX - (n - 1) * spacing / 2;
      for (int i = 0; i < n; ++i) {
        if (i == gIndex) g.fillCircle(x0 + i * spacing, 414, 5, kAccent);
        else g.fillCircle(x0 + i * spacing, 414, 3, kFaint);
      }
      drawHint(g, "★ 前へ　♥ 次へ");
      return;
    }
  }
}

}  // namespace

const Screen kMatch{enter, update, draw};

}  // namespace screens
