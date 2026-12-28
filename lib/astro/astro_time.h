#pragma once
// 日時の変換: 日本標準時（JST）→ 世界時（UT）、ユリウス日、ΔT

namespace astro {

// グレゴリオ暦の日時（UT, 時は小数）からユリウス日を求める（Meeus 7章）
double julianDay(int year, int month, int day, double hourUT);

// 日本の夏時間（1948〜1951年）が適用されている壁時計時刻かどうか
bool isJapanDST(int year, int month, int day, int hour, int minute);

// 日本の壁時計時刻（JST、夏時間を考慮）からユリウス日（UT）を求める
double julianDayFromJapanLocal(int year, int month, int day, int hour, int minute);

// ΔT = TT - UT（秒）。1900〜2050年の近似式、範囲外は粗い近似
double deltaTSeconds(double decimalYear);

// ユリウス日（UT）→ ユリウス日（TT）
double utToTT(double jdUT);

// その月の日数
int daysInMonth(int year, int month);

}  // namespace astro

namespace astro {

// ユリウス日（UT）→ 日本標準時の年月日・時分（Meeus 7章の逆算。1952年以降を想定し夏時間は考慮しない）
void japanLocalFromJulianDay(double jdUT, int* year, int* month, int* day, int* hour = nullptr,
                             int* minute = nullptr);

}  // namespace astro
