// ホーム画面: 保存済みの出生データと要約、各画面への入口
#include "prefectures.h"
#include "screens.h"

namespace screens {

using namespace ui;

namespace {

Button gRead{76, 240, 154, 52, "鑑定を見る", true};
Button gTransit{238, 240, 154, 52, "今日の運勢", true};
Button gChart{76, 302, 154, 52, "ホロスコープ", false};
Button gMatch{238, 302, 154, 52, "相性占い", false};
Button gMembers{90, 366, 140, 44, "メンバー", false};
// 名前の左右の三角: タップで前／次の人に切り替え（2人以上登録したとき）
Button gPrev{60, 44, 70, 52, "", false};
Button gNext{338, 44, 70, 52, "", false};
Button gClock{238, 366, 140, 44, "時計合わせ", false};
Button gStart{113, 300, 240, 56, "♥ はじめる", true};
std::vector<std::string> gSummary;

void enter(App& a, LovyanGFX& g) {
  gSummary.clear();
  if (a.hasCurrent()) {
    g.setFont(fontSmall());
    gSummary = wrapText(g, reading::summaryLine(a.chart), 350);
  }
}

void update(App& a, const InputState& in) {
  if (in.btnAClick) {
    a.go(ScreenId::Menu);
    return;
  }
  if (!a.hasCurrent()) {
    if (clicked(in, gStart) || in.btnBClick) {
      horo::vibrate(25);
      a.editSlot = 0;
      a.afterInput = ScreenId::Home;
      a.go(ScreenId::Input);
    }
    return;
  }
  if (a.profileCount() > 1) {
    int dir = clicked(in, gPrev) ? -1 : clicked(in, gNext) ? +1 : in.btnAHold ? +1 : 0;
    if (dir != 0) {
      horo::vibrate(25);
      horo::selectNextProfile(a, dir);
      a.go(ScreenId::Home);  // 要約を作り直す
      return;
    }
  }
  if (clicked(in, gRead) || in.btnBClick) {
    horo::vibrate(25);
    a.go(ScreenId::Reading);
  } else if (clicked(in, gTransit) || in.btnBHold) {
    horo::vibrate(25);
    a.go(ScreenId::Transit);
  } else if (clicked(in, gClock)) {
    horo::vibrate(25);
    a.afterClock = ScreenId::Home;
    a.go(ScreenId::Clock);
  } else if (clicked(in, gChart)) {
    horo::vibrate(25);
    a.go(ScreenId::Chart);
  } else if (clicked(in, gMatch)) {
    horo::vibrate(25);
    a.go(ScreenId::Match);
  } else if (clicked(in, gMembers)) {
    horo::vibrate(25);
    a.go(ScreenId::Members);
  }
}

void draw(App& a, LovyanGFX& g) {
  drawZodiacRing(g, 214, kFaint, a.hasCurrent() ? 340 : kH);

  if (!a.hasCurrent()) {
    drawCentered(g, "プリンセス占星術", 66, kGold, fontTitle());
    drawCentered(g, "ようこそ", 140, kText, fontTitle());
    drawCentered(g, "生年月日・出生時刻・出生地から", 196, kDim, fontSmall());
    drawCentered(g, "あなたのホロスコープを読み解きます", 226, kDim, fontSmall());
    drawButton(g, gStart, false);
    drawHint(g, "★ 戻る", 392);
    return;
  }

  const Profile& p = a.profile();
  drawCentered(g, horo::profileName(p, a.current), 70, kGold, fontTitle());
  if (a.profileCount() > 1) {
    // ◀ ▶（フォントにない記号なので図形で描く）
    g.fillTriangle(100, 70, 114, 60, 114, 80, kDim);
    g.fillTriangle(368, 70, 354, 60, 354, 80, kDim);
  }
  drawCentered(g, horo::birthDateLabel(p), 110, kText, fontBody());
  drawCentered(g, horo::birthTimeLabel(p) + "　" + astro::kPrefectures[p.pref].name, 142, kText,
               fontBody());
  int y = 178;
  for (const auto& line : gSummary) {
    drawCentered(g, line, y, kAccent, fontSmall());
    y += 26;
  }
  drawButton(g, gRead, false);
  drawButton(g, gTransit, false);
  drawButton(g, gClock, false);
  drawButton(g, gChart, false);
  drawButton(g, gMatch, false);
  drawButton(g, gMembers, false);
  drawHint(g, "★ 戻る　♥ 鑑定", 434);
}

}  // namespace

const Screen kHome{enter, update, draw};

}  // namespace screens
