// メンバー: 最大4人の登録・切り替え・編集・削除
//   一覧 → 登録済みの人をタップ → 「この人を見る／編集する／削除」
//   空き枠をタップ → 入力画面で新しく登録
#include <cstdio>

#include "prefectures.h"
#include "screens.h"

namespace screens {

using namespace ui;

namespace {

enum class Mode { List, Action, ConfirmDelete };

constexpr int kRowX = 74;
constexpr int kRowW = 320;
constexpr int kRowH = 54;
constexpr int kRowTop = 112;
constexpr int kRowStep = 62;

Mode gMode = Mode::List;
int gSlot = 0;
int gSunSign[kMaxProfiles];

Button gBack{164, 376, 140, 46, "★ 戻る", false};
Button gSelect{114, 226, 240, 52, "この人を見る", true};
Button gEdit{114, 288, 240, 52, "編集する", false};
Button gDelete{90, 360, 140, 46, "削除", false};
Button gActionBack{238, 360, 140, 46, "★ 戻る", false};
Button gCancel{90, 330, 140, 50, "★ やめる", false};
Button gConfirm{238, 330, 140, 50, "削除する", true};

Button rowButton(int i) { return Button{kRowX, kRowTop + i * kRowStep, kRowW, kRowH, "", false}; }

void enter(App& a, LovyanGFX&) {
  gMode = Mode::List;
  // 一覧に太陽星座を出すため、登録済みの人の太陽の位置だけ計算しておく
  for (int i = 0; i < kMaxProfiles; ++i) {
    gSunSign[i] = a.profiles[i].valid ? horo::chartFor(a.profiles[i]).body[astro::SUN].sign : -1;
  }
}

void startInput(App& a, int slot) {
  a.editSlot = slot;
  a.afterInput = ScreenId::Members;
  a.go(ScreenId::Input);
}

void update(App& a, const InputState& in) {
  switch (gMode) {
    case Mode::List:
      if (clicked(in, gBack) || in.btnAClick) {
        horo::vibrate(15, 120);
        a.go(ScreenId::Home);
        return;
      }
      for (int i = 0; i < kMaxProfiles; ++i) {
        if (!clicked(in, rowButton(i))) continue;
        horo::vibrate(25);
        if (a.profiles[i].valid) {
          gSlot = i;
          gMode = Mode::Action;
        } else {
          startInput(a, i);
        }
        return;
      }
      break;

    case Mode::Action:
      if (clicked(in, gSelect) || in.btnBClick) {
        horo::vibrate(25);
        horo::selectProfile(a, gSlot);
        a.go(ScreenId::Home);
      } else if (clicked(in, gEdit)) {
        horo::vibrate(25);
        startInput(a, gSlot);
      } else if (clicked(in, gDelete)) {
        horo::vibrate(25);
        gMode = Mode::ConfirmDelete;
      } else if (clicked(in, gActionBack) || in.btnAClick) {
        horo::vibrate(15, 120);
        gMode = Mode::List;
      }
      break;

    case Mode::ConfirmDelete:
      if (clicked(in, gConfirm)) {
        horo::vibrate(60, 200);
        horo::deleteProfile(a, gSlot);
        gSunSign[gSlot] = -1;
        gMode = Mode::List;
      } else if (clicked(in, gCancel) || in.btnAClick) {
        horo::vibrate(15, 120);
        gMode = Mode::Action;
      }
      break;
  }
}

void drawRow(App& a, LovyanGFX& g, int i) {
  Button b = rowButton(i);
  const Profile& p = a.profiles[i];
  bool current = p.valid && i == a.current;
  uint16_t fill = p.valid ? kButton : kBg;
  g.fillRoundRect(b.x, b.y, b.w, b.h, 14, fill);
  g.drawRoundRect(b.x, b.y, b.w, b.h, 14, current ? kGold : kFaint);
  int cy = b.y + b.h / 2;
  if (!p.valid) {
    g.setFont(fontBody());
    g.setTextColor(kDim);
    g.setTextDatum(textdatum_t::middle_center);
    g.drawString("＋ 登録する", kCX, cy);
    g.setTextDatum(textdatum_t::top_left);
    return;
  }
  g.setFont(fontBody());
  g.setTextColor(current ? kGold : kText);
  g.setTextDatum(textdatum_t::middle_left);
  g.drawString(horo::profileName(p, i).c_str(), b.x + 18, cy);

  // 右側に太陽星座と生年月日を2段で
  char buf[48];
  snprintf(buf, sizeof buf, "%d/%d/%d", p.year, p.month, p.day);
  g.setFont(fontSmall());
  g.setTextDatum(textdatum_t::middle_right);
  if (gSunSign[i] >= 0) {
    g.setTextColor(kAccent);
    g.drawString(astro::signName(gSunSign[i]), b.x + b.w - 16, cy - 12);
  }
  g.setTextColor(kDim);
  g.drawString(buf, b.x + b.w - 16, cy + 12);
  g.setTextDatum(textdatum_t::top_left);
}

void draw(App& a, LovyanGFX& g) {
  if (gMode == Mode::List) {
    drawCentered(g, "メンバー", 58, kGold, fontTitle());
    char buf[32];
    snprintf(buf, sizeof buf, "登録 %d／%d人", a.profileCount(), kMaxProfiles);
    drawCentered(g, buf, 90, kDim, fontSmall());
    for (int i = 0; i < kMaxProfiles; ++i) drawRow(a, g, i);
    drawButton(g, gBack, false);
    return;
  }

  const Profile& p = a.profiles[gSlot];
  drawCentered(g, horo::profileName(p, gSlot), 74, kGold, fontTitle());
  if (gMode == Mode::Action) {
    drawCentered(g, horo::birthDateLabel(p), 122, kText, fontBody());
    drawCentered(g, horo::birthTimeLabel(p) + "　" + astro::kPrefectures[p.pref].name, 156, kText,
                 fontBody());
    if (gSunSign[gSlot] >= 0) {
      drawCentered(g, std::string("太陽 ") + astro::signName(gSunSign[gSlot]), 192, kAccent,
                   fontSmall());
    }
    drawButton(g, gSelect, false);
    drawButton(g, gEdit, false);
    drawButton(g, gDelete, false);
    drawButton(g, gActionBack, false);
  } else {
    drawCentered(g, "この人の登録を削除しますか？", 168, kText, fontBody());
    drawCentered(g, horo::birthDateLabel(p) + "生まれ", 212, kDim, fontSmall());
    drawCentered(g, "削除すると元に戻せません", 252, kTension, fontSmall());
    drawButton(g, gCancel, false);
    drawButton(g, gConfirm, false);
  }
}

}  // namespace

const Screen kMembers{enter, update, draw};

}  // namespace screens
