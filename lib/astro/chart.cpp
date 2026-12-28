#include "chart.h"

#include <cmath>

#include "astro_math.h"
#include "astro_time.h"

namespace astro {

namespace {

constexpr double kAspectAngles[ASPECT_TYPE_COUNT] = {0, 60, 90, 120, 180};

double orbFor(Body a, Body b, AspectType t) {
  bool luminary = a == SUN || a == MOON || b == SUN || b == MOON;
  double orb = luminary ? 8.0 : 6.0;
  if (t == SEXTILE) orb *= 0.6;  // セクスタイルは控えめに
  return orb;
}

void fillPosition(BodyPos* p, double lon, double speed) {
  p->lon = lon;
  p->speed = speed;
  p->sign = signOf(lon);
  p->deg = lon - p->sign * 30.0;
  p->retro = speed < 0;
  p->house = 0;
  p->altSign = -1;
}

}  // namespace

Chart computeChart(const BirthInput& in) {
  Chart c{};
  c.input = in;
  int hour = in.timeKnown ? in.hour : 12;
  int minute = in.timeKnown ? in.minute : 0;
  c.jdUT = julianDayFromJapanLocal(in.year, in.month, in.day, hour, minute);
  double jdTT = utToTT(c.jdUT);

  for (int i = 0; i < BODY_COUNT; ++i) {
    Body b = static_cast<Body>(i);
    double lon = geocentricLongitude(b, jdTT);
    double before = geocentricLongitude(b, jdTT - 0.5);
    double after = geocentricLongitude(b, jdTT + 0.5);
    fillPosition(&c.body[i], lon, norm180(after - before));
  }

  if (!in.timeKnown) {
    // その日の 0:00 と 24:00 で星座が違う天体は「どちらか」とする
    double jd0 = utToTT(julianDayFromJapanLocal(in.year, in.month, in.day, 0, 0));
    for (int i = 0; i < BODY_COUNT; ++i) {
      Body b = static_cast<Body>(i);
      int s0 = signOf(geocentricLongitude(b, jd0));
      int s1 = signOf(geocentricLongitude(b, jd0 + 1.0));
      if (s0 != s1) c.body[i].altSign = (c.body[i].sign == s0) ? s1 : s0;
    }
  }

  c.hasHouses = in.timeKnown;
  if (c.hasHouses) {
    c.houses = computeHouses(c.jdUT, jdTT, in.latitude, in.longitude);
    c.ascSign = signOf(c.houses.asc);
    c.mcSign = signOf(c.houses.mc);
    for (int i = 0; i < BODY_COUNT; ++i) c.body[i].house = houseOf(c.houses, c.body[i].lon);
  } else {
    c.ascSign = -1;
    c.mcSign = -1;
  }

  c.aspectCount = 0;
  for (int i = 0; i < BODY_COUNT; ++i) {
    for (int j = i + 1; j < BODY_COUNT; ++j) {
      double dist = angularDistance(c.body[i].lon, c.body[j].lon);
      for (int t = 0; t < ASPECT_TYPE_COUNT; ++t) {
        AspectType type = static_cast<AspectType>(t);
        double orb = std::fabs(dist - kAspectAngles[t]);
        if (orb <= orbFor(static_cast<Body>(i), static_cast<Body>(j), type)) {
          c.aspects[c.aspectCount++] = {static_cast<Body>(i), static_cast<Body>(j), type, orb};
          break;
        }
      }
    }
  }
  return c;
}

const char* signName(int sign) {
  static const char* const k[] = {"牡羊座", "牡牛座", "双子座", "蟹座", "獅子座", "乙女座",
                                  "天秤座", "蠍座", "射手座", "山羊座", "水瓶座", "魚座"};
  return k[((sign % 12) + 12) % 12];
}

const char* signKanji(int sign) {
  static const char* const k[] = {"羊", "牛", "双", "蟹", "獅", "乙",
                                  "秤", "蠍", "射", "山", "瓶", "魚"};
  return k[((sign % 12) + 12) % 12];
}

const char* bodyName(Body b) {
  static const char* const k[] = {"太陽", "月",   "水星",   "金星",   "火星",
                                  "木星", "土星", "天王星", "海王星", "冥王星"};
  return k[b];
}

const char* bodyKanji(Body b) {
  static const char* const k[] = {"日", "月", "水", "金", "火", "木", "土", "天", "海", "冥"};
  return k[b];
}

const char* aspectName(AspectType t) {
  static const char* const k[] = {"合", "セクスタイル", "スクエア", "トライン", "オポジション"};
  return k[t];
}

const char* elementName(int e) {
  static const char* const k[] = {"火", "地", "風", "水"};
  return k[e & 3];
}

const char* modalityName(int m) {
  static const char* const k[] = {"活動", "不動", "柔軟"};
  return k[m % 3];
}

double aspectAngle(AspectType t) { return kAspectAngles[t]; }

}  // namespace astro
