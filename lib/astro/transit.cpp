#include "transit.h"

#include <cmath>
#include <cstring>
#include <type_traits>

#include "astro_math.h"
#include "astro_time.h"

namespace astro {

namespace {

constexpr double kAngles[ASPECT_TYPE_COUNT] = {0, 60, 90, 120, 180};

// 範囲の端を探すときの刻み（日）と探索する最大日数
struct ScanParams {
  int step;
  int range;
};

ScanParams scanParams(Body t) {
  switch (t) {
    case SUN:
    case MERCURY:
    case VENUS: return {1, 45};
    case MARS: return {1, 150};
    case JUPITER: return {3, 400};
    case SATURN: return {4, 500};
    default: return {5, 900};
  }
}

struct Scanner {
  Body body;
  double target;
  double angle;
  double limit;

  double orbAt(double jdUT) const {
    double lon = geocentricLongitude(body, utToTT(jdUT));
    return std::fabs(angularDistance(lon, target) - angle);
  }

  // jd から dir 方向（+1 未来 / -1 過去）へ、許容範囲内にとどまる最後の日を探す
  double edge(double jd, int dir, double* peakOrb, double* peakJD, bool* open) const {
    ScanParams sp = scanParams(body);
    *open = false;
    for (int k = sp.step; k <= sp.range; k += sp.step) {
      double x = jd + dir * k;
      double o = orbAt(x);
      if (o > limit) {
        // 1日刻みで詰める
        double last = jd + dir * (k - sp.step);
        for (int i = 1; i < sp.step; ++i) {
          double y = jd + dir * (k - sp.step + i);
          double oy = orbAt(y);
          if (oy > limit) return last;
          if (oy < *peakOrb) *peakOrb = oy, *peakJD = y;
          last = y;
        }
        return last;
      }
      if (o < *peakOrb) *peakOrb = o, *peakJD = x;
    }
    *open = true;
    return jd + dir * sp.range;
  }
};

}  // namespace

bool natalPointLon(const Chart& c, int p, double* lon) {
  if (p == NP_ASC || p == NP_MC) {
    if (!c.hasHouses) return false;
    *lon = p == NP_ASC ? c.houses.asc : c.houses.mc;
    return true;
  }
  // 出生時刻が分からないと月の位置は ±6° ずれるので、狭い許容誤差では判定しない
  if (p == MOON && !c.input.timeKnown) return false;
  *lon = c.body[p].lon;
  return true;
}

const char* natalPointName(int p) {
  if (p == NP_ASC) return "ASC";
  if (p == NP_MC) return "MC";
  return bodyName(static_cast<Body>(p));
}

double transitOrb(Body t, AspectType type) {
  double orb;
  switch (t) {
    case SUN:
    case MARS: orb = 1.5; break;
    case MERCURY:
    case VENUS: orb = 1.0; break;
    case JUPITER:
    case SATURN: orb = 2.0; break;
    default: orb = 1.5; break;
  }
  if (type == SEXTILE) orb *= 0.75;
  return orb;
}

void computeTransits(const Chart& natal, int year, int month, int day, TransitChart* out) {
  static_assert(std::is_trivially_copyable<TransitChart>::value, "memset で初期化するため");
  std::memset(out, 0, sizeof *out);  // 一時オブジェクトをスタックに作らない
  TransitChart& tc = *out;
  tc.year = year;
  tc.month = month;
  tc.day = day;
  tc.jdUT = julianDayFromJapanLocal(year, month, day, 12, 0);
  double jdTT = utToTT(tc.jdUT);
  tc.solarHouses = !natal.hasHouses;

  for (int i = 0; i < BODY_COUNT; ++i) {
    Body b = static_cast<Body>(i);
    double lon = geocentricLongitude(b, jdTT);
    double speed = norm180(geocentricLongitude(b, jdTT + 0.5) - geocentricLongitude(b, jdTT - 0.5));
    BodyPos& p = tc.body[i];
    p.lon = lon;
    p.speed = speed;
    p.sign = signOf(lon);
    p.deg = lon - p.sign * 30.0;
    p.retro = speed < 0;
    p.altSign = -1;
    if (natal.hasHouses) p.house = houseOf(natal.houses, lon);
    else p.house = (p.sign - natal.body[SUN].sign + 12) % 12 + 1;
  }

  tc.aspectCount = 0;
  for (int t = SUN; t < BODY_COUNT; ++t) {
    if (t == MOON) continue;  // 月は数時間で通り過ぎるので星座とハウスだけ扱う
    Body tb = static_cast<Body>(t);
    for (int p = 0; p < NATAL_POINT_COUNT; ++p) {
      double target;
      if (!natalPointLon(natal, p, &target)) continue;
      double dist = angularDistance(tc.body[t].lon, target);
      for (int a = 0; a < ASPECT_TYPE_COUNT; ++a) {
        AspectType type = static_cast<AspectType>(a);
        double limit = transitOrb(tb, type);
        double orb = std::fabs(dist - kAngles[a]);
        if (orb > limit) continue;
        if (tc.aspectCount >= kMaxTransitAspects) break;

        Scanner sc{tb, target, kAngles[a], limit};
        TransitAspect& ta = tc.aspects[tc.aspectCount++];
        ta.transit = tb;
        ta.natal = p;
        ta.type = type;
        ta.orb = orb;
        ta.applying = sc.orbAt(tc.jdUT + 1.0) < orb;
        double peakOrb = orb, peakJD = tc.jdUT;
        ta.startJD = sc.edge(tc.jdUT, -1, &peakOrb, &peakJD, &ta.startOpen);
        ta.endJD = sc.edge(tc.jdUT, +1, &peakOrb, &peakJD, &ta.endOpen);
        ta.peakJD = peakJD;
        break;
      }
    }
  }
}

}  // namespace astro
