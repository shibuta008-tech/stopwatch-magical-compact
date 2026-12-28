// 相性（シナストリー）計算と鑑定文の検証（pio test -e native）
#include <unity.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>

#include "astro_math.h"
#include "chart.h"
#include "synastry.h"
#include "synastry_reading.h"
#include "texts_synastry_ja.h"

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

static void checkText(const char* t, const char* name, int i) {
  char msg[64];
  snprintf(msg, sizeof msg, "%s[%d]", name, i);
  TEST_ASSERT_NOT_NULL_MESSAGE(t, msg);
  TEST_ASSERT_TRUE_MESSAGE(strlen(t) > 20, msg);
  TEST_ASSERT_TRUE_MESSAGE(validUtf8(t), msg);
}

static void checkTable(const char* const* t, int n, const char* name) {
  for (int i = 0; i < n; ++i) checkText(t[i], name, i);
}

static Chart randomChart(std::mt19937& rng, bool timeKnown) {
  BirthInput in{1940 + static_cast<int>(rng() % 80), 1 + static_cast<int>(rng() % 12),
                1 + static_cast<int>(rng() % 28), static_cast<int>(rng() % 24),
                static_cast<int>(rng() % 60), timeKnown, 26.0 + (rng() % 1700) / 100.0,
                127.0 + (rng() % 1700) / 100.0};
  return computeChart(in);
}

static double pointLon(const Chart& c, int p) {
  if (p == NP_ASC) return c.houses.asc;
  if (p == NP_MC) return c.houses.mc;
  return c.body[p].lon;
}

static bool usable(const Chart& c, int p) {
  if (p == NP_MC) return false;
  if (p == NP_ASC) return c.hasHouses;
  if (p == MOON) return c.input.timeKnown;
  return true;
}

static bool compared(int p, int q) {
  bool socialP = p == JUPITER || p == SATURN, socialQ = q == JUPITER || q == SATURN;
  return !(p == NP_ASC && q == NP_ASC) && !(socialP && socialQ);
}

static void test_text_tables() {
  using namespace reading::text;
  checkTable(kSunElementPair, 10, "kSunElementPair");
  checkTable(kMoonElementPair, 10, "kMoonElementPair");
  checkTable(kSynGeneric, 3, "kSynGeneric");
  checkTable(kStarComment, 4, "kStarComment");
  checkTable(kAdviceElement, 3, "kAdviceElement");
  checkTable(kRomanceVenusMars, 3, "kRomanceVenusMars");
  const char* singles[] = {kQuietHeart,  kQuietAttraction, kQuietTalk,    kQuietGrowth,
                           kMoonAspectUnknown, kAscUnknown, kAdviceHarmony, kAdviceTension,
                           kAdviceBalanced, kAdviceFew, kAdviceSaturn, kRomanceGeneral};
  checkTable(singles, sizeof singles / sizeof singles[0], "single");
  for (int i = 0; i < 9; ++i) TEST_ASSERT_TRUE(strlen(kSynArea[i]) > 0);

  // 比べる組み合わせ 32 通りすべてに専用の文章がある（重複もない）
  int pairs = 0;
  for (int p = 0; p <= NP_ASC; ++p) {
    for (int q = p; q <= NP_ASC; ++q) {
      if (!compared(p, q)) continue;
      ++pairs;
      int found = 0;
      for (const auto& t : kSynPairTexts) {
        if ((t.a == p && t.b == q) || (t.a == q && t.b == p)) {
          ++found;
          checkTable(t.text, 3, natalPointName(p));
        }
      }
      char msg[64];
      snprintf(msg, sizeof msg, "%s-%s", natalPointName(p), natalPointName(q));
      TEST_ASSERT_EQUAL_INT_MESSAGE(1, found, msg);
    }
  }
  TEST_ASSERT_EQUAL_INT(32, pairs);
  TEST_ASSERT_EQUAL_INT(32, static_cast<int>(sizeof kSynPairTexts / sizeof kSynPairTexts[0]));
}

static void test_element_helpers() {
  TEST_ASSERT_EQUAL_INT(0, elementRelation(0, 0));
  TEST_ASSERT_EQUAL_INT(1, elementRelation(0, 2));  // 火と風
  TEST_ASSERT_EQUAL_INT(1, elementRelation(3, 1));  // 水と地
  TEST_ASSERT_EQUAL_INT(2, elementRelation(0, 3));  // 火と水
  bool seen[10] = {};
  for (int a = 0; a < 4; ++a) {
    for (int b = 0; b < 4; ++b) {
      int i = elementPairIndex(a, b);
      TEST_ASSERT_TRUE(i >= 0 && i < 10);
      TEST_ASSERT_EQUAL_INT(i, elementPairIndex(b, a));
      seen[i] = true;
    }
  }
  for (bool s : seen) TEST_ASSERT_TRUE(s);
  TEST_ASSERT_EQUAL_INT(0, elementPairIndex(0, 0));
  TEST_ASSERT_EQUAL_INT(6, elementPairIndex(1, 3));  // 地水
  TEST_ASSERT_EQUAL_INT(9, elementPairIndex(3, 3));
}

