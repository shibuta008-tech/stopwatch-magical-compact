// トランジット計算と鑑定文の検証（pio test -e native）
#include <unity.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "astro_math.h"
#include "astro_time.h"
#include "chart.h"
#include "texts_transit_ja.h"
#include "transit.h"
#include "transit_reading.h"

using namespace astro;
using namespace reading;

void setUp() {}
void tearDown() {}

static bool validUtf8(const std::string& s) {
  size_t i = 0;
  while (i < s.size()) {
    unsigned char c = s[i];
    int n = c < 0x80 ? 0 : (c >> 5) == 0x6 ? 1 : (c >> 4) == 0xE ? 2 : (c >> 3) == 0x1E ? 3 : -1;
    if (n < 0) return false;
    for (int k = 1; k <= n; ++k) {
      if (i + k >= s.size() || (static_cast<unsigned char>(s[i + k]) >> 6) != 0x2) return false;
    }
    i += n + 1;
  }
  return true;
}

static void checkTable(const char* const* t, int n, const char* name) {
  char msg[64];
  for (int i = 0; i < n; ++i) {
    snprintf(msg, sizeof msg, "%s[%d]", name, i);
    TEST_ASSERT_NOT_NULL_MESSAGE(t[i], msg);
    TEST_ASSERT_TRUE_MESSAGE(strlen(t[i]) > 20, msg);
    TEST_ASSERT_TRUE_MESSAGE(validUtf8(t[i]), msg);
  }
}

static double pointLon(const Chart& c, int p) {
  if (p == NP_ASC) return c.houses.asc;
  if (p == NP_MC) return c.houses.mc;
  return c.body[p].lon;
}

static double orbAt(const Chart& c, const TransitAspect& a, double jd) {
  double lon = geocentricLongitude(a.transit, utToTT(jd));
  return std::fabs(angularDistance(lon, pointLon(c, a.natal)) - aspectAngle(a.type));
}

static void test_text_tables() {
  using namespace reading::text;
  checkTable(kNatalArea, 9, "kNatalArea");
  for (int b = 0; b < BODY_COUNT; ++b) {
    checkTable(kTransitTheme[b], 3, "kTransitTheme");
    checkTable(kTransitAdvice[b], 3, "kTransitAdvice");
  }
  checkTable(kTransitMoonSign, 12, "kTransitMoonSign");
  checkTable(kTransitMoonHouse, 12, "kTransitMoonHouse");
  checkTable(kTransitMoonTip, 12, "kTransitMoonTip");
  checkTable(kTransitSunHouse, 12, "kTransitSunHouse");
  checkTable(kJupiterHouse, 12, "kJupiterHouse");
  checkTable(kSaturnHouse, 12, "kSaturnHouse");
}

static void test_local_date_roundtrip() {
  for (int y = 1952; y <= 2050; y += 7) {
    for (int m = 1; m <= 12; ++m) {
      int d = (y + m) % daysInMonth(y, m) + 1;
      int h = (y * m) % 24, mi = (y + 3 * m) % 60;
      double jd = julianDayFromJapanLocal(y, m, d, h, mi);
      int yy, mm, dd, hh, mn;
      japanLocalFromJulianDay(jd, &yy, &mm, &dd, &hh, &mn);
      TEST_ASSERT_EQUAL(y, yy);
      TEST_ASSERT_EQUAL(m, mm);
      TEST_ASSERT_EQUAL(d, dd);
      TEST_ASSERT_EQUAL(h, hh);
      TEST_ASSERT_EQUAL(mi, mn);
    }
  }
}

// 見つかった角度が全件そろっているか、期間の端が正しいかを総当たりで確認
static void checkTransits(const Chart& natal, const TransitChart& tc) {
  int expected = 0;
  for (int t = SUN; t < BODY_COUNT; ++t) {
    if (t == MOON) continue;
    for (int p = 0; p < NATAL_POINT_COUNT; ++p) {
      if ((p == NP_ASC || p == NP_MC) && !natal.hasHouses) continue;
      if (p == MOON && !natal.input.timeKnown) continue;
      double dist = angularDistance(tc.body[t].lon, pointLon(natal, p));
      for (int a = 0; a < ASPECT_TYPE_COUNT; ++a) {
        AspectType type = static_cast<AspectType>(a);
        if (std::fabs(dist - aspectAngle(type)) <= transitOrb(static_cast<Body>(t), type)) {
          ++expected;
          break;
        }
      }
    }
  }
  TEST_ASSERT_EQUAL(expected, tc.aspectCount);

  for (int i = 0; i < tc.aspectCount; ++i) {
    const TransitAspect& a = tc.aspects[i];
    double limit = transitOrb(a.transit, a.type);
    TEST_ASSERT_TRUE(a.orb <= limit);
    TEST_ASSERT_TRUE(a.startJD <= tc.jdUT && tc.jdUT <= a.endJD);
    TEST_ASSERT_TRUE(a.startJD <= a.peakJD && a.peakJD <= a.endJD);
    TEST_ASSERT_TRUE(orbAt(natal, a, a.peakJD) <= a.orb + 1e-9);
    if (!a.startOpen) {
      TEST_ASSERT_TRUE(orbAt(natal, a, a.startJD) <= limit);
      TEST_ASSERT_TRUE(orbAt(natal, a, a.startJD - 1) > limit);
    }
    if (!a.endOpen) {
      TEST_ASSERT_TRUE(orbAt(natal, a, a.endJD) <= limit);
      TEST_ASSERT_TRUE(orbAt(natal, a, a.endJD + 1) > limit);
    }
    // 期間の途中は（刻み幅の範囲で）許容範囲内のはず
    for (double jd = a.startJD; jd <= a.endJD; jd += 1.0) {
      if (orbAt(natal, a, jd) > limit) {
        // 逆行による一時的な離脱は刻み幅より短い場合のみ起こりうる
        TEST_ASSERT_TRUE(isSlowBody(a.transit));
      }
    }
  }
}

