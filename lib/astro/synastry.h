#pragma once
// 相性（シナストリー）: 2人の出生図を重ねて、天体同士の角度とエレメントを比べる

#include "chart.h"
#include "transit.h"

namespace astro {

struct SynAspect {
  int a;            // A さん側の感受点（NatalPoint: 太陽〜土星・ASC。MC は使わない）
  int b;            // B さん側の感受点
  AspectType type;
  double orb;       // 正確な角度からのずれ（度）
  double weight;    // 重要度（点の重み × 誤差の小ささ）。並べ替えに使う
};

constexpr int kMaxSynAspects = NATAL_POINT_COUNT * NATAL_POINT_COUNT;

struct SynastryChart {
  SynAspect aspects[kMaxSynAspects];  // 重要度の高い順
  int count;
  int score;   // 0〜100（画面には出さず、★の計算に使う）
  int stars;   // 2〜5
};

// 許容誤差（度）: 太陽か月を含むと 6°、水星・金星・火星は 5°、木星・土星・ASC は 4°。60°は ×0.75
double synastryOrb(int a, int b, AspectType type);

// エレメントの組み合わせ: 0=同じ 1=補い合う（火と風、地と水） 2=そのほか
int elementRelation(int e1, int e2);
// エレメントの組み合わせ 10 通りの番号（順不同）: 火火 火地 火風 火水 地地 地風 地水 風風 風水 水水
int elementPairIndex(int e1, int e2);

// A と B を入れ替えると a と b が入れ替わるだけで、件数・点数・★は変わらない
void computeSynastry(const Chart& A, const Chart& B, SynastryChart* out);

}  // namespace astro
