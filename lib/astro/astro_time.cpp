#include "astro_time.h"

#include <cmath>

namespace astro {

double julianDay(int year, int month, int day, double hourUT) {
  int y = year;
  int m = month;
  if (m <= 2) {
    y -= 1;
    m += 12;
  }
  int a = y / 100;
  int b = 2 - a + a / 4;
  return std::floor(365.25 * (y + 4716)) + std::floor(30.6001 * (m + 1)) + day + b - 1524.5 +
         hourUT / 24.0;
}

namespace {

struct DstPeriod {
  int year;
  int startMonth, startDay;  // この日の 01:00（夏時間）から
  int endMonth, endDay;      // この日の 00:00（標準時に戻った後）まで
};

// tz database (Asia/Tokyo) のルールから算出:
//   開始: 5月（1949年は4月）第1土曜 24:00、終了: 9月第2土曜 25:00
constexpr DstPeriod kJapanDst[] = {
    {1948, 5, 2, 9, 12},
    {1949, 4, 3, 9, 11},
    {1950, 5, 7, 9, 10},
    {1951, 5, 6, 9, 9},
};

int minutesOfYear(int month, int day, int hour, int minute) {
  return ((month * 32 + day) * 24 + hour) * 60 + minute;  // 比較用の単調な値
}

}  // namespace

bool isJapanDST(int year, int month, int day, int hour, int minute) {
  for (const auto& p : kJapanDst) {
    if (p.year != year) continue;
    int t = minutesOfYear(month, day, hour, minute);
    int start = minutesOfYear(p.startMonth, p.startDay, 1, 0);
    // 終了日の 00:00〜01:00 は2回あるが標準時として扱う
    int end = minutesOfYear(p.endMonth, p.endDay, 0, 0);
    return t >= start && t < end;
  }
  return false;
}

double julianDayFromJapanLocal(int year, int month, int day, int hour, int minute) {
  double offset = isJapanDST(year, month, day, hour, minute) ? 10.0 : 9.0;
  return julianDay(year, month, day, hour + minute / 60.0 - offset);
}

double deltaTSeconds(double y) {
  // Espenak & Meeus (NASA) の多項式
  if (y >= 1900 && y < 1920) {
    double t = y - 1900;
    return -2.79 + 1.494119 * t - 0.0598939 * t * t + 0.0061966 * t * t * t -
           0.000197 * t * t * t * t;
  }
  if (y >= 1920 && y < 1941) {
    double t = y - 1920;
    return 21.20 + 0.84493 * t - 0.076100 * t * t + 0.0020936 * t * t * t;
  }
  if (y >= 1941 && y < 1961) {
    double t = y - 1950;
    return 29.07 + 0.407 * t - t * t / 233.0 + t * t * t / 2547.0;
  }
  if (y >= 1961 && y < 1986) {
    double t = y - 1975;
    return 45.45 + 1.067 * t - t * t / 260.0 - t * t * t / 718.0;
  }
  if (y >= 1986 && y < 2005) {
    double t = y - 2000;
    return 63.86 + 0.3345 * t - 0.060374 * t * t + 0.0017275 * t * t * t +
           0.000651814 * t * t * t * t + 0.00002373599 * t * t * t * t * t;
  }
  if (y >= 2005 && y <= 2050) {
    double t = y - 2000;
    return 62.92 + 0.32217 * t + 0.005589 * t * t;
  }
  double u = (y - 1820) / 100.0;
  return -20 + 32 * u * u;
}

double utToTT(double jdUT) {
  double year = 2000.0 + (jdUT - 2451544.5) / 365.25;
  return jdUT + deltaTSeconds(year) / 86400.0;
}

void japanLocalFromJulianDay(double jdUT, int* year, int* month, int* day, int* hour,
                             int* minute) {
  double jd = jdUT + 9.0 / 24.0 + 0.5;
  // 分単位に丸めてから分解（59.99分 → 60分 のような繰り上がりを防ぐ）
  double totalMin = std::floor(jd * 1440.0 + 0.5);
  double z = std::floor(totalMin / 1440.0);
  int minOfDay = static_cast<int>(totalMin - z * 1440.0);
  double alpha = std::floor((z - 1867216.25) / 36524.25);
  double a = z + 1 + alpha - std::floor(alpha / 4);
  double b = a + 1524;
  double c = std::floor((b - 122.1) / 365.25);
  double d = std::floor(365.25 * c);
  double e = std::floor((b - d) / 30.6001);
  int dd = static_cast<int>(b - d - std::floor(30.6001 * e));
  int mm = static_cast<int>(e < 14 ? e - 1 : e - 13);
  int yy = static_cast<int>(mm > 2 ? c - 4716 : c - 4715);
  if (year) *year = yy;
  if (month) *month = mm;
  if (day) *day = dd;
  if (hour) *hour = minOfDay / 60;
  if (minute) *minute = minOfDay % 60;
}

int daysInMonth(int year, int month) {
  static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month == 2) {
    bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return leap ? 29 : 28;
  }
  return kDays[(month - 1) % 12];
}

}  // namespace astro
