#pragma once
// 出生図（ホロスコープ）の計算結果

#include "ephemeris.h"
#include "houses.h"

namespace astro {

struct BirthInput {
  int year, month, day;   // 日本時間の生年月日
  int hour, minute;       // 日本時間の出生時刻（timeKnown=false のときは無視）
  bool timeKnown;
  double latitude;        // 北緯（度）
  double longitude;       // 東経（度）
};

enum AspectType { CONJUNCTION = 0, SEXTILE, SQUARE, TRINE, OPPOSITION, ASPECT_TYPE_COUNT };

struct BodyPos {
  double lon;      // 黄経（度）
  double speed;    // 1日あたりの移動量（度）
  int sign;        // 星座 0=牡羊座 … 11=魚座
  double deg;      // 星座内の度数 0〜30
  bool retro;      // 逆行中
  int house;       // 1〜12（出生時刻不明なら 0）
  int altSign;     // 出生時刻不明で、その日のうちに星座が変わる場合のもう一方の星座（なければ -1）
};

struct Aspect {
  Body a, b;
  AspectType type;
  double orb;      // 正確な角度からのずれ（度）
};

constexpr int kMaxAspects = BODY_COUNT * (BODY_COUNT - 1) / 2;

struct Chart {
  BirthInput input;
  double jdUT;
  BodyPos body[BODY_COUNT];
  bool hasHouses;          // 出生時刻が分かっている場合のみ true
  Houses houses;
  int ascSign;             // hasHouses のときのみ有効
  int mcSign;
  Aspect aspects[kMaxAspects];
  int aspectCount;
};

Chart computeChart(const BirthInput& in);

// エレメント 0=火 1=地 2=風 3=水、区分 0=活動 1=不動 2=柔軟
inline int elementOf(int sign) { return sign % 4; }
inline int modalityOf(int sign) { return sign % 3; }
inline int signOf(double lon) { return static_cast<int>(lon / 30.0) % 12; }

const char* signName(int sign);       // "牡羊座"
const char* signKanji(int sign);      // 円の中に描く1文字 "羊"
const char* bodyName(Body b);         // "太陽"
const char* bodyKanji(Body b);        // "日"
const char* aspectName(AspectType t); // "合"
const char* elementName(int e);       // "火"
const char* modalityName(int m);      // "活動"
double aspectAngle(AspectType t);

}  // namespace astro
