// Drawing the cards and the way through the screens (Arduino-free: host tests).
#pragma once
#include <stdint.h>

#include "cards.h"

namespace tarot {

static constexpr int MOST = 3;  // cards in a spread

struct Spread {
  const char* name;
  int cards;
  const char* place[MOST];
  Text text[MOST];
};
static constexpr Spread SPREAD[] = {
  { "1枚引き", 1, { "今日のカード" }, { NOW } },  // its page has the advice as well
  { "2枚引き", 2, { "いまの状況", "アドバイス" }, { NOW, ADVICE } },
  { "3枚引き", 3, { "過去", "現在", "未来" }, { PAST, NOW, FUTURE } },
};
static constexpr int SPREADS = 3;

struct Reading { uint8_t card[MOST]; bool reversed[MOST]; };

// 0 .. n-1, every one as likely. rnd: 32 random bits
template <class R> uint32_t below(uint32_t n, R rnd) {
  const uint32_t limit = UINT32_MAX - UINT32_MAX % n;
  uint32_t r;
  do r = rnd(); while (r >= limit);
  return r % n;
}

// Different cards, each upright or reversed
template <class R> Reading drawCards(int n, R rnd) {
  uint8_t deck[CARDS];
  for (int i = 0; i < CARDS; ++i) deck[i] = (uint8_t)i;
  Reading r = {};
  for (int i = 0; i < n; ++i) {
    const int j = i + (int)below(CARDS - i, rnd);
    const uint8_t c = deck[j];
    deck[j] = deck[i];
    deck[i] = c;
    r.card[i] = c;
    r.reversed[i] = below(2, rnd);
  }
  return r;
}

enum Screen : uint8_t { HOME, SHUFFLE, SHOW, PAGE };

struct Flow {
  Screen screen = HOME;
  int spread = 0;  // on HOME: the one marked
  int pos = 0;     // the card shown
  bool open[MOST] = {};
  Reading reading = {};

  const Spread& now() const { return SPREAD[spread]; }
  void start(int s, const Reading& r) {
    spread = s;
    reading = r;
    pos = 0;
    for (bool& o : open) o = false;
    screen = SHUFFLE;
  }
  void shuffled() { if (screen == SHUFFLE) screen = SHOW; }
  // Turns the card over, then on to the next one, then to the texts, then home. (HOME: start() instead)
  void next() {
    if (screen == SHUFFLE) screen = SHOW;
    else if (screen == SHOW && !open[pos]) open[pos] = true;
    else if (screen == SHOW && pos + 1 < now().cards) ++pos;
    else if (screen == SHOW) screen = PAGE;
    else if (screen == PAGE) screen = HOME;
  }
  // false: there is nothing to go back to, the app is left
  bool back() {
    if (screen == HOME) return false;
    if (screen == PAGE) screen = SHOW;
    else if (screen == SHOW && pos > 0) --pos;
    else screen = HOME;
    return true;
  }
};

}  // namespace tarot
