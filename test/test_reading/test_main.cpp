// 鑑定文の組み立てを検証する（pio test -e native）
#include <unity.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "astro_time.h"
#include "chart.h"
#include "reading.h"
#include "texts_ja.h"

using namespace astro;
using namespace reading;

void setUp() {}
void tearDown() {}

static bool validUtf8(const std::string& s) {
  size_t i = 0;
  while (i < s.size()) {
    unsigned char c = s[i];
    int n = c < 0x80 ? 0 : (c >> 5) == 0x6 ? 1 : (c >> 4) == 0xE ? 2 : (c >> 3) == 0x1E ? 3 : -1;
    if (n < 0 || i + n >= s.size() + (n == 0 ? 1 : 0)) return false;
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

static void test_text_tables() {
  using namespace reading::text;
  checkTable(kSunSign, 12, "kSunSign");
  checkTable(kMoonSign, 12, "kMoonSign");
  checkTable(kAscSign, 12, "kAscSign");
  checkTable(kMercurySign, 12, "kMercurySign");
  checkTable(kVenusSign, 12, "kVenusSign");
  checkTable(kMarsSign, 12, "kMarsSign");
  checkTable(kJupiterSign, 12, "kJupiterSign");
  checkTable(kSaturnSign, 12, "kSaturnSign");
  checkTable(kUranusSign, 12, "kUranusSign");
  checkTable(kNeptuneSign, 12, "kNeptuneSign");
  checkTable(kPlutoSign, 12, "kPlutoSign");
  checkTable(kSunHouse, 12, "kSunHouse");
  checkTable(kMoonHouse, 12, "kMoonHouse");
  checkTable(kElementStrong, 4, "kElementStrong");
  checkTable(kElementWeak, 4, "kElementWeak");
  checkTable(kModalityStrong, 3, "kModalityStrong");
  checkTable(kSunAdvice, 12, "kSunAdvice");
  checkTable(kMoonCare, 12, "kMoonCare");
  for (const auto& p : kPairTexts) {
    TEST_ASSERT_TRUE(p.a >= 0 && p.a < BODY_COUNT && p.b >= 0 && p.b < BODY_COUNT && p.a != p.b);
    checkTable(p.text, 3, "kPairTexts");
  }
}

// 1900〜2050年を約11日おきに、時刻あり・なしを交互に計算して全セクションを検査
static void test_all_charts_produce_reading() {
  int count = 0;
  int signSeen[12] = {0}, ascSeen[12] = {0}, houseSeen[12] = {0};
  for (int y = 1900; y <= 2050; ++y) {
    for (int m = 1; m <= 12; ++m) {
      for (int d = 3; d <= 25; d += 11) {
        bool known = (count % 3) != 0;
        BirthInput in{y, m, d, (count * 7) % 24, (count * 13) % 60, known, 35.6895, 139.6917};
        Chart c = computeChart(in);
        auto sections = buildReading(c);
        TEST_ASSERT_EQUAL(known ? 9 : 8, static_cast<int>(sections.size()));
        for (const auto& s : sections) {
          TEST_ASSERT_FALSE(s.title.empty());
          TEST_ASSERT_TRUE(s.body.size() > 40);
          TEST_ASSERT_TRUE(validUtf8(s.body));
          TEST_ASSERT_TRUE(s.body.find("(null)") == std::string::npos);
        }
        TEST_ASSERT_TRUE(validUtf8(summaryLine(c)));
        signSeen[c.body[MOON].sign]++;
        if (known) {
          ascSeen[c.ascSign]++;
          houseSeen[c.body[SUN].house - 1]++;
        }
        ++count;
      }
    }
  }
  for (int i = 0; i < 12; ++i) {
    TEST_ASSERT_TRUE(signSeen[i] > 0);
    TEST_ASSERT_TRUE(ascSeen[i] > 0);
    TEST_ASSERT_TRUE(houseSeen[i] > 0);
  }
  printf("\n%d 件の出生図で鑑定文を生成\n", count);
}

static void test_alt_sign_note_when_time_unknown() {
  // 月の星座がその日のうちに変わる日を探し、注記が入ることを確認
  for (int d = 1; d <= 28; ++d) {
    BirthInput in{1995, 6, d, 0, 0, false, 35.6895, 139.6917};
    Chart c = computeChart(in);
    if (c.body[MOON].altSign < 0) continue;
    auto sections = buildReading(c);
    TEST_ASSERT_TRUE(sections[1].body.find("可能性もあります") != std::string::npos);
    TEST_ASSERT_TRUE(summaryLine(c).find("か") != std::string::npos);
    return;
  }
  TEST_FAIL_MESSAGE("月の星座が変わる日が見つからない");
}

static void test_element_scores_total() {
  BirthInput in{1990, 5, 12, 14, 30, true, 35.6895, 139.6917};
  Chart c = computeChart(in);
  int e[4], m[3];
  elementScores(c, e);
  modalityScores(c, m);
  TEST_ASSERT_EQUAL(16, e[0] + e[1] + e[2] + e[3]);
  TEST_ASSERT_EQUAL(16, m[0] + m[1] + m[2]);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_text_tables);
  RUN_TEST(test_all_charts_produce_reading);
  RUN_TEST(test_alt_sign_note_when_time_unknown);
  RUN_TEST(test_element_scores_total);
  return UNITY_END();
}
