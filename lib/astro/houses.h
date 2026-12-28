#pragma once
// アセンダント・MC・ハウスカスプ（プラシーダス）

namespace astro {

struct Houses {
  double asc;        // アセンダント（黄経, 度）
  double mc;         // MC（黄経, 度）
  double cusp[12];   // cusp[0] = 第1ハウス（=ASC）… cusp[11] = 第12ハウス
  bool placidus;     // false の場合は高緯度のためポルフィリー法で代用
};

// jdUT: 世界時のユリウス日, jdTT: 力学時のユリウス日, lat/lon: 北緯・東経が正（度）
Houses computeHouses(double jdUT, double jdTT, double latDeg, double lonDeg);

// 黄経がどのハウスにあるか（1〜12）
int houseOf(const Houses& h, double lon);

}  // namespace astro
