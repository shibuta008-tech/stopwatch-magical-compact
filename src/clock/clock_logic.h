// The clock's own small sums (Arduino-free: host tests).
#pragma once
#include <stdint.h>

namespace princessclock {

struct Now {
  int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
  bool good() const {  // a clock never set, or read wrongly, says something else
    return year >= 2025 && year <= 2099 && month >= 1 && month <= 12 && day >= 1 && day <= 31 && hour >= 0 && hour < 24 &&
           minute >= 0 && minute < 60 && second >= 0 && second < 60;
  }
};

inline int weekday(int y, int m, int d) {  // 0: Sunday (Sakamoto)
  static constexpr int T[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
  if (m < 3) --y;
  return (y + y / 4 - y / 100 + y / 400 + T[m - 1] + d) % 7;
}

// The picture stands for hours: it wanders by a few pixels, one step a minute, so that no line burns into the screen
struct Shift { int x, y; };
inline Shift shift(int hour, int minute) {
  constexpr int N = 7, R = N / 2;  // N x N places, line by line, there and back: 49 minutes
  const int k = (hour * 60 + minute) % (2 * N * N - 2), i = k < N * N ? k : 2 * N * N - 2 - k;
  const int row = i / N, col = i % N;
  return { (row % 2 ? N - 1 - col : col) - R, row - R };
}

// On the cable or not: one failed reading is no pulled cable
struct Plug {
  static constexpr int SURE = 3;
  bool in = false;
  int count = 0;
  bool step(bool seen) {  // true: it has just changed
    count = seen == in ? 0 : count + 1;
    if (count < SURE) return false;
    in = seen;
    count = 0;
    return true;
  }
};

}  // namespace princessclock
