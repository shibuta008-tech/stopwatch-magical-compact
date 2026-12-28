#pragma once
// 天体位置の計算
// 軌道要素と摂動項は Paul Schlyter "How to compute planetary positions" に基づく。
// 精度の目安（1900〜2050年）: 太陽・惑星 約1〜2分角、月 約2〜4分角。

namespace astro {

enum Body {
  SUN = 0,
  MOON,
  MERCURY,
  VENUS,
  MARS,
  JUPITER,
  SATURN,
  URANUS,
  NEPTUNE,
  PLUTO,
  BODY_COUNT
};

// 地心黄経（当日の春分点基準、度）。jdTT は力学時のユリウス日
double geocentricLongitude(Body body, double jdTT);

// 平均黄道傾斜角（度）
double meanObliquity(double jdTT);

// グリニッジ平均恒星時（度）。jdUT は世界時のユリウス日
double greenwichSiderealDeg(double jdUT);

}  // namespace astro
