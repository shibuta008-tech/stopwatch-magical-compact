#include "synastry.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <type_traits>

#include "astro_math.h"

namespace astro {

namespace {

bool isAngle(int p) { return p == NP_ASC || p == NP_MC; }

bool isSocial(int p) { return p == JUPITER || p == SATURN; }

// 点の重み（相性で大事な点ほど大きい）
double pointWeight(int p) {
  static const double w[NATAL_POINT_COUNT] = {10, 10, 5, 8, 6, 4, 5, 7, 3};
  return w[p];
}

// 1件のアスペクトが点数に与える量
double contribution(const SynAspect& s) {
  bool saturn = s.a == SATURN || s.b == SATURN;
  switch (s.type) {
    case TRINE: return s.weight;
    case SEXTILE: return s.weight * 0.8;
    case CONJUNCTION: return saturn ? 0.0 : s.weight * 0.8;
    default: return -s.weight * (saturn ? 0.7 : 0.5);  // 摩擦も結びつきの一部なので控えめに
  }
}

double elementPoints(int signA, int signB) {
  switch (elementRelation(elementOf(signA), elementOf(signB))) {
    case 0: return 6;
    case 1: return 4;
    default: return -1;
  }
}

// 月星座がその日のうちに変わる（出生時刻不明）なら、月のエレメントは比べない
bool moonSignSure(const Chart& c) { return c.body[MOON].altSign < 0; }

}  // namespace

double synastryOrb(int a, int b, AspectType type) {
  double orb;
  if (a == SUN || a == MOON || b == SUN || b == MOON) orb = 6.0;
  else if (isAngle(a) || isAngle(b) || isSocial(a) || isSocial(b)) orb = 4.0;
  else orb = 5.0;
  if (type == SEXTILE) orb *= 0.75;
  return orb;
}

int elementRelation(int e1, int e2) {
  if (e1 == e2) return 0;
  // 火(0)と風(2)、地(1)と水(3)
  if ((e1 & 1) == (e2 & 1)) return 1;
  return 2;
}

int elementPairIndex(int e1, int e2) {
  if (e1 > e2) std::swap(e1, e2);
  return e1 * 4 - e1 * (e1 - 1) / 2 + (e2 - e1);
}

void computeSynastry(const Chart& A, const Chart& B, SynastryChart* out) {
  static_assert(std::is_trivially_copyable<SynastryChart>::value, "memset で初期化するため");
  std::memset(out, 0, sizeof *out);
  SynastryChart& sc = *out;

  for (int p = 0; p < NATAL_POINT_COUNT; ++p) {
    if (p == NP_MC) continue;
    double lonA;
    if (!natalPointLon(A, p, &lonA)) continue;
    for (int q = 0; q < NATAL_POINT_COUNT; ++q) {
      // MC（社会での立場）は相性にはあまり効かないので比べない
      if (q == NP_MC || (isAngle(p) && isAngle(q))) continue;
      // 木星・土星同士は年齢が近いと必ず重なるので個人の相性としては見ない
      if (isSocial(p) && isSocial(q)) continue;
      double lonB;
      if (!natalPointLon(B, q, &lonB)) continue;
      double dist = angularDistance(lonA, lonB);
      for (int t = 0; t < ASPECT_TYPE_COUNT; ++t) {
        AspectType type = static_cast<AspectType>(t);
        double limit = synastryOrb(p, q, type);
        double orb = std::fabs(dist - aspectAngle(type));
        if (orb > limit) continue;
        SynAspect& s = sc.aspects[sc.count++];
        s.a = p;
        s.b = q;
        s.type = type;
        s.orb = orb;
        s.weight = (pointWeight(p) + pointWeight(q)) * 0.5 * (1.0 - 0.5 * orb / limit);
        break;
      }
    }
  }
  std::sort(sc.aspects, sc.aspects + sc.count, [](const SynAspect& x, const SynAspect& y) {
    if (x.weight != y.weight) return x.weight > y.weight;
    return x.orb < y.orb;
  });

  double total = 0;
  for (int i = 0; i < sc.count; ++i) total += contribution(sc.aspects[i]);

  int sunA = A.body[SUN].sign, sunB = B.body[SUN].sign;
  total += elementPoints(sunA, sunB);
  if (moonSignSure(A) && moonSignSure(B)) total += elementPoints(A.body[MOON].sign, B.body[MOON].sign);
  if (moonSignSure(B)) total += elementPoints(sunA, B.body[MOON].sign) * 0.5;
  if (moonSignSure(A)) total += elementPoints(A.body[MOON].sign, sunB) * 0.5;

  // 無作為な2人の組み合わせで total の下から4割の位置がおよそ 18 なので、それを 50 点（★4 の下限）にする。
  // ★の割合はおよそ ★2:1割 ★3:3割 ★4:4割 ★5:2割（tools/demo の --calibrate で確認）
  int score = static_cast<int>(std::lround(50.0 + (total - 18.0) * 1.25));
  sc.score = std::min(100, std::max(0, score));
  sc.stars = sc.score >= 72 ? 5 : sc.score >= 50 ? 4 : sc.score >= 30 ? 3 : 2;
}

}  // namespace astro
