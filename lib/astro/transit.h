#pragma once
// トランジット（指定日の天体が出生図に作る角度）

#include "chart.h"

namespace astro {

// 出生図側の感受点: 太陽〜土星（Body と同じ番号）、ASC、MC
enum NatalPoint { NP_ASC = 7, NP_MC = 8, NATAL_POINT_COUNT = 9 };

const char* natalPointName(int p);  // "太陽" … "ASC" "MC"

// 感受点の黄経。出生時刻が分からないときの月、ハウスがないときの ASC/MC は false
bool natalPointLon(const Chart& c, int p, double* lon);

struct TransitAspect {
  Body transit;       // 動いている天体（月以外）
  int natal;          // 出生図の感受点（NatalPoint）
  AspectType type;
  double orb;         // 指定日時点の誤差（度）
  bool applying;      // これから正確になる
  double startJD;     // 許容範囲に入った日（UT）
  double endJD;       // 許容範囲から出る日（UT）
  double peakJD;      // 誤差が最小になる日（UT）
  bool startOpen;     // 探索範囲より前から続いている
  bool endOpen;       // 探索範囲より後まで続く
};

constexpr int kMaxTransitAspects = 64;

struct TransitChart {
  int year, month, day;              // 日本時間の日付
  double jdUT;                       // その日の正午（日本時間）
  BodyPos body[BODY_COUNT];          // house は出生図のハウス（solarHouses なら太陽星座を第1とする）
  bool solarHouses;                  // 出生時刻不明のためソーラーハウス（ホールサイン）を使用
  TransitAspect aspects[kMaxTransitAspects];
  int aspectCount;
};

// 長く続く天体（木星〜冥王星）かどうか
inline bool isSlowBody(Body b) { return b >= JUPITER; }

// 許容誤差（度）。速い天体ほど狭い
double transitOrb(Body transit, AspectType type);

// 結果は約4KBあるので、スタックに置かず out に直接書き込む
void computeTransits(const Chart& natal, int year, int month, int day, TransitChart* out);

}  // namespace astro
