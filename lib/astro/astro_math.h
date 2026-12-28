#pragma once
// 角度計算の共通ヘルパ（度単位）

#include <cmath>

namespace astro {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg2Rad = kPi / 180.0;
constexpr double kRad2Deg = 180.0 / kPi;

inline double norm360(double deg) {
  double r = std::fmod(deg, 360.0);
  return r < 0 ? r + 360.0 : r;
}

// -180〜+180 に正規化
inline double norm180(double deg) {
  double r = norm360(deg);
  return r > 180.0 ? r - 360.0 : r;
}

inline double sind(double deg) { return std::sin(deg * kDeg2Rad); }
inline double cosd(double deg) { return std::cos(deg * kDeg2Rad); }
inline double tand(double deg) { return std::tan(deg * kDeg2Rad); }
inline double asind(double x) { return std::asin(x) * kRad2Deg; }
inline double atan2d(double y, double x) { return std::atan2(y, x) * kRad2Deg; }

// 2つの黄経の間の角距離（0〜180）
inline double angularDistance(double a, double b) {
  return std::fabs(norm180(a - b));
}

}  // namespace astro