static void test_transits_brute_force() {
  int total = 0;
  int slowSeen = 0, openSeen = 0;
  for (int k = 0; k < 40; ++k) {
    BirthInput in{1950 + k, 1 + k % 12, 1 + (k * 7) % 28, (k * 5) % 24, (k * 11) % 60, k % 4 != 0,
                  35.6895, 139.6917};
    Chart natal = computeChart(in);
    static TransitChart tc;
    computeTransits(natal, 2024 + k % 10, 1 + (k * 5) % 12, 1 + (k * 3) % 28, &tc);
    checkTransits(natal, tc);
    total += tc.aspectCount;
    for (int i = 0; i < tc.aspectCount; ++i) {
      if (isSlowBody(tc.aspects[i].transit)) ++slowSeen;
      if (tc.aspects[i].startOpen || tc.aspects[i].endOpen) ++openSeen;
    }
  }
  printf("\n角度 %d 件（長期 %d 件、範囲外まで続く %d 件）を検証\n", total, slowSeen, openSeen);
  TEST_ASSERT_TRUE(slowSeen > 10);
}

static void test_transit_houses() {
  BirthInput known{1990, 5, 12, 14, 30, true, 35.6895, 139.6917};
  Chart natal = computeChart(known);
  static TransitChart tc;
  computeTransits(natal, 2026, 11, 8, &tc);
  TEST_ASSERT_FALSE(tc.solarHouses);
  for (int b = 0; b < BODY_COUNT; ++b) {
    TEST_ASSERT_EQUAL(houseOf(natal.houses, tc.body[b].lon), tc.body[b].house);
  }
  BirthInput unknown = known;
  unknown.timeKnown = false;
  Chart natal2 = computeChart(unknown);
  static TransitChart tc2;
  computeTransits(natal2, 2026, 11, 8, &tc2);
  TEST_ASSERT_TRUE(tc2.solarHouses);
  // ソーラーハウス: 太陽星座と同じ星座なら第1ハウス
  for (int b = 0; b < BODY_COUNT; ++b) {
    int h = (tc2.body[b].sign - natal2.body[SUN].sign + 12) % 12 + 1;
    TEST_ASSERT_EQUAL(h, tc2.body[b].house);
  }
  for (int i = 0; i < tc2.aspectCount; ++i) {
    TEST_ASSERT_TRUE(tc2.aspects[i].natal != MOON && tc2.aspects[i].natal != NP_ASC &&
                     tc2.aspects[i].natal != NP_MC);
  }
}

static void test_transit_reading_many() {
  int count = 0;
  auto t0 = std::chrono::steady_clock::now();
  for (int k = 0; k < 120; ++k) {
    BirthInput in{1920 + (k * 7) % 100, 1 + k % 12, 1 + (k * 13) % 28, (k * 7) % 24,
                  (k * 17) % 60, k % 3 != 0, 26.2 + (k % 18), 127.7 + (k % 17)};
    Chart natal = computeChart(in);
    for (int j = 0; j < 4; ++j) {
      static TransitChart tc;
      computeTransits(natal, 2025 + (k + j) % 25, 1 + (k * 5 + j * 3) % 12, 1 + (k + j * 9) % 28,
                      &tc);
      auto sections = buildTransitReading(natal, tc);
      TEST_ASSERT_EQUAL(5, static_cast<int>(sections.size()));
      for (const auto& s : sections) {
        TEST_ASSERT_FALSE(s.title.empty());
        TEST_ASSERT_TRUE(s.body.size() > 40);
        TEST_ASSERT_TRUE(validUtf8(s.body));
        TEST_ASSERT_TRUE(s.body.find("(null)") == std::string::npos);
      }
      ++count;
    }
  }
  double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  printf("\n%d 件のトランジット鑑定を生成（平均 %.2f ms/件、PC）\n", count, ms / count);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_text_tables);
  RUN_TEST(test_local_date_roundtrip);
  RUN_TEST(test_transits_brute_force);
  RUN_TEST(test_transit_houses);
  RUN_TEST(test_transit_reading_many);
  return UNITY_END();
}
