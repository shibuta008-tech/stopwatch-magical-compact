#include "horo.h"

#include <cmath>
#include <cstring>

#include "astro_time.h"
#include "prefectures.h"
#include "synastry_reading.h"
#include "transit_reading.h"

#ifdef ARDUINO
#include <M5Unified.h>
#include <Preferences.h>
#else  // 画面を Mac で描くとき（tools/preview）: 保存も時計も振動もない
struct Preferences {
  bool begin(const char*, bool = false) { return false; }
  void end() {}
  size_t getBytesLength(const char*) { return 0; }
  size_t getBytes(const char*, void*, size_t) { return 0; }
  size_t putBytes(const char*, const void*, size_t) { return 0; }
  int getInt(const char*, int v) { return v; }
  void putInt(const char*, int) {}
  void remove(const char*) {}
};
static uint32_t millis() { return 0; }
#endif

namespace horo {

namespace {
uint32_t gVibrateUntil = 0;
bool gVibrating = false;

// RTC が使えない場合のソフトウェア時計
bool gSoftClockSet = false;
double gSoftClockJD = 0;
uint32_t gSoftClockMillis = 0;

bool plausible(const LocalTime& t) {
  return t.year >= 2025 && t.year <= 2050 && t.month >= 1 && t.month <= 12 && t.day >= 1 &&
         t.day <= astro::daysInMonth(t.year, t.month) && t.hour >= 0 && t.hour < 24 &&
         t.minute >= 0 && t.minute < 60;
}
}  // namespace

namespace {

// NVS に保存する形（項目を増やすときは version を上げる）
struct StoredProfile {
  uint8_t version;
  uint8_t nickname;
  uint8_t timeKnown;
  uint8_t pref;
  int16_t year;
  int8_t month, day, hour, minute;
};

constexpr uint8_t kStoredVersion = 1;

void slotKey(int slot, char* key) { snprintf(key, 4, "p%d", slot); }

bool validProfile(const Profile& p) {
  return p.year >= 1900 && p.year <= 2050 && p.month >= 1 && p.month <= 12 && p.day >= 1 &&
         p.day <= astro::daysInMonth(p.year, p.month) && p.hour >= 0 && p.hour < 24 &&
         p.minute >= 0 && p.minute < 60 && p.pref >= 0 && p.pref < astro::kPrefectureCount &&
         p.nickname >= 0 && p.nickname < kNicknameCount;
}

}  // namespace

void loadProfiles(App& a) {
  for (auto& p : a.profiles) p = Profile{};
  a.current = -1;
  Preferences prefs;
  if (!prefs.begin("horo", false)) return;
  for (int i = 0; i < kMaxProfiles; ++i) {
    char key[4];
    slotKey(i, key);
    StoredProfile sp{};
    if (prefs.getBytesLength(key) != sizeof sp) continue;
    prefs.getBytes(key, &sp, sizeof sp);
    if (sp.version != kStoredVersion) continue;
    Profile p;
    p.valid = true;
    p.nickname = sp.nickname;
    p.timeKnown = sp.timeKnown != 0;
    p.pref = sp.pref;
    p.year = sp.year;
    p.month = sp.month;
    p.day = sp.day;
    p.hour = sp.hour;
    p.minute = sp.minute;
    if (validProfile(p)) a.profiles[i] = p;
  }
  a.current = prefs.getInt("cur", 0);
  prefs.end();
  if (a.current < 0 || a.current >= kMaxProfiles || !a.profiles[a.current].valid) {
    a.current = -1;
    for (int i = 0; i < kMaxProfiles; ++i) {
      if (a.profiles[i].valid) {
        a.current = i;
        break;
      }
    }
  }
}

void saveProfile(App& a, int slot) {
  const Profile& p = a.profiles[slot];
  StoredProfile sp{kStoredVersion,
                   static_cast<uint8_t>(p.nickname),
                   static_cast<uint8_t>(p.timeKnown ? 1 : 0),
                   static_cast<uint8_t>(p.pref),
                   static_cast<int16_t>(p.year),
                   static_cast<int8_t>(p.month),
                   static_cast<int8_t>(p.day),
                   static_cast<int8_t>(p.hour),
                   static_cast<int8_t>(p.minute)};
  Preferences prefs;
  if (!prefs.begin("horo", false)) return;
  char key[4];
  slotKey(slot, key);
  prefs.putBytes(key, &sp, sizeof sp);
  prefs.end();
  a.synastryValid = false;
}

void deleteProfile(App& a, int slot) {
  a.profiles[slot] = Profile{};
  a.synastryValid = false;
  if (a.partner == slot) a.partner = -1;
  Preferences prefs;
  if (prefs.begin("horo", false)) {
    char key[4];
    slotKey(slot, key);
    prefs.remove(key);
    prefs.end();
  }
  if (a.current == slot) {
    a.current = -1;
    for (int i = 0; i < kMaxProfiles; ++i) {
      if (a.profiles[i].valid) {
        selectProfile(a, i);
        break;
      }
    }
  }
}

void selectProfile(App& a, int slot) {
  if (slot < 0 || slot >= kMaxProfiles || !a.profiles[slot].valid) return;
  a.current = slot;
  Preferences prefs;
  if (prefs.begin("horo", false)) {
    prefs.putInt("cur", slot);
    prefs.end();
  }
  computeAll(a);
}

void selectNextProfile(App& a, int dir) {
  for (int k = 1; k < kMaxProfiles; ++k) {
    int i = ((a.current + dir * k) % kMaxProfiles + kMaxProfiles) % kMaxProfiles;
    if (a.profiles[i].valid) {
      selectProfile(a, i);
      return;
    }
  }
}

astro::Chart chartFor(const Profile& p) {
  const auto& pref = astro::kPrefectures[p.pref];
  astro::BirthInput in{p.year, p.month, p.day, p.hour, p.minute, p.timeKnown, pref.latitude,
                       pref.longitude};
  return astro::computeChart(in);
}

void computeAll(App& a) {
  if (!a.hasCurrent()) return;
  a.chart = chartFor(a.profile());
  a.sections = reading::buildReading(a.chart);
  a.transitValid = false;  // 出生図が変わったらトランジットも相性も作り直す
  a.synastryValid = false;
}

#ifdef ARDUINO
InputState hands(uint32_t now) {
  constexpr int TOUCH_UP = -10;  // a finger lands lower than it aims
  InputState in;
  in.now = now;
  const auto t = M5.Touch.getDetail();
  in.hasTouch = t.state != m5::touch_state_t::none;
  if (in.hasTouch) {
    Touch& o = in.touch;
    o.x = t.x;
    o.y = t.y + TOUCH_UP;
    o.prev_y = t.prev_y + TOUCH_UP;
    o.base_x = t.base_x;
    o.base_y = t.base_y + TOUCH_UP;
    o.pressed = t.isPressed();
    o.began = t.wasPressed();
    o.dragging = t.isDragging();
    o.flicking = t.isFlicking();
    o.clicked = t.wasClicked();
    o.flicked = t.wasFlicked();
  }
  in.btnAClick = M5.BtnA.wasClicked();
  in.btnBClick = M5.BtnB.wasClicked();
  in.btnAHold = M5.BtnA.wasHold();
  in.btnBHold = M5.BtnB.wasHold();
  return in;
}
#endif

bool readClock(LocalTime* t) {
#ifdef ARDUINO
  if (M5.Rtc.isEnabled()) {
    m5::rtc_datetime_t dt;
    if (M5.Rtc.getDateTime(&dt)) {
      LocalTime r;
      r.year = dt.date.year;
      r.month = dt.date.month;
      r.day = dt.date.date;
      r.hour = dt.time.hours;
      r.minute = dt.time.minutes;
      if (plausible(r)) {
        *t = r;
        return true;
      }
    }
  }
#endif
  if (gSoftClockSet) {
    double jd = gSoftClockJD + (millis() - gSoftClockMillis) / 86400000.0;
    astro::japanLocalFromJulianDay(jd, &t->year, &t->month, &t->day, &t->hour, &t->minute);
    return true;
  }
  return false;
}

void setClock(const LocalTime& t) {
  double jd = astro::julianDayFromJapanLocal(t.year, t.month, t.day, t.hour, t.minute);
  gSoftClockJD = jd;
  gSoftClockMillis = millis();
  gSoftClockSet = true;
#ifdef ARDUINO
  if (M5.Rtc.isEnabled()) {
    m5::rtc_datetime_t dt;
    dt.date.year = t.year;
    dt.date.month = t.month;
    dt.date.date = t.day;
    // 曜日 0=日曜（ユリウス日から計算）
    dt.date.weekDay = static_cast<int8_t>(static_cast<long>(std::floor(jd + 9.0 / 24.0 + 1.5)) % 7);
    dt.time.hours = t.hour;
    dt.time.minutes = t.minute;
    dt.time.seconds = 0;
    M5.Rtc.setDateTime(dt);
  }
#endif
}

void computeTransit(App& a, int year, int month, int day) {
  astro::computeTransits(a.chart, year, month, day, &a.transit);
  a.transitSections = reading::buildTransitReading(a.chart, a.transit);
  a.transitValid = true;
}

bool ensureTodayTransit(App& a) {
  LocalTime now;
  if (!readClock(&now)) return false;
  if (!a.transitValid || a.transit.year != now.year || a.transit.month != now.month ||
      a.transit.day != now.day) {
    computeTransit(a, now.year, now.month, now.day);
  }
  return true;
}

namespace {

bool isRomanticName(int nickname) {
  const char* n = kNicknames[nickname];
  return strcmp(n, "パートナー") == 0 || strcmp(n, "恋人") == 0 || strcmp(n, "夫") == 0 ||
         strcmp(n, "妻") == 0;
}

bool isSelfName(int nickname) { return strcmp(kNicknames[nickname], "わたし") == 0; }

// 恋人・夫婦の組み合わせか（「わたし」と恋人・夫・妻・パートナー、または恋人同士の呼び名）
bool romanticPair(const Profile& x, const Profile& y) {
  bool rx = isRomanticName(x.nickname), ry = isRomanticName(y.nickname);
  return (rx && (ry || isSelfName(y.nickname))) || (ry && isSelfName(x.nickname));
}

}  // namespace

void computeSynastry(App& a, int partnerSlot) {
  if (!a.hasCurrent() || partnerSlot < 0 || partnerSlot >= kMaxProfiles ||
      !a.profiles[partnerSlot].valid || partnerSlot == a.current) {
    a.synastryValid = false;
    return;
  }
  const Profile& me = a.profile();
  const Profile& other = a.profiles[partnerSlot];
  a.partner = partnerSlot;
  a.partnerChart = chartFor(other);
  astro::computeSynastry(a.chart, a.partnerChart, &a.synastry);

  std::string nameA = profileName(me, a.current);
  std::string nameB = profileName(other, partnerSlot);
  if (nameA == nameB) {
    // 呼び名が同じ2人は「友だち(1)」「友だち(3)」のように枠の番号で区別する
    char buf[24];
    snprintf(buf, sizeof buf, "(%d)", a.current + 1);
    nameA += buf;
    snprintf(buf, sizeof buf, "(%d)", partnerSlot + 1);
    nameB += buf;
  }
  a.synastryTitle = nameA + " × " + nameB;
  a.synastrySections = reading::buildSynastryReading(a.chart, nameA, a.partnerChart, nameB,
                                                     a.synastry, romanticPair(me, other));
  a.synastryValid = true;
}

void present(LovyanGFX& g) {
#ifdef ARDUINO
  static_cast<M5Canvas&>(g).pushSprite(0, 0);
#else
  (void)g;
#endif
}

void vibrate(uint16_t ms, uint8_t level) {
#ifdef ARDUINO
  M5.Power.setVibration(level);
#else
  (void)level;
#endif
  gVibrating = true;
  gVibrateUntil = millis() + ms;
}

void tickVibration(uint32_t now) {
  if (gVibrating && static_cast<int32_t>(now - gVibrateUntil) >= 0) {
#ifdef ARDUINO
    M5.Power.setVibration(0);
#endif
    gVibrating = false;
  }
}

std::string profileName(const Profile& p, int slot) {
  if (p.nickname > 0 && p.nickname < kNicknameCount) return kNicknames[p.nickname];
  char buf[24];
  snprintf(buf, sizeof buf, "%d人目", slot + 1);
  return buf;
}

std::string birthDateLabel(const Profile& p) {
  char buf[48];
  snprintf(buf, sizeof buf, "%d年%d月%d日", p.year, p.month, p.day);
  return buf;
}

std::string birthTimeLabel(const Profile& p) {
  if (!p.timeKnown) return "時刻不明";
  char buf[32];
  snprintf(buf, sizeof buf, "%d時%02d分", p.hour, p.minute);
  return buf;
}

}  // namespace horo
