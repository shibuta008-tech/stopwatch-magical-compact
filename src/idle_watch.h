// Nobody touches it: after a minute the screen dims, after five the device goes off. (Only the times: tested on the Mac)
#pragma once
#include <stdint.h>

namespace idle {

constexpr uint32_t DIM_MS = 60 * 1000, OFF_MS = 5 * 60 * 1000;
constexpr uint32_t LET_GO_MS = 60;  // the touch that lights the screen up is over

struct Watch {
  uint32_t hand = 0, use = 0, downAt = 0;  // when it was last in somebody's hand, last of use, last touched
  bool dim = false, waking = false;

  void start(uint32_t now) { *this = Watch(); hand = use = downAt = now; }

  // down: a finger or a button; moved: used in another way (the motor's disc); busy: it does something, so it stays on
  // (but may dim). True: that touch only lights the screen up, it means nothing else
  bool step(uint32_t now, bool down, bool moved, bool busy) {
    if (down) {
      if (dim) waking = true;
      downAt = now;
    } else if (waking && now - downAt >= LET_GO_MS) waking = false;
    if (down || moved) { hand = now; dim = false; }
    if (down || moved || busy) use = now;
    if (now - hand >= DIM_MS) dim = true;
    return waking;
  }
  bool over(uint32_t now) const { return now - use >= OFF_MS; }
  void skip() { (dim ? use : hand) -= dim ? OFF_MS : DIM_MS; }  // tests: as if the time had gone by
};

// Somebody speaks: clearly louder than the room, for a moment. (The voice changer's own gate opens to a room's noise
// already: 0.026 where 0.020 opens it, measured on 2026-12-28. The device would never go off)
struct Talk {
  static constexpr float LEAST = 0.01f, TIMES = 3;
  static constexpr uint32_t LONG_MS = 200;
  float room = LEAST;
  uint32_t at = 0, loud = 0;

  bool step(uint32_t now, float level) {
    const uint32_t dt = now - at < 100 ? now - at : 100;
    at = now;
    room += room * dt / 20000.0f;  // a room grown louder is learned in about half a minute; a pause in speech shows it at once
    if (level < room) room = level;
    if (room < LEAST) room = LEAST;
    if (level > TIMES * room) loud = loud + dt < 2 * LONG_MS ? loud + dt : 2 * LONG_MS;
    else loud = loud > dt ? loud - dt : 0;
    return loud >= LONG_MS;
  }
};

}  // namespace idle
