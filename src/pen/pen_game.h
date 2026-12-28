// The pen factory: a pen comes along the belt with its tip up or down (at random). The blue button lowers a cap on it
// and sends it off; a cap fits only on a tip that is up, and a touch turns the pen over. Each capped pen pays.
// From the CoreS3 scratch firmware's game of the same name, played there with two turntables. Pure logic (host tests).
#pragma once
#include <math.h>
#include <stdint.h>

namespace pengame {

constexpr int32_t YEN_PER_PEN = 2;

// On the 466 x 466 screen. Drawing and logic share it.
constexpr float CENTER_X = 233, ENTER_X = 510, GONE_X = -44;  // where a pen stops, starts and has left
constexpr float BELT_Y = 346, PEN_HALF = 95, PEN_CY = BELT_Y - PEN_HALF;
constexpr float CAP_H = 66, CAP_REST_TOP = 48, CAP_SEAT_TOP = PEN_CY - PEN_HALF - 5;
// the cap's bottom meets the pen's top end at this much of the way down
constexpr float CAP_CONTACT = ((PEN_CY - PEN_HALF) - CAP_H - CAP_REST_TOP) / (CAP_SEAT_TOP - CAP_REST_TOP);
inline float capTop(float depth) { return CAP_REST_TOP + depth * (CAP_SEAT_TOP - CAP_REST_TOP); }

constexpr float BELT_PX_S = 850;    // pens come and go
constexpr float PRESS_S = 0.18f;    // the cap's way down, and the press's way back
constexpr float FLIP_S = 0.18f;     // half a turn of the pen
constexpr float BLOCKED_S = 1.2f;   // "the wrong way round" stays this long

enum State : uint8_t { ARRIVE, WORK, DOWN, UP, SEND };

struct Game {
  State state = ARRIVE;
  float x = ENTER_X;
  float rot = 0, target = 0;  // the pen's turn, clockwise: 0 tip up, pi tip down; and where a flip takes it
  float cap = 0;              // the press: 0 up .. 1 cap on the pen
  float belt = 0;             // how far it has run
  float blocked = 0;          // seconds left of "the wrong way round"
  bool seated = false;        // the cap is on this pen
  bool asked = false;         // the blue button, pressed before the pen was ready
  uint32_t made = 0;

  bool flipping() const { return rot != target; }
  bool upright() const { return !flipping() && target == 0; }
  int32_t yen() const { return (int32_t)made * YEN_PER_PEN; }

  void start(bool tipDown) { *this = Game(); spawn(tipDown); }
  void spawn(bool tipDown) {
    state = ARRIVE;
    x = ENTER_X;
    rot = target = tipDown ? (float)M_PI : 0;
    seated = false;
  }
  void press() { if (state == ARRIVE || state == WORK) asked = true; }
  void flip() {
    if (state != ARRIVE && state != WORK) return;  // the press has it, or it is done
    target += (float)M_PI;
    blocked = 0;
  }

  // nextTipDown: the way round of the pen that follows. True when a pen got its cap in this step
  bool step(float dt, bool nextTipDown) {
    blocked = fmaxf(0, blocked - dt);
    if (flipping()) {
      rot = fminf(target, rot + (float)M_PI / FLIP_S * dt);
      if (!flipping()) rot = target = lroundf(target / (float)M_PI) % 2 ? (float)M_PI : 0;
    }
    switch (state) {
      case ARRIVE: {
        const float m = fminf(x - CENTER_X, BELT_PX_S * dt);
        x -= m;
        belt += m;
        if (x <= CENTER_X + 0.01f) { x = CENTER_X; state = WORK; }
        break;
      }
      case WORK:
        if (asked && !flipping()) { asked = false; blocked = 0; state = DOWN; }
        break;
      case DOWN:
        cap += dt / PRESS_S;
        if (!upright() && cap >= CAP_CONTACT) { cap = CAP_CONTACT; blocked = BLOCKED_S; state = UP; }
        else if (cap >= 1) { cap = 1; seated = true; state = SEND; ++made; return true; }
        break;
      case UP:
        cap = fmaxf(0, cap - dt / PRESS_S);
        if (cap == 0) state = WORK;
        break;
      case SEND: {
        cap = fmaxf(0, cap - dt / PRESS_S);
        const float m = BELT_PX_S * dt;
        x -= m;
        belt += m;
        if (x <= GONE_X && cap == 0) spawn(nextTipDown);
        break;
      }
    }
    return false;
  }
};

// The payslip: tax and social security, a tenth each, rounded down (as on the CoreS3)
struct Slip { int32_t gross, tax, social, net; };
inline Slip slip(int32_t gross) {
  const int32_t t = gross > 0 ? gross / 10 : 0;
  return { gross, t, t, gross - 2 * t };
}

}  // namespace pengame