// 総当たりで角度を調べた結果と一致する（漏れも余分もない）
static void test_synastry_brute_force() {
  std::mt19937 rng(7);
  static SynastryChart sc;
  for (int n = 0; n < 150; ++n) {
    Chart A = randomChart(rng, n % 3 != 0);
    Chart B = randomChart(rng, n % 4 != 0);
    computeSynastry(A, B, &sc);
    int expected = 0;
    for (int p = 0; p < NATAL_POINT_COUNT; ++p) {
      for (int q = 0; q < NATAL_POINT_COUNT; ++q) {
        if (!usable(A, p) || !usable(B, q) || !compared(p, q)) continue;
        double dist = angularDistance(pointLon(A, p), pointLon(B, q));
        int type = -1;
        for (int t = 0; t < ASPECT_TYPE_COUNT && type < 0; ++t) {
          if (std::fabs(dist - aspectAngle(static_cast<AspectType>(t))) <=
              synastryOrb(p, q, static_cast<AspectType>(t)))
            type = t;
        }
        if (type < 0) continue;
        ++expected;
        bool found = false;
        for (int i = 0; i < sc.count; ++i) {
          const SynAspect& s = sc.aspects[i];
          if (s.a == p && s.b == q) {
            found = true;
            TEST_ASSERT_EQUAL_INT(type, s.type);
          }
        }
        TEST_ASSERT_TRUE(found);
      }
    }
    TEST_ASSERT_EQUAL_INT(expected, sc.count);
    for (int i = 1; i < sc.count; ++i) {
      TEST_ASSERT_TRUE(sc.aspects[i - 1].weight >= sc.aspects[i].weight);
    }
  }
}

// A と B を入れ替えても件数・点数・★は同じ
static void test_synastry_symmetric() {
  std::mt19937 rng(11);
  static SynastryChart ab, ba;
  for (int n = 0; n < 200; ++n) {
    Chart A = randomChart(rng, n % 2 == 0);
    Chart B = randomChart(rng, n % 3 == 0);
    computeSynastry(A, B, &ab);
    computeSynastry(B, A, &ba);
    TEST_ASSERT_EQUAL_INT(ab.count, ba.count);
    TEST_ASSERT_EQUAL_INT(ab.score, ba.score);
    TEST_ASSERT_EQUAL_INT(ab.stars, ba.stars);
  }
}

// 出生時刻が分からない人の月と ASC は比べない
static void test_unknown_time() {
  std::mt19937 rng(23);
  static SynastryChart sc;
  for (int n = 0; n < 100; ++n) {
    Chart A = randomChart(rng, false);
    Chart B = randomChart(rng, true);
    computeSynastry(A, B, &sc);
    for (int i = 0; i < sc.count; ++i) {
      TEST_ASSERT_NOT_EQUAL(MOON, sc.aspects[i].a);
      TEST_ASSERT_NOT_EQUAL(NP_ASC, sc.aspects[i].a);
      TEST_ASSERT_NOT_EQUAL(NP_MC, sc.aspects[i].a);
      TEST_ASSERT_NOT_EQUAL(NP_MC, sc.aspects[i].b);
    }
  }
}

// 同じ人同士なら太陽と太陽などが必ず合になり、★も高い
static void test_same_person() {
  BirthInput in{1990, 5, 12, 14, 30, true, 35.68, 139.69};
  Chart c = computeChart(in);
  static SynastryChart sc;
  computeSynastry(c, c, &sc);
  int conj = 0;
  for (int i = 0; i < sc.count; ++i) {
    const SynAspect& s = sc.aspects[i];
    if (s.a == s.b) {
      TEST_ASSERT_EQUAL_INT(CONJUNCTION, s.type);
      TEST_ASSERT_TRUE(s.orb < 1e-9);
      ++conj;
    }
  }
  TEST_ASSERT_EQUAL_INT(5, conj);  // 太陽・月・水星・金星・火星（木星・土星同士と ASC 同士は比べない）
  TEST_ASSERT_TRUE(sc.stars >= 4);
}

// 多数の組み合わせで鑑定文が欠けず、★が 2〜5 にほどよく散らばる
static void test_synastry_reading_many() {
  std::mt19937 rng(42);
  static SynastryChart sc;
  int stars[6] = {0};
  for (int n = 0; n < 300; ++n) {
    Chart A = randomChart(rng, n % 4 != 0);
    Chart B = randomChart(rng, n % 5 != 0);
    computeSynastry(A, B, &sc);
    TEST_ASSERT_TRUE(sc.score >= 0 && sc.score <= 100);
    TEST_ASSERT_TRUE(sc.stars >= 2 && sc.stars <= 5);
    stars[sc.stars]++;
    auto sections = buildSynastryReading(A, "わたし", B, "パートナー", sc, n % 2 == 0);
    TEST_ASSERT_EQUAL_INT(6, static_cast<int>(sections.size()));
    for (const auto& s : sections) {
      TEST_ASSERT_FALSE(s.title.empty());
      TEST_ASSERT_TRUE_MESSAGE(s.body.size() > 40, s.title.c_str());
      TEST_ASSERT_TRUE(validUtf8(s.body));
      TEST_ASSERT_TRUE(s.body.find("(null)") == std::string::npos);
    }
    TEST_ASSERT_TRUE(sections[0].body.find(starsLabel(sc.stars)) != std::string::npos);
    bool romanceNote = sections[2].body.find("恋人・夫婦として") != std::string::npos;
    TEST_ASSERT_EQUAL(n % 2 == 0, romanceNote);
  }
  for (int s = 2; s <= 5; ++s) {
    char msg[32];
    snprintf(msg, sizeof msg, "stars %d: %d", s, stars[s]);
    TEST_ASSERT_TRUE_MESSAGE(stars[s] >= 15, msg);   // 5% 以上
    TEST_ASSERT_TRUE_MESSAGE(stars[s] <= 165, msg);  // 55% 以下
  }
  TEST_ASSERT_EQUAL_STRING("★★★☆☆", starsLabel(3).c_str());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_text_tables);
  RUN_TEST(test_element_helpers);
  RUN_TEST(test_synastry_brute_force);
  RUN_TEST(test_synastry_symmetric);
  RUN_TEST(test_unknown_time);
  RUN_TEST(test_same_person);
  RUN_TEST(test_synastry_reading_many);
  return UNITY_END();
}
