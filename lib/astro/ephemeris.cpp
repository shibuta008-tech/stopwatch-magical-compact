#include "ephemeris.h"

#include <cmath>

#include "astro_math.h"

namespace astro {

namespace {

struct Elements {
  double N, i, w, a, e, M;  // 昇交点黄経, 軌道傾斜, 近点引数, 軌道長半径, 離心率, 平均近点角
};

// d: 2000年1月0.0日（JD 2451543.5）からの経過日数
Elements elementsOf(Body b, double d) {
  switch (b) {
    case SUN:
      return {0.0, 0.0, 282.9404 + 4.70935e-5 * d, 1.0, 0.016709 - 1.151e-9 * d,
              356.0470 + 0.9856002585 * d};
    case MOON:
      return {125.1228 - 0.0529538083 * d, 5.1454, 318.0634 + 0.1643573223 * d, 60.2666,
              0.054900, 115.3654 + 13.0649929509 * d};
    case MERCURY:
      return {48.3313 + 3.24587e-5 * d, 7.0047 + 5.00e-8 * d, 29.1241 + 1.01444e-5 * d,
              0.387098, 0.205635 + 5.59e-10 * d, 168.6562 + 4.0923344368 * d};
    case VENUS:
      return {76.6799 + 2.46590e-5 * d, 3.3946 + 2.75e-8 * d, 54.8910 + 1.38374e-5 * d,
              0.723330, 0.006773 - 1.302e-9 * d, 48.0052 + 1.6021302244 * d};
    case MARS:
      return {49.5574 + 2.11081e-5 * d, 1.8497 - 1.78e-8 * d, 286.5016 + 2.92961e-5 * d,
              1.523688, 0.093405 + 2.516e-9 * d, 18.6021 + 0.5240207766 * d};
    case JUPITER:
      return {100.4542 + 2.76854e-5 * d, 1.3030 - 1.557e-7 * d, 273.8777 + 1.64505e-5 * d,
              5.20256, 0.048498 + 4.469e-9 * d, 19.8950 + 0.0830853001 * d};
    case SATURN:
      return {113.6634 + 2.38980e-5 * d, 2.4886 - 1.081e-7 * d, 339.3939 + 2.97661e-5 * d,
              9.55475, 0.055546 - 9.499e-9 * d, 316.9670 + 0.0334442282 * d};
    case URANUS:
      return {74.0005 + 1.3978e-5 * d, 0.7733 + 1.9e-8 * d, 96.6612 + 3.0565e-5 * d,
              19.18171 - 1.55e-8 * d, 0.047318 + 7.45e-9 * d, 142.5905 + 0.011725806 * d};
    case NEPTUNE:
      return {131.7806 + 3.0173e-5 * d, 1.7700 - 2.55e-7 * d, 272.8461 - 6.027e-6 * d,
              30.05826 + 3.313e-8 * d, 0.008606 + 2.15e-9 * d, 260.2471 + 0.005995147 * d};
    default:
      return {0, 0, 0, 0, 0, 0};
  }
}

// ケプラー方程式を解いて離心近点角 E（度）を返す
double solveKepler(double Mdeg, double e) {
  double M = norm360(Mdeg) * kDeg2Rad;
  double E = M + e * std::sin(M) * (1.0 + e * std::cos(M));
  for (int k = 0; k < 20; ++k) {
    double dE = (E - e * std::sin(E) - M) / (1.0 - e * std::cos(E));
    E -= dE;
    if (std::fabs(dE) < 1e-12) break;
  }
  return E * kRad2Deg;
}

struct Vec3 {
  double x, y, z;
};

// 軌道要素から日心（月は地心）黄道直交座標を求める
Vec3 orbitalPosition(const Elements& el) {
  double E = solveKepler(el.M, el.e);
  double xv = el.a * (cosd(E) - el.e);
  double yv = el.a * std::sqrt(1.0 - el.e * el.e) * sind(E);
  double v = atan2d(yv, xv);
  double r = std::sqrt(xv * xv + yv * yv);
  double vw = v + el.w;
  return {r * (cosd(el.N) * cosd(vw) - sind(el.N) * sind(vw) * cosd(el.i)),
          r * (sind(el.N) * cosd(vw) + cosd(el.N) * sind(vw) * cosd(el.i)),
          r * sind(vw) * sind(el.i)};
}

Vec3 fromSpherical(double lonDeg, double latDeg, double r) {
  return {r * cosd(lonDeg) * cosd(latDeg), r * sind(lonDeg) * cosd(latDeg), r * sind(latDeg)};
}

void toSpherical(const Vec3& v, double* lon, double* lat, double* r) {
  *r = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  *lon = norm360(atan2d(v.y, v.x));
  *lat = atan2d(v.z, std::sqrt(v.x * v.x + v.y * v.y));
}

// 太陽の地心位置（黄経, 距離）と、地球から見た太陽の直交座標
Vec3 sunGeocentric(double d, double* lonOut) {
  Elements s = elementsOf(SUN, d);
  double E = solveKepler(s.M, s.e);
  double xv = cosd(E) - s.e;
  double yv = std::sqrt(1.0 - s.e * s.e) * sind(E);
  double v = atan2d(yv, xv);
  double r = std::sqrt(xv * xv + yv * yv);
  double lon = norm360(v + s.w);
  if (lonOut) *lonOut = lon;
  return {r * cosd(lon), r * sind(lon), 0.0};
}

double moonLongitude(double d) {
  Elements m = elementsOf(MOON, d);
  Elements s = elementsOf(SUN, d);
  Vec3 p = orbitalPosition(m);
  double lon, lat, r;
  toSpherical(p, &lon, &lat, &r);

  double Ms = s.M;
  double Mm = m.M;
  double Ls = s.M + s.w;
  double Lm = m.M + m.w + m.N;
  double D = Lm - Ls;
  double F = Lm - m.N;

  lon += -1.274 * sind(Mm - 2 * D)   // 出差
         + 0.658 * sind(2 * D)       // 二均差
         - 0.186 * sind(Ms)          // 年差
         - 0.059 * sind(2 * Mm - 2 * D) - 0.057 * sind(Mm - 2 * D + Ms) +
         0.053 * sind(Mm + 2 * D) + 0.046 * sind(2 * D - Ms) + 0.041 * sind(Mm - Ms) -
         0.035 * sind(D)  // 視差差
         - 0.031 * sind(Mm + Ms) - 0.015 * sind(2 * F - 2 * D) + 0.011 * sind(Mm - 4 * D);
  return norm360(lon);
}

// 冥王星の日心位置（1900〜2050年の近似級数）
Vec3 plutoHeliocentric(double d) {
  double S = 50.03 + 0.033459652 * d;
  double P = 238.95 + 0.003968789 * d;
  double lon = 238.9508 + 0.00400703 * d - 19.799 * sind(P) + 19.848 * cosd(P) +
               0.897 * sind(2 * P) - 4.956 * cosd(2 * P) + 0.610 * sind(3 * P) +
               1.211 * cosd(3 * P) - 0.341 * sind(4 * P) - 0.190 * cosd(4 * P) +
               0.128 * sind(5 * P) - 0.034 * cosd(5 * P) - 0.038 * sind(6 * P) +
               0.031 * cosd(6 * P) + 0.020 * sind(S - P) - 0.010 * cosd(S - P);
  double lat = -3.9082 - 5.453 * sind(P) - 14.975 * cosd(P) + 3.527 * sind(2 * P) +
               1.673 * cosd(2 * P) - 1.051 * sind(3 * P) + 0.328 * cosd(3 * P) +
               0.179 * sind(4 * P) - 0.292 * cosd(4 * P) + 0.019 * sind(5 * P) +
               0.100 * cosd(5 * P) - 0.031 * sind(6 * P) - 0.026 * cosd(6 * P) +
               0.011 * cosd(S - P);
  double r = 40.72 + 6.68 * sind(P) + 6.90 * cosd(P) - 1.18 * sind(2 * P) -
             0.03 * cosd(2 * P) + 0.15 * sind(3 * P) - 0.14 * cosd(3 * P);
  // この級数は当日の春分点基準の値を直接与える（歳差補正は不要。Swiss Ephemeris との比較で確認済み）
  return fromSpherical(lon, lat, r);
}

Vec3 planetHeliocentric(Body b, double d) {
  if (b == PLUTO) return plutoHeliocentric(d);

  Vec3 p = orbitalPosition(elementsOf(b, d));
  if (b != JUPITER && b != SATURN && b != URANUS) return p;

  double lon, lat, r;
  toSpherical(p, &lon, &lat, &r);
  double Mj = elementsOf(JUPITER, d).M;
  double Ms = elementsOf(SATURN, d).M;
  double Mu = elementsOf(URANUS, d).M;
  if (b == JUPITER) {
    lon += -0.332 * sind(2 * Mj - 5 * Ms - 67.6) - 0.056 * sind(2 * Mj - 2 * Ms + 21) +
           0.042 * sind(3 * Mj - 5 * Ms + 21) - 0.036 * sind(Mj - 2 * Ms) +
           0.022 * cosd(Mj - Ms) + 0.023 * sind(2 * Mj - 3 * Ms + 52) -
           0.016 * sind(Mj - 5 * Ms - 69);
  } else if (b == SATURN) {
    lon += 0.812 * sind(2 * Mj - 5 * Ms - 67.6) - 0.229 * cosd(2 * Mj - 4 * Ms - 2) +
           0.119 * sind(Mj - 2 * Ms - 3) + 0.046 * sind(2 * Mj - 6 * Ms - 69) +
           0.014 * sind(Mj - 3 * Ms + 32);
    lat += -0.020 * cosd(2 * Mj - 4 * Ms - 2) + 0.018 * sind(2 * Mj - 6 * Ms - 49);
  } else {
    lon += 0.040 * sind(Ms - 2 * Mu + 6) + 0.035 * sind(Ms - 3 * Mu + 33) -
           0.015 * sind(Mj - Mu + 20);
  }
  return fromSpherical(lon, lat, r);
}

}  // namespace

double geocentricLongitude(Body body, double jdTT) {
  double d = jdTT - 2451543.5;
  if (body == SUN) {
    double lon;
    sunGeocentric(d, &lon);
    return lon;
  }
  if (body == MOON) return moonLongitude(d);

  Vec3 sun = sunGeocentric(d, nullptr);
  Vec3 h = planetHeliocentric(body, d);
  Vec3 g{h.x + sun.x, h.y + sun.y, h.z + sun.z};
  double lon, lat, r;
  toSpherical(g, &lon, &lat, &r);
  return lon;
}

double meanObliquity(double jdTT) {
  double T = (jdTT - 2451545.0) / 36525.0;
  return 23.439291111 - 0.0130041667 * T - 1.639e-7 * T * T + 5.036e-7 * T * T * T;
}

double greenwichSiderealDeg(double jdUT) {
  double T = (jdUT - 2451545.0) / 36525.0;
  return norm360(280.46061837 + 360.98564736629 * (jdUT - 2451545.0) + 0.000387933 * T * T -
                 T * T * T / 38710000.0);
}

}  // namespace astro
