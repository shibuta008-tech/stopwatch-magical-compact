// 出生データ入力ウィザード: 呼び名→年→月→日→時→分→地方→都道府県→確認（a.editSlot の枠を編集）
#include "astro_time.h"
#include "prefectures.h"
#include "screens.h"

namespace screens {

using namespace ui;

namespace {

enum Step { NAME = 0, YEAR, MONTH, DAY, HOUR, MINUTE, REGION, PREF, CONFIRM, STEP_COUNT };

constexpr int kMinYear = 1900;
constexpr int kMaxYear = 2050;
constexpr int kPickerCenter = 228;

const char* const kStepTitle[STEP_COUNT] = {"呼び名",     "生まれた年", "生まれた月", "生まれた日",
                                            "生まれた時刻（時）", "生まれた時刻（分）",
                                            "出生地（地方）", "出生地（都道府県）", "確認"};

Profile gDraft;
int gSlot = 0;
int gRegion = 1;
Step gStep = YEAR;
DrumPicker gPicker;
std::vector<int> gPrefMap;  // ピッカーの行 → kPrefectures のインデックス

Button gBack{78, 372, 140, 50, "★ 戻る", false};
Button gNext{248, 372, 140, 50, "♥ 次へ", true};

std::string numLabel(int v, const char* unit, bool pad = false) {
  char buf[24];
  snprintf(buf, sizeof buf, pad ? "%02d%s" : "%d%s", v, unit);
  return buf;
}

void setupStep() {
  std::vector<std::string> items;
  int index = 0;
  switch (gStep) {
    case NAME:
      for (int i = 0; i < kNicknameCount; ++i) {
        Profile tmp;
        tmp.nickname = i;
        items.push_back(horo::profileName(tmp, gSlot));
      }
      index = gDraft.nickname;
      break;
    case YEAR:
      for (int y = kMinYear; y <= kMaxYear; ++y) items.push_back(numLabel(y, "年"));
      index = gDraft.year - kMinYear;
      break;
    case MONTH:
      for (int m = 1; m <= 12; ++m) items.push_back(numLabel(m, "月"));
      index = gDraft.month - 1;
      break;
    case DAY: {
      int n = astro::daysInMonth(gDraft.year, gDraft.month);
      if (gDraft.day > n) gDraft.day = n;
      for (int d = 1; d <= n; ++d) items.push_back(numLabel(d, "日"));
      index = gDraft.day - 1;
      break;
    }
    case HOUR:
      items.push_back("不明");
      for (int h = 0; h < 24; ++h) items.push_back(numLabel(h, "時"));
      index = gDraft.timeKnown ? gDraft.hour + 1 : 0;
      break;
    case MINUTE:
      for (int m = 0; m < 60; ++m) items.push_back(numLabel(m, "分", true));
      index = gDraft.minute;
      break;
    case REGION:
      for (int r = 0; r < astro::kRegionCount; ++r) items.push_back(astro::kRegions[r]);
      index = gRegion;
      break;
    case PREF:
      gPrefMap.clear();
      for (int i = 0; i < astro::kPrefectureCount; ++i) {
        if (astro::kPrefectures[i].region != gRegion) continue;
        if (i == gDraft.pref) index = static_cast<int>(gPrefMap.size());
        gPrefMap.push_back(i);
        items.push_back(astro::kPrefectures[i].name);
      }
      break;
    default:
      break;
  }
  gPicker.setItems(items, index);
  gNext.label = gStep == CONFIRM ? "♥ 鑑定" : "♥ 次へ";
}

// ピッカーの値を下書きに反映
void commitStep() {
  int i = gPicker.index();
  switch (gStep) {
    case NAME: gDraft.nickname = i; break;
    case YEAR: gDraft.year = kMinYear + i; break;
    case MONTH: gDraft.month = i + 1; break;
    case DAY: gDraft.day = i + 1; break;
    case HOUR:
      gDraft.timeKnown = i > 0;
      if (i > 0) gDraft.hour = i - 1;
      break;
    case MINUTE: gDraft.minute = i; break;
    case REGION:
      if (gRegion != i) {
        gRegion = i;
        // 地方を変えたらその地方の最初の都道府県を仮選択
        for (int k = 0; k < astro::kPrefectureCount; ++k) {
          if (astro::kPrefectures[k].region == i) {
            gDraft.pref = k;
            break;
          }
        }
      }
      break;
    case PREF:
      if (i < static_cast<int>(gPrefMap.size())) gDraft.pref = gPrefMap[i];
      break;
    default:
      break;
  }
}

void enter(App& a, LovyanGFX&) {
  gSlot = a.editSlot;
  gDraft = a.profiles[gSlot].valid ? a.profiles[gSlot] : Profile{};
  // 新しく登録するときは、1人目を「わたし」、2人目以降は番号を初期値にする
  if (!a.profiles[gSlot].valid) gDraft.nickname = a.profileCount() == 0 ? 1 : 0;
  gRegion = astro::kPrefectures[gDraft.pref].region;
  gStep = NAME;
  setupStep();
}

void goNext(App& a) {
  horo::vibrate(25);
  if (gStep == CONFIRM) {
    gDraft.valid = true;
    a.profiles[gSlot] = gDraft;
    horo::saveProfile(a, gSlot);
    horo::selectProfile(a, gSlot);
    horo::vibrate(60, 200);
    a.go(ScreenId::Reading);
    return;
  }
  commitStep();
  gStep = static_cast<Step>(gStep + 1);
  if (gStep == MINUTE && !gDraft.timeKnown) gStep = REGION;
  setupStep();
}

void goBack(App& a) {
  horo::vibrate(15, 120);
  if (gStep == NAME) {
    a.go(a.afterInput);
    return;
  }
  if (gStep != CONFIRM) commitStep();  // 戻っても選んだ値は保持
  gStep = static_cast<Step>(gStep - 1);
  if (gStep == MINUTE && !gDraft.timeKnown) gStep = HOUR;
  setupStep();
}

void update(App& a, const InputState& in) {
  if (gStep != CONFIRM) {
    gPicker.setTouchRange(100, 360);
    gPicker.update(in);
  }
  if (clicked(in, gNext) || in.btnBClick) goNext(a);
  else if (clicked(in, gBack) || in.btnAClick) goBack(a);
}

void draw(App&, LovyanGFX& g) {
  char counter[16];
  snprintf(counter, sizeof counter, "%d / %d", gStep + 1, static_cast<int>(STEP_COUNT));
  drawCentered(g, counter, 40, kDim, fontSmall());
  drawCentered(g, kStepTitle[gStep], 76, kGold, fontTitle());

  if (gStep == CONFIRM) {
    drawCentered(g, horo::profileName(gDraft, gSlot), 130, kGold, fontTitle());
    drawCentered(g, horo::birthDateLabel(gDraft), 172, kText, fontTitle());
    drawCentered(g, horo::birthTimeLabel(gDraft) + "　" + astro::kPrefectures[gDraft.pref].name,
                 214, kText, fontTitle());
    drawCentered(g, "生まれ", 252, kText, fontBody());
    if (!gDraft.timeKnown) {
      drawCentered(g, "時刻不明のためASCとハウスは省略します", 304, kDim, fontSmall());
    } else if (astro::isJapanDST(gDraft.year, gDraft.month, gDraft.day, gDraft.hour,
                                 gDraft.minute)) {
      drawCentered(g, "サマータイム期間として補正します", 304, kDim, fontSmall());
    }
  } else {
    gPicker.draw(g, kPickerCenter);
  }
  drawButton(g, gBack, false);
  drawButton(g, gNext, false);
}

}  // namespace

const Screen kInput{enter, update, draw};

}  // namespace screens
