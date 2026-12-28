#include "houses.h"

#include <cmath>

#include "astro_math.h"
#include "ephemeris.h"

namespace astro {

namespace {

// 赤経 ra を持つ黄道上の点の黄経
double eclipticFromRA(double ra, double eps) { return norm360(atan2d(sind(ra), cosd(ra) * cosd(eps))); }

// プラシーダスのカスプ。fraction: 半日周弧の何分の何進んだ位置か
//   aboveHorizon=true : MC から東へ fraction × 半昼弧（第11・12ハウス）
//   aboveHorizon=false: IC から東へ戻る fraction × 半夜弧（第2・3ハウス）
bool placidusCusp(double ramc, double eps, double lat, double fraction, bool aboveHorizon,
                  double* out) {
  double ra = aboveHorizon ? ramc + 90.0 * fraction : ramc + 180.0 - 90.0 * fraction;
  double lon = eclipticFromRA(ra, eps);
  for (int k = 0; k < 50; ++k) {
    double decl = asind(sind(eps) * sind(lon));
    double x = tand(lat) * tand(decl);
    if (std::fabs(x) >= 1.0) return false;  // 周極（高緯度）
    double ad = asind(x);                   // 赤経差
    double newRa = aboveHorizon ? ramc + fraction * (90.0 + ad)
                                : ramc + 180.0 - fraction * (90.0 - ad);
    double newLon = eclipticFromRA(newRa, eps);
    double diff = std::fabs(norm180(newLon - lon));
    lon = newLon;
    if (diff < 1e-7) break;
  }
  *out = lon;
  return true;
}

}  // namespace

Houses computeHouses(double jdUT, double jdTT, double latDeg, double lonDeg) {
  Houses h{};
  double eps = meanObliquity(jdTT);
  double ramc = norm360(greenwichSiderealDeg(jdUT) + lonDeg);

  h.mc = eclipticFromRA(ramc, eps);
  h.asc = norm360(atan2d(cosd(ramc), -(sind(ramc) * cosd(eps) + tand(latDeg) * sind(eps))));

  h.cusp[0] = h.asc;
  h.cusp[3] = norm360(h.mc + 180.0);
  h.cusp[6] = norm360(h.asc + 180.0);
  h.cusp[9] = h.mc;

  double c11, c12, c2, c3;
  bool ok = placidusCusp(ramc, eps, latDeg, 1.0 / 3.0, true, &c11) &&
            placidusCusp(ramc, eps, latDeg, 2.0 / 3.0, true, &c12) &&
            placidusCusp(ramc, eps, latDeg, 2.0 / 3.0, false, &c2) &&
            placidusCusp(ramc, eps, latDeg, 1.0 / 3.0, false, &c3);
  if (!ok) {
    // ポルフィリー法: MC〜ASC 等の各象限を3等分
    double q1 = norm360(h.asc - h.mc);  // MC→ASC
    double q2 = 180.0 - q1;             // ASC→IC
    c11 = norm360(h.mc + q1 / 3.0);
    c12 = norm360(h.mc + q1 * 2.0 / 3.0);
    c2 = norm360(h.asc + q2 / 3.0);
    c3 = norm360(h.asc + q2 * 2.0 / 3.0);
  }
  h.placidus = ok;
  h.cusp[10] = c11;
  h.cusp[11] = c12;
  h.cusp[1] = c2;
  h.cusp[2] = c3;
  h.cusp[4] = norm360(c11 + 180.0);
  h.cusp[5] = norm360(c12 + 180.0);
  h.cusp[7] = norm360(c2 + 180.0);
  h.cusp[8] = norm360(c3 + 180.0);
  return h;
}

int houseOf(const Houses& h, double lon) {
  for (int i = 0; i < 12; ++i) {
    double start = h.cusp[i];
    double end = h.cusp[(i + 1) % 12];
    double span = norm360(end - start);
    if (norm360(lon - start) < span) return i + 1;
  }
  return 1;
}

}  // namespace astro
