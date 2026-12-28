// 天体計算を Swiss Ephemeris の基準値と比較する（pio test -e native）
#include <unity.h>

#include <cmath>
#include <cstdio>

#include "astro_math.h"
#include "astro_time.h"
#include "chart.h"
#include "reference_data.h"

using namespace astro;

void setUp() {}
void tearDown() {}

static void test_julian_day() {
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 2451545.0, julianDay(2000, 1, 1, 12.0));
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 2436116.31, julianDay(1957, 10, 4, 0.81 * 24));  // Meeus 例7.a
}

static void test_japan_dst() {
  TEST_ASSERT_FALSE(isJapanDST(1948, 5, 1, 23, 59));
  TEST_ASSERT_TRUE(isJapanDST(1948, 5, 2, 1, 0));
  TEST_ASSERT_TRUE(isJapanDST(1949, 7, 15, 10, 0));
  TEST_ASSERT_TRUE(isJapanDST(1951, 9, 8, 23, 59));
  TEST_ASSERT_FALSE(isJapanDST(1951, 9, 9, 0, 30));
  TEST_ASSERT_FALSE(isJapanDST(1952, 7, 1, 12, 0));
  // 夏時間中は UT が1時間早くなる
  double jd = julianDayFromJapanLocal(1949, 7, 15, 10, 0);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, julianDay(1949, 7, 15, 0.0), jd);
}

static void test_against_swiss_ephemeris() {
  const double kTolBody[BODY_COUNT] = {0.1, 0.3, 0.1, 0.1, 0.1, 0.1, 0.1, 0.1, 0.1, 0.1};
  const double kTolAngle = 0.5;
  double maxErr[BODY_COUNT] = {0};
  double maxAsc = 0, maxMc = 0, maxCusp = 0;
  int n = sizeof(kRefCases) / sizeof(kRefCases[0]);
  char msg[160];

  for (int i = 0; i < n; ++i) {
    const RefCase& r = kRefCases[i];
    BirthInput in{r.y, r.m, r.d, r.h, r.mi, true, r.lat, r.lon};
    Chart c = computeChart(in);
    for (int b = 0; b < BODY_COUNT; ++b) {
      double err = angularDistance(c.body[b].lon, r.body[b]);
      if (err > maxErr[b]) maxErr[b] = err;
      snprintf(msg, sizeof msg, "%04d-%02d-%02d %02d:%02d %s err=%.4f", r.y, r.m, r.d, r.h, r.mi,
               bodyName(static_cast<Body>(b)), err);
      TEST_ASSERT_TRUE_MESSAGE(err <= kTolBody[b], msg);
    }
    double eAsc = angularDistance(c.houses.asc, r.asc);
    double eMc = angularDistance(c.houses.mc, r.mc);
    maxAsc = std::fmax(maxAsc, eAsc);
    maxMc = std::fmax(maxMc, eMc);
    snprintf(msg, sizeof msg, "case %d ASC err=%.4f MC err=%.4f", i, eAsc, eMc);
    TEST_ASSERT_TRUE_MESSAGE(eAsc <= kTolAngle && eMc <= kTolAngle, msg);
    for (int k = 0; k < 12; ++k) {
      double e = angularDistance(c.houses.cusp[k], r.cusp[k]);
      maxCusp = std::fmax(maxCusp, e);
      snprintf(msg, sizeof msg, "case %d cusp %d err=%.4f", i, k + 1, e);
      TEST_ASSERT_TRUE_MESSAGE(e <= kTolAngle, msg);
    }
  }

  printf("\n最大誤差（度）: ");
  for (int b = 0; b < BODY_COUNT; ++b) printf("%s %.4f  ", bodyName(static_cast<Body>(b)), maxErr[b]);
  printf("\nASC %.4f  MC %.4f  カスプ %.4f  （%d件）\n", maxAsc, maxMc, maxCusp, n);
}

static void test_time_unknown() {
  // 1990-03-21 は太陽が牡羊座へ入る日、月は1日で約13度動く
  BirthInput in{1990, 3, 21, 0, 0, false, 35.6895, 139.6917};
  Chart c = computeChart(in);
  TEST_ASSERT_FALSE(c.hasHouses);
  TEST_ASSERT_EQUAL(-1, c.ascSign);
  for (int b = 0; b < BODY_COUNT; ++b) TEST_ASSERT_EQUAL(0, c.body[b].house);
}

static void test_retrograde_and_aspects() {
  BirthInput in{2000, 1, 1, 0, 0, true, 35.6895, 139.6917};
  Chart c = computeChart(in);
  TEST_ASSERT_FALSE(c.body[SUN].retro);
  TEST_ASSERT_FALSE(c.body[MOON].retro);
  TEST_ASSERT_TRUE(c.aspectCount > 0);
  for (int i = 0; i < c.aspectCount; ++i) {
    const Aspect& a = c.aspects[i];
    double d = angularDistance(c.body[a.a].lon, c.body[a.b].lon);
    TEST_ASSERT_DOUBLE_WITHIN(8.0, aspectAngle(a.type), d);
  }
  // 1・4・7・10ハウスのカスプは ASC/IC/DSC/MC
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, c.houses.asc, c.houses.cusp[0]);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, c.houses.mc, c.houses.cusp[9]);
  for (int b = 0; b < BODY_COUNT; ++b) {
    TEST_ASSERT_TRUE(c.body[b].house >= 1 && c.body[b].house <= 12);
  }
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_julian_day);
  RUN_TEST(test_japan_dst);
  RUN_TEST(test_against_swiss_ephemeris);
  RUN_TEST(test_time_unknown);
  RUN_TEST(test_retrograde_and_aspects);
  return UNITY_END();
}
