// 時計合わせ: 年→月→日→時→分。設定した日時は本体の RTC に書き込む
#include <cstdio>
#include <cstring>

#include "astro_time.h"
#include "screens.h"

namespace screens {

using namespace ui;

namespace {

enum Step { YEAR = 0, MONTH, DAY, HOUR, MINUTE, STEP_COUNT };

constexpr int kMinYear = 2025;
constexpr int kMaxYear = 2050;
constexpr int kPickerCenter = 228;

const char* const kStepTitle[STEP_COUNT] = {"今日の年", "今日の月", "今日の日", "今の時刻（時）",
                                            "今の時刻（分）"};

LocalTime gDraft;
Step gStep = YEAR;
DrumPicker gPicker;
bool gWasSet = false;

Button gBack{78, 372, 140, 50, "★ 戻る", false};
Button gNext{248, 372, 140, 50, "♥ 次へ", true};

std::string numLabel(int v, const char* unit, bool pad = false) {
  char buf[24];
  snprintf(buf, sizeof buf, pad ? "%02d%s" : "%d%s", v, unit);
  return buf;
}

// 時計が未設定のときはビルド日を初期値にする（__DATE__ = "Nov  8 2026"）
LocalTime buildDate() {
  static const char* const kMon = "JanFebMarAprMayJunJulAugSepOctNovDec";
  LocalTime t;
  char mon[4] = {0};
  int day = 1, year = 2026;
  if (sscanf(__DATE__, "%3s %d %d", mon, &day, &year) == 3) {
    const char* p = strstr(kMon, mon);
    t.month = p ? static_cast<int>(p - kMon) / 3 + 1 : 1;
    t.day = day;
    t.year = year;
  }
  if (t.year < kMinYear || t.year > kMaxYear) t.year = kMinYear;
  t.hour = 12;
  t.minute = 0;
  return t;
}

void setupStep() {
  std::vector<std::string> items;
  int index = 0;
  switch (gStep) {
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
      for (int h = 0; h < 24; ++h) items.push_back(numLabel(h, "時"));
      index = gDraft.hour;
      break;
    case MINUTE:
      for (int m = 0; m < 60; ++m) items.push_back(numLabel(m, "分", true));
      index = gDraft.minute;
      break;
    default:
      break;
  }
  gPicker.setItems(items, index);
  gNext.label = gStep == MINUTE ? "♥ 設定" : "♥ 次へ";
}

void commitStep() {
  int i = gPicker.index();
  switch (gStep) {
    case YEAR: gDraft.year = kMinYear + i; break;
    case MONTH: gDraft.month = i + 1; break;
    case DAY: gDraft.day = i + 1; break;
    case HOUR: gDraft.hour = i; break;
    case MINUTE: gDraft.minute = i; break;
    default: break;
  }
}

void enter(App&, LovyanGFX&) {
  gWasSet = horo::readClock(&gDraft);
  if (!gWasSet) gDraft = buildDate();
  gStep = YEAR;
  setupStep();
}

void goNext(App& a) {
  horo::vibrate(25);
  commitStep();
  if (gStep == MINUTE) {
    horo::setClock(gDraft);
    horo::vibrate(60, 200);
    a.go(a.afterClock);
    return;
  }
  gStep = static_cast<Step>(gStep + 1);
  setupStep();
}

void goBack(App& a) {
  horo::vibrate(15, 120);
  if (gStep == YEAR) {
    // 時計が未設定のまま戻ると今日の運勢は出せないのでホームへ
    a.go(gWasSet ? a.afterClock : ScreenId::Home);
    return;
  }
  commitStep();
  gStep = static_cast<Step>(gStep - 1);
  setupStep();
}

void update(App& a, const InputState& in) {
  gPicker.setTouchRange(100, 360);
  gPicker.update(in);
  if (clicked(in, gNext) || in.btnBClick) goNext(a);
  else if (clicked(in, gBack) || in.btnAClick) goBack(a);
}

void draw(App&, LovyanGFX& g) {
  drawCentered(g, gWasSet ? "時計合わせ" : "時計を合わせてください", 40, kDim, fontSmall());
  drawCentered(g, kStepTitle[gStep], 76, kGold, fontTitle());
  gPicker.draw(g, kPickerCenter);
  drawButton(g, gBack, false);
  drawButton(g, gNext, false);
}

}  // namespace

const Screen kClock{enter, update, draw};

}  // namespace screens
