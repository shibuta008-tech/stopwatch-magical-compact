// Host tests: ./build.sh test
#include <unity.h>

#include <algorithm>
#include <cstdio>
#include <vector>

#include "changer.h"
#include "idle_watch.h"
#include "../../src/clock/clock_logic.h"
#include "knob.h"
#include "menu_swipe.h"
#include "pen/pen_game.h"
#include "scratch/player.h"
#include "scratch/trim.h"
#include "tarot/tarot.h"
#include "vocoder/circle.h"
#include "vocoder/robot.h"

static constexpr float SR = 44643;
static constexpr int BL = changer::BLOCK;
static changer::Changer c;
void setUp() {}
void tearDown() {}

static float peakOf(const std::vector<float>& v) { float p = 0; for (float x : v) p = std::max(p, fabsf(x)); return p; }
static double tone(const std::vector<float>& x, float hz) {
  double a = 0, b = 0;
  for (size_t i = 0; i < x.size(); ++i) {
    const double w = 0.5 - 0.5 * cos(2 * M_PI * i / x.size()), p = 2 * M_PI * hz * i / SR;
    a += x[i] * w * cos(p); b += x[i] * w * sin(p);
  }
  return sqrt(a * a + b * b) * 4 / x.size();
}
// The pitch near hz: the comb of harmonics that fits best, in cents from hz
static float off(const std::vector<float>& x, float hz) {
  float best = -1, at = 0;
  for (float k = -60; k <= 60; k += 2) {
    double s = 0;
    for (int h = 1; h <= 6; ++h) s += tone(x, h * hz * powf(2, k / 1200));
    if (s > best) { best = (float)s; at = k; }
  }
  return at;
}

struct Rand { uint32_t r = 5; float operator()() { r = r * 1664525u + 1013904223u; return (int32_t)r / 2147483648.0f; } };

// A throat (pulses) and one formant
struct Singer {
  float ph = 0, a = 0, b = 0;
  float run(float hz, float formant) {
    ph += hz / SR;
    float p = 0;
    if (ph >= 1) { ph -= 1; p = 1; }
    const float r = expf(-(float)M_PI * 120 / SR), y = p + 2 * r * cosf(2 * (float)M_PI * formant / SR) * a - r * r * b;
    b = a; a = y;
    return y;
  }
};

// The speaker next to the microphone: a decaying, ringing way that starts late samples after the block was sent
struct Room {
  std::vector<float> sent = std::vector<float>(1024, 0.0f), way;
  Room(float size, int late) {
    Rand r;
    for (int k = 0; k < 160; ++k) way.push_back(k < 8 ? 0 : size * r() * expf(-(k - 8) / 25.0f));
    late_ = late;
  }
  void hear(float* mic) const {
    const long n = (long)sent.size();
    for (int i = 0; i < BL; ++i) for (int k = 0; k < (int)way.size(); ++k) mic[i] += way[k] * sent[n - BL + i - late_ - k];
  }
  int late_;
};

static void skipLearning() {
  float z[BL] = {}, y[BL];
  while (c.ear.learning()) c.run(z, z, y, 0, 1);
}

// Voice in, changer, no speaker near: the output
static std::vector<float> speak(float hz, float formant, float shift) {
  c = changer::Changer(); c.begin(SR); skipLearning();
  Singer s;
  std::vector<float> out;
  const float z[BL] = {};
  for (int b = 0; b < 900; ++b) {
    float x[BL], y[BL];
    for (float& i : x) i = 0.01f * s.run(hz, formant);
    c.run(x, z, y, shift, 1);
    if (b > 250) out.insert(out.end(), y, y + BL);
  }
  return out;
}

static void test_pitch_and_formant() {
  float worst = 0;
  for (float hz : { 100.0f, 140.0f, 210.0f, 300.0f })
    for (float sh : { -12.0f, -7.0f, -3.0f, 0.0f, 4.0f, 8.0f, 12.0f }) {
      const float want = hz * powf(2, sh / 12);
      const auto y = speak(hz, 1000, sh);
      const float o = off(y, want);
      // where the output is strongest: the formant goes along with the pitch
      float at = 0; double top = 0;
      for (int h = 1; h * want < 4000; ++h) { const double t = tone(y, h * want); if (t > top) { top = t; at = h * want; } }
      const float f = 1000 * powf(2, sh / 12);
      char m[120]; snprintf(m, sizeof(m), "%.0f Hz %+.0f: %.0f cents off, formant %.0f (want %.0f), peak %.3f", hz, sh, o, at, f, peakOf(y));
      if (fabsf(o) > 10 || fabsf(at - f) > want || peakOf(y) < 0.02f) TEST_MESSAGE(m);
      TEST_ASSERT_TRUE_MESSAGE(fabsf(at - f) <= want && peakOf(y) >= 0.02f, m);
      worst = std::max(worst, fabsf(o));
    }
  TEST_ASSERT_TRUE(worst <= 10);
}

static void test_softer_near_zero() {
  const auto db = [](float s) { return 20 * log10f(changer::nearZero(s, 12)); };
  TEST_ASSERT_FLOAT_WITHIN(0.1f, -12, db(0));
  for (float s : { -1.0f, 1.0f }) TEST_ASSERT_FLOAT_WITHIN(0.5f, -6.5f, db(s));
  for (float s : { -12.0f, -3.0f, 3.0f, 12.0f }) TEST_ASSERT_EQUAL_FLOAT(0, db(s));
  for (float s = 0; s < 3; s += 0.1f) { TEST_ASSERT_TRUE(db(s + 0.1f) >= db(s)); TEST_ASSERT_TRUE(db(s + 0.1f) - db(s) < 1); }
  const float at0 = peakOf(speak(140, 1000, 0));
  char m[60]; snprintf(m, sizeof(m), "peak at 0: %.3f, at -4: %.3f", at0, peakOf(speak(140, 1000, -4))); TEST_MESSAGE(m);
  TEST_ASSERT_TRUE(at0 < 0.5f * peakOf(speak(140, 1000, -4)));
}

// What the small speaker can give (above 1 kHz) is as strong in a lowered voice as in a raised one
static void test_low_is_heard() {
  const auto above = [](float s) {
    const auto y = speak(120, 900, s);
    double e = 0, low = 0;
    for (float v : y) { low += (v - low) * 0.14; e += (v - low) * (v - low); }
    return (float)(10 * log10(e / y.size()));
  };
  const float lo = above(-10), hi = above(8);
  char m[60]; snprintf(m, sizeof(m), "above 1 kHz: -10: %.1f dB, +8: %.1f dB", lo, hi); TEST_MESSAGE(m);
  TEST_ASSERT_TRUE_MESSAGE(lo > hi - 8, m);
  for (float s : { -1.0f, 0.0f, 1.0f }) TEST_ASSERT_EQUAL_FLOAT(0, changer::raise(s, 12));
  TEST_ASSERT_EQUAL_FLOAT(12, changer::raise(-6, 12));
  TEST_ASSERT_EQUAL_FLOAT(6, changer::raise(12, 12));
}

static void test_silence_and_limit() {
  c = changer::Changer(); c.begin(SR); skipLearning();
  Rand r;
  const float z[BL] = {};
  float quiet = 0, loud = 0;
  for (int b = 0; b < 600; ++b) {  // hiss below the gate
    float x[BL], y[BL];
    for (float& i : x) i = 0.001f * r();
    c.run(x, z, y, 5, 1);
    if (b > 100) for (float i : y) quiet = std::max(quiet, fabsf(i));
  }
  TEST_ASSERT_TRUE(quiet == 0);
  Singer s;
  for (int b = 0; b < 600; ++b) {
    float x[BL], y[BL];
    for (float& i : x) i = std::max(-1.0f, std::min(1.0f, s.run(120, 700)));
    c.run(x, z, y, -5, 2);
    for (float i : y) { TEST_ASSERT_TRUE(isfinite(i)); loud = std::max(loud, fabsf(i)); }
  }
  TEST_ASSERT_TRUE(loud > 0.2f && loud <= changer::LOUDEST);
}

// Nothing is known of the StopWatch's own way: loud and soft, early and late, it is learned from the hiss alone
static void test_learns_by_itself() {
  for (float size : { 0.02f, 0.1f, 0.4f }) for (int late : { 192, 230 }) {
    c = changer::Changer(); c.begin(SR);
    Room room(size, late);
    float y[BL], loud = 0;
    while (c.ear.learning()) {
      float mic[BL] = {};
      room.hear(mic);
      c.run(mic, &room.sent[room.sent.size() - BL], y, 0, 1);
      for (float i : y) loud = std::max(loud, fabsf(i));
      room.sent.insert(room.sent.end(), y, y + BL);
    }
    char m[90]; snprintf(m, sizeof(m), "way %.2f, %d late: %.0f dB, hiss %.3f", size, late, c.ear.reduction(), loud); TEST_MESSAGE(m);
    TEST_ASSERT_TRUE_MESSAGE(c.ear.reduction() > 15 && loud < 0.08f, m);
  }
}

// A word is said next to the speaker; what is left a while later
static float after(float size, float shift, float volume, bool cancel) {
  c = changer::Changer(); c.begin(SR);
  c.ear.echoOff = !cancel;
  Room room(size, 200);
  Singer s;
  float end = 0;
  for (int b = 0; b < 4500; ++b) {
    float mic[BL], y[BL];
    for (float& i : mic) i = b > 1600 && b < 2300 ? 0.01f * s.run(140, 900) : 0;
    room.hear(mic);
    c.run(mic, &room.sent[room.sent.size() - BL], y, shift, volume);
    if (b > 4200) for (float i : y) end = std::max(end, fabsf(i));
    room.sent.insert(room.sent.end(), y, y + BL);
  }
  return end;
}
static void test_does_not_howl() {
  int rang = 0;
  for (float sh : { -8.0f, -4.0f, 0.0f, 5.0f, 10.0f }) {
    const float with = after(0.25f, sh, 1, true), without = after(0.25f, sh, 1, false);
    char m[90]; snprintf(m, sizeof(m), "%+.0f: left %.4f, without the canceller %.4f", sh, with, without); TEST_MESSAGE(m);
    TEST_ASSERT_TRUE_MESSAGE(with < 0.001f, m);
    rang += without > 0.05f;
  }
  TEST_ASSERT_TRUE(rang >= 3);  // (else this shows nothing)
}

static void test_knob() {
  Knob k;
  TEST_ASSERT_EQUAL_FLOAT(0, k.value());
  k.drag(5); TEST_ASSERT_EQUAL_FLOAT(0, k.value());        // rests at 0
  k.drag(1000); TEST_ASSERT_EQUAL_FLOAT(12, k.value());    // stops at the end ..
  k.drag(-20); TEST_ASSERT_TRUE(k.value() < 11.5f);        // .. and comes back at once
  k.drag(-1000); TEST_ASSERT_EQUAL_FLOAT(-12, k.value());
  k.drag(400); TEST_ASSERT_FLOAT_WITHIN(0.01f, 12, k.value());
  for (float v : { -12.0f, -5.0f, 0.0f, 0.3f, 7.0f }) { k.set(v); TEST_ASSERT_FLOAT_WITHIN(1e-4f, v, k.value()); }
}

static void test_finger() {
  constexpr float M = 233, R = 205;
  const auto X = [](float d) { return M + R * sinf(d * (float)M_PI / 180); };
  const auto Y = [](float d) { return M - R * cosf(d * (float)M_PI / 180); };
  Knob k; Finger f;
  const auto go = [&](float from, float to) {  // along the ring
    f.down(X(from), Y(from));
    const float s = to > from ? 3 : -3;
    for (float d = from; fabsf(d - to) > 0.1f; d += s) f.move(k, X(d), Y(d));
    f.move(k, X(to), Y(to));
    f.up();
  };
  // wherever it starts and whichever way it goes, the knob ends under the finger
  for (float a : { -135.0f, -90.0f, -45.0f, 0.0f, 60.0f, 120.0f }) for (float b : { -120.0f, -60.0f, 30.0f, 90.0f, 135.0f }) {
    if (a == b) continue;
    go(a, b);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, b / 135 * 12, k.value());
  }
  go(60, 0); TEST_ASSERT_EQUAL_FLOAT(0, k.value());
  // into the gap at the bottom: stays at its end, and comes back from there
  go(90, 210); TEST_ASSERT_EQUAL_FLOAT(12, k.value());
  go(-90, -210); TEST_ASSERT_EQUAL_FLOAT(-12, k.value());
  // a touch, or a trembling one: nothing
  k.set(5);
  f.down(X(-90), Y(-90)); TEST_ASSERT_FALSE(f.move(k, X(-90) + 4, Y(-90) + 3)); f.up();
  TEST_ASSERT_EQUAL_FLOAT(5, k.value());
  // straight across, from one edge to the other or from the middle: as before
  k.set(-12);
  f.down(20, M);
  for (int x = 20; x <= 446; x += 6) f.move(k, x, M);
  f.up();
  TEST_ASSERT_EQUAL_FLOAT(12, k.value());
  k.set(3);
  f.down(M, M); f.move(k, M + 50, M + 5); f.up();
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 3 + 50 * Knob::PER_PIXEL, k.value());
}

// The finger runs to and fro while someone speaks: no clicks
static void test_scrub_is_smooth() {
  const auto jump = [](bool move) {
    c = changer::Changer(); c.begin(SR); skipLearning();
    Singer s;
    const float z[BL] = {};
    float last = 0, j = 0;
    for (int b = 0; b < 1500; ++b) {
      float x[BL], y[BL];
      for (float& i : x) i = 0.008f * s.run(130, 600);
      const float sh = move ? 10 * sinf(b * 0.03f) : 10;
      c.run(x, z, y, roundf(sh * 5) / 5, 1);
      for (float i : y) { if (b > 300) j = std::max(j, fabsf(i - last)); last = i; }
    }
    return j;
  };
  const float still = jump(false), moved = jump(true);
  char m[60]; snprintf(m, sizeof(m), "greatest step: still %.3f, moving %.3f", still, moved); TEST_MESSAGE(m);
  TEST_ASSERT_TRUE(moved < 2 * still);
}

// Every card as likely, half of them reversed, never the same card twice
static void test_tarot_draw() {
  uint32_t x = 2463534242u;
  const auto rnd = [&x] { x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; };
  static int n[tarot::CARDS] = {};
  int rev = 0;
  const int N = 78000;
  for (int i = 0; i < N; ++i) {
    const auto r = tarot::drawCards(3, rnd);
    TEST_ASSERT_TRUE(r.card[0] != r.card[1] && r.card[1] != r.card[2] && r.card[0] != r.card[2]);
    for (int k = 0; k < 3; ++k) { TEST_ASSERT_TRUE(r.card[k] < tarot::CARDS); ++n[r.card[k]]; rev += r.reversed[k]; }
  }
  for (int k : n) TEST_ASSERT_INT_WITHIN(330, 3000, k);  // 6 sigma
  TEST_ASSERT_INT_WITHIN(1500, 3 * N / 2, rev);
}

static void test_tarot_flow() {
  using namespace tarot;
  Flow f;
  TEST_ASSERT_FALSE(f.back());
  f.start(2, { { 1, 2, 3 }, {} });
  TEST_ASSERT_EQUAL(SHUFFLE, f.screen);
  f.shuffled();
  for (int i = 0; i < 3; ++i) {
    TEST_ASSERT_EQUAL(SHOW, f.screen); TEST_ASSERT_EQUAL(i, f.pos); TEST_ASSERT_FALSE(f.open[i]);
    f.next(); TEST_ASSERT_TRUE(f.open[i]); TEST_ASSERT_EQUAL(i, f.pos);
    f.next();
  }
  TEST_ASSERT_EQUAL(PAGE, f.screen);
  TEST_ASSERT_TRUE(f.back()); TEST_ASSERT_EQUAL(SHOW, f.screen); TEST_ASSERT_EQUAL(2, f.pos);
  f.back(); f.back(); TEST_ASSERT_EQUAL(0, f.pos); TEST_ASSERT_TRUE(f.open[0]);
  f.next(); TEST_ASSERT_EQUAL(1, f.pos);
  f.back(); f.back(); TEST_ASSERT_EQUAL(HOME, f.screen);
  f.start(0, { { 5 }, {} });  // a new reading lies face down again
  f.next(); TEST_ASSERT_FALSE(f.open[0]);
  f.next(); f.next(); f.next(); TEST_ASSERT_EQUAL(HOME, f.screen);
}

static float loudest(const std::vector<int16_t>& x, size_t from = 0) {
  int m = 0;
  for (size_t i = from; i < x.size(); ++i) m = std::max(m, abs((int)x[i]));
  return (float)m;
}
// The record goes on at its speed, comes round, follows the finger both ways and is silent when held
static void test_disc() {
  using namespace disc;
  std::vector<int16_t> rec(IN_RATE * 2);
  for (size_t i = 0; i < rec.size(); ++i) rec[i] = (int16_t)(12000 * sinf(2 * (float)M_PI * 440 * i / IN_RATE));
  Player p;
  std::vector<int16_t> o(441);
  p.run(o.data(), 441, true, false, 0);
  TEST_ASSERT_EQUAL_FLOAT(0, loudest(o));  // nothing on it
  p.load(rec.data(), 1000, 1000 + IN_RATE);
  for (int i = 0; i < 20; ++i) p.run(o.data(), 441, false, false, 0);
  TEST_ASSERT_EQUAL_FLOAT(0, p.head());
  for (int i = 0; i < 100; ++i) p.run(o.data(), 441, true, false, 0);
  const float a = p.where();
  for (int i = 0; i < 50; ++i) p.run(o.data(), 441, true, false, 0);  // half a second: half the loop
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.5f, fmodf(p.where() - a + 1, 1));
  TEST_ASSERT_TRUE(loudest(o) > 10000);
  // the finger: half a turn back in half a second, then held
  float h = p.head(), t = 0;
  p.run(o.data(), 441, true, true, 0);
  for (int i = 0; i < 50; ++i) { t -= SAMPLES_PER_REV / 100; p.run(o.data(), 441, true, true, t); }
  for (int i = 0; i < 30; ++i) p.run(o.data(), 441, true, true, t);
  TEST_ASSERT_FLOAT_WITHIN(100, h - SAMPLES_PER_REV / 2, p.head());
  TEST_ASSERT_TRUE(loudest(o) < 100);
  for (int i = 0; i < 300; ++i) p.run(o.data(), 441, false, false, 0);  // let go and stopped: it runs down
  TEST_ASSERT_TRUE(loudest(o) < 100);
}

static void test_trim() {
  std::vector<int16_t> x(48000);
  uint32_t r = 1;
  for (auto& v : x) { r = r * 1664525u + 1013904223u; v = (int16_t)((int)(r >> 24) - 128); }
  for (int i = 16000; i < 32000; ++i) x[i] = (int16_t)(6000 * sinf(i * 0.2f));
  for (int i = 5000; i < 5060; ++i) x[i] = 15000;  // a click
  TEST_ASSERT_EQUAL(1, trim::declick(x.data(), 0, 48000));
  TEST_ASSERT_TRUE(abs(x[5030]) < 1000);
  uint32_t a = 0, b = 0;
  TEST_ASSERT_TRUE(trim::findSound(x.data(), 0, 48000, a, b));
  TEST_ASSERT_INT_WITHIN(320, 16000 - 160, a);
  TEST_ASSERT_INT_WITHIN(320, 32000 + 480, b);
  TEST_ASSERT_FALSE(trim::findSound(x.data(), 34000, 48000, a, b));
  for (int i = 40000; i < 40640; ++i) x[i] = (int16_t)(6000 * sinf(i * 0.2f));  // a knock of 40 ms is no loop
  a = 7; b = 8;
  TEST_ASSERT_FALSE(trim::findSound(x.data(), 34000, 48000, a, b));
  TEST_ASSERT_EQUAL(7, a);
  TEST_ASSERT_EQUAL(8, b);
}

static void test_pen() {
  using namespace pengame;
  Game g;
  int made = 0;
  const auto run = [&](float s, bool down) { for (float t = 0; t < s; t += 0.01f) made += g.step(0.01f, down); };
  g.start(false);
  run(0.6f, true);
  TEST_ASSERT_EQUAL(WORK, g.state);
  g.press(); run(1.5f, true);  // capped, sent off, and the next one is here, tip down
  TEST_ASSERT_EQUAL(1, made);
  TEST_ASSERT_EQUAL(WORK, g.state);
  g.press(); run(0.5f, false);  // the cap does not fit
  TEST_ASSERT_EQUAL(1, made);
  TEST_ASSERT_TRUE(g.blocked > 0);
  TEST_ASSERT_EQUAL(WORK, g.state);
  TEST_ASSERT_EQUAL_FLOAT(0, g.cap);
  g.flip(); g.press(); run(1.5f, false);  // blue while it still turns: waits for it
  TEST_ASSERT_EQUAL(2, made);
  g.flip(); g.flip(); run(0.5f, false);  // over and back again
  TEST_ASSERT_TRUE(g.upright());
  g.press(); g.press(); run(2.0f, false);  // pressed twice: one pen
  TEST_ASSERT_EQUAL(3, made);
  g.press(); run(0.1f, true); g.flip(); run(0.2f, true);  // the press holds it
  TEST_ASSERT_EQUAL(4, (int)g.made);
  g.press(); run(0.2f, true); g.press(); run(1.5f, true);  // while the last one leaves: not for the one unseen
  TEST_ASSERT_EQUAL(4, made);
  TEST_ASSERT_EQUAL(8, g.yen());
  const Slip s = slip(246);
  TEST_ASSERT_EQUAL(24, s.tax);
  TEST_ASSERT_EQUAL(198, s.net);
  TEST_ASSERT_EQUAL(8, slip(8).net);
}

static void test_idle() {
  using namespace idle;
  Watch w;
  uint32_t now = 0xFFFFFF00u;  // over the end of the clock
  const auto run = [&](uint32_t ms, bool down, bool moved = false, bool busy = false) {
    bool ignored = false;
    for (uint32_t i = 0; i < ms; i += 10) { now += 10; ignored = w.step(now, down, moved, busy); }
    return ignored;
  };
  w.start(now);
  TEST_ASSERT_FALSE(run(50, true));  // lit: a touch is a touch
  run(DIM_MS - 10, false);
  TEST_ASSERT_FALSE(w.dim);
  run(10, false);
  TEST_ASSERT_TRUE(w.dim);
  TEST_ASSERT_TRUE(run(10, true));  // it only lights the screen up, till it is let go
  TEST_ASSERT_FALSE(w.dim);
  TEST_ASSERT_TRUE(run(500, true));
  TEST_ASSERT_TRUE(run(10, false));
  TEST_ASSERT_FALSE(run(100, false));
  TEST_ASSERT_FALSE(run(10, true));
  run(OFF_MS - 10, false);
  TEST_ASSERT_FALSE(w.over(now));
  run(10, false);
  TEST_ASSERT_TRUE(w.over(now));
  w.start(now);
  run(2 * OFF_MS, false, false, true);  // busy: dim, but on
  TEST_ASSERT_TRUE(w.dim);
  TEST_ASSERT_FALSE(w.over(now));
  TEST_ASSERT_FALSE(run(10, false, true));  // the disc turned by hand: lit, and it counts
  TEST_ASSERT_FALSE(w.dim);
  w.skip(); run(10, false);
  TEST_ASSERT_TRUE(w.dim);
  TEST_ASSERT_FALSE(w.over(now));
  w.skip();
  TEST_ASSERT_TRUE(w.over(now));
}

static void test_talk() {
  idle::Talk t;
  uint32_t now = 0;
  const auto run = [&](uint32_t ms, float level) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < ms; i += 10) n += t.step(now += 10, level);
    return n;
  };
  TEST_ASSERT_EQUAL(0, run(60000, 0.026f) + run(500, 0.035f) + run(60000, 0.026f));  // the room
  TEST_ASSERT_EQUAL(0, run(100, 0.3f) + run(2000, 0.026f));                          // a knock
  for (int i = 0; i < 100; ++i) {  // words and pauses, for minutes: heard to the end
    TEST_ASSERT_GREATER_THAN(100, run(2000, 0.15f));
    run(400, 0.03f);
  }
  run(60000, 0.15f);  // a machine started: after a while it is the room
  TEST_ASSERT_EQUAL(0, run(60000, 0.15f));
}

// ---- the vocoder
static void place(int s, float& x, float& y) {
  const float a = (s % 12) * (float)M_PI / 6, r = circle::minor(s) ? 119 : 197;
  x = 233 + r * sinf(a); y = 233 - r * cosf(a);
}
static void test_circle() {
  for (int s = 0; s < circle::CHORDS; ++s) {
    float x, y;
    place(s, x, y);
    TEST_ASSERT_EQUAL_INT(s, circle::at(x, y));
    TEST_ASSERT_TRUE(circle::on(s, x, y));
    if (!circle::minor(s)) TEST_ASSERT_EQUAL_INT((circle::root(s) + 7) % 12, circle::root((s + 1) % 12));  // a fifth on
    else TEST_ASSERT_EQUAL_INT((circle::root(s - 12) + 9) % 12, circle::root(s));                          // the relative minor
    // the name begins with the root's letter
    static const int PC[7] = { 9, 11, 0, 2, 4, 5, 7 };  // A..G
    const char* n = circle::name(s);
    const int acc = n[1] == '#' ? 1 : n[1] == 'b' ? 11 : 0;
    TEST_ASSERT_EQUAL_INT(circle::root(s), (PC[n[0] - 'A'] + acc) % 12);
    TEST_ASSERT_EQUAL_INT(circle::minor(s), n[strlen(n) - 1] == 'm');
    {
      const music::Chord c = circle::chord(s);
      TEST_ASSERT_EQUAL_INT(3, c.n);
      int have = 0;
      for (int i = 0; i < c.n; ++i) {
        TEST_ASSERT_TRUE(c.note[i] >= 67 && c.note[i] < 79 && (!i || c.note[i] > c.note[i - 1]));
        have |= 1 << ((c.note[i] - circle::root(s) + 60) % 12);
      }
      TEST_ASSERT_EQUAL_INT(1 | 1 << (circle::minor(s) ? 3 : 4) | 1 << 7, have);
    }
  }
  TEST_ASSERT_FLOAT_WITHIN(20, 3000, robot::LowPass::hz(0.51f));
  TEST_ASSERT_EQUAL_INT(circle::BUTTON, circle::at(233, 233));
  TEST_ASSERT_EQUAL_INT(0, circle::chord(circle::NONE).n);
}
static void test_keys() {
  circle::Keys k;
  float x, y, x2, y2;
  place(0, x, y); place(1, x2, y2);
  k.down(x, y); TEST_ASSERT_EQUAL_INT(0, k.sounding);
  k.move(x2, y2); TEST_ASSERT_EQUAL_INT(1, k.sounding);  // slid over to the next
  k.up(); TEST_ASSERT_EQUAL_INT(circle::NONE, k.sounding);
  k.down(233, 233); TEST_ASSERT_EQUAL_INT(circle::NONE, k.sounding);
  k.move(x, y); TEST_ASSERT_EQUAL_INT(circle::NONE, k.sounding); k.up();  // began on the button
  // a finger that trembles on the border does not change the chord
  k.down(x, y);
  for (float d : { 14.0f, 16.0f, 17.0f }) k.move(233 + 190 * sinf(d * (float)M_PI / 180), 233 - 190 * cosf(d * (float)M_PI / 180));
  TEST_ASSERT_EQUAL_INT(0, k.sounding);
  k.setHold(true); k.up(); TEST_ASSERT_EQUAL_INT(0, k.sounding);  // goes on
  k.down(x2, y2); k.up(); TEST_ASSERT_EQUAL_INT(1, k.sounding);
  k.down(x2, y2); k.up(); TEST_ASSERT_EQUAL_INT(circle::NONE, k.sounding);  // touched again: off
  k.down(x, y); k.up(); k.setHold(false); TEST_ASSERT_EQUAL_INT(circle::NONE, k.sounding);
}
static robot::Robot rb;
static std::vector<float> speak(int chord, float amp, float vol, float low = 1) {  // a buzz of 110 Hz like a voice, no speaker near
  rb = robot::Robot(); rb.begin(SR); rb.lowpass = low;
  float m[BL] = {}, sent[BL] = {}, y[BL];
  while (rb.ear.learning()) rb.run(m, sent, y, vol);
  for (int b = 0; b < 100; ++b) rb.run(m, sent, y, vol);
  rb.chord(circle::chord(chord));
  std::vector<float> out;
  float ph = 0, a1 = 0, a2 = 0;
  for (int b = 0; b < 1000; ++b) {
    for (float& i : m) {
      ph += 110 / SR; float p = 0;
      if (ph >= 1) { ph -= 1; p = 1; }
      const float v = p + 1.93f * a1 - 0.95f * a2; a2 = a1; a1 = v;
      i = amp * 0.12f * v;
    }
    rb.run(m, sent, y, vol);
    if (b > 200) out.insert(out.end(), y, y + BL);
  }
  return out;
}
static void test_robot() {
  const auto x = speak(0, 0.02f, 1);  // C major: G4 C5 E5
  float in = 0, beside = 0;
  for (int k : { 67, 72, 76 }) for (int h = 2; h <= 4; ++h) in += tone(x, h * synth::noteHz(k + 0.075f));  // one of the two detuned ones
  for (int k : { 67, 72, 76 }) for (int h = 2; h <= 4; ++h) beside += tone(x, h * synth::noteHz(k + 0.5f));  // between the keys
  printf("robot: chord %.4f beside %.4f peak %.3f\n", in, beside, peakOf(x));
  TEST_ASSERT_TRUE(in > 5 * beside);
  TEST_ASSERT_TRUE(peakOf(x) > 0.1f);
  // the low-pass: hardly anything at the bottom, 12 dB per octave above
  const auto d = speak(0, 0.02f, 1, 0.2f);  // 1 kHz
  const float f1 = 2 * synth::noteHz(72.075f), f4 = 6 * synth::noteHz(72.075f);
  const float less = (tone(d, f4) / tone(d, f1)) / (tone(x, f4) / tone(x, f1));
  printf("robot: low-pass %.1f dB\n", 20 * log10f(less));
  TEST_ASSERT_TRUE(less < 0.3f && less > 0.05f);
  TEST_ASSERT_TRUE(peakOf(speak(0, 0.5f, 4)) <= changer::LOUDEST);
  TEST_ASSERT_TRUE(peakOf(speak(0, 0.0f, 4)) < 1e-4f);       // nobody speaks: silence
  TEST_ASSERT_TRUE(peakOf(speak(circle::NONE, 0.02f, 4)) < 1e-4f);  // no chord: silence
}

// ---- the menu
static int swipe(Swipe& w, float from, float to, int ms, float y = 224) {  // and lets it settle
  uint32_t t = 1000;
  w.down(from, y, t);
  for (int i = 1; i <= ms / 10; ++i) w.move(from + (to - from) * i / (ms / 10), y, t += 10);
  const int r = w.up(t);
  for (int i = 0; i < 100; ++i) w.tick(0.03f);
  TEST_ASSERT_TRUE(w.still() && w.at == w.middle());
  return r;
}
static void test_swipe() {
  Swipe w;
  w.cards = 7;
  TEST_ASSERT_EQUAL_INT(0, swipe(w, 233, 236, 80));                                                    // a tap on the middle one
  TEST_ASSERT_EQUAL_INT(Swipe::NOTHING, swipe(w, 440, 440, 80)); TEST_ASSERT_EQUAL_INT(1, w.middle());  // on the one beside it
  TEST_ASSERT_EQUAL_INT(Swipe::NOTHING, swipe(w, 20, 20, 80)); TEST_ASSERT_EQUAL_INT(0, w.middle());
  TEST_ASSERT_EQUAL_INT(Swipe::NOTHING, swipe(w, 280, 200, 120)); TEST_ASSERT_EQUAL_INT(1, w.middle());  // a short quick one
  swipe(w, 200, 280, 120); TEST_ASSERT_EQUAL_INT(0, w.middle());
  swipe(w, 200, 280, 120); TEST_ASSERT_EQUAL_INT(6, w.middle());  // round
  swipe(w, 280, 200, 120); TEST_ASSERT_EQUAL_INT(0, w.middle());
  swipe(w, 280, 200, 900); TEST_ASSERT_EQUAL_INT(0, w.middle());  // slowly and not far: back
  swipe(w, 400, 60, 300); TEST_ASSERT_EQUAL_INT(1, w.middle());   // far and quick: still the next one
  TEST_ASSERT_EQUAL_INT(Swipe::NOTHING, swipe(w, 233, 233, 80, 420));  // below the cards
  w.next(); w.next(); for (int i = 0; i < 100; ++i) w.tick(0.03f);
  TEST_ASSERT_EQUAL_INT(3, w.middle());
  // a finger that stops the moving row chooses nothing
  w.next(); w.tick(0.03f);
  w.down(233, 224, 1); TEST_ASSERT_EQUAL_INT(Swipe::NOTHING, w.up(50));
}

// ---- the clock
static void test_clock() {
  using namespace princessclock;
  TEST_ASSERT_EQUAL_INT(2, weekday(2026, 12, 29));
  TEST_ASSERT_EQUAL_INT(6, weekday(2000, 1, 1));
  TEST_ASSERT_EQUAL_INT(2, weekday(2028, 2, 29));
  TEST_ASSERT_EQUAL_INT(3, weekday(2028, 3, 1));
  TEST_ASSERT_TRUE((Now{ 2026, 12, 29, 23, 59, 59 }.good()));
  TEST_ASSERT_FALSE((Now{ 2000, 1, 1, 0, 0, 0 }.good()));
  TEST_ASSERT_FALSE((Now{ 2026, 12, 29, 24, 0, 0 }.good()));
  bool been[7][7] = {};
  Shift was = shift(0, 0);
  for (int m = 0; m < 24 * 60; ++m) {  // everywhere, by one pixel at a time
    const Shift s = shift(m / 60, m % 60);
    TEST_ASSERT_TRUE(abs(s.x) <= 3 && abs(s.y) <= 3);
    TEST_ASSERT_TRUE(abs(s.x - was.x) + abs(s.y - was.y) <= 1);
    been[s.y + 3][s.x + 3] = true;
    was = s;
  }
  for (auto& r : been) for (bool b : r) TEST_ASSERT_TRUE(b);
  Plug p;
  TEST_ASSERT_FALSE(p.step(true)); TEST_ASSERT_FALSE(p.step(true)); TEST_ASSERT_TRUE(p.step(true)); TEST_ASSERT_TRUE(p.in);
  TEST_ASSERT_FALSE(p.step(false)); TEST_ASSERT_FALSE(p.step(true)); TEST_ASSERT_FALSE(p.step(false)); TEST_ASSERT_FALSE(p.step(false));
  TEST_ASSERT_TRUE(p.in);
  TEST_ASSERT_TRUE(p.step(false)); TEST_ASSERT_FALSE(p.in);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_pitch_and_formant);
  RUN_TEST(test_softer_near_zero);
  RUN_TEST(test_low_is_heard);
  RUN_TEST(test_silence_and_limit);
  RUN_TEST(test_learns_by_itself);
  RUN_TEST(test_does_not_howl);
  RUN_TEST(test_knob);
  RUN_TEST(test_finger);
  RUN_TEST(test_scrub_is_smooth);
  RUN_TEST(test_tarot_draw);
  RUN_TEST(test_tarot_flow);
  RUN_TEST(test_disc);
  RUN_TEST(test_trim);
  RUN_TEST(test_pen);
  RUN_TEST(test_idle);
  RUN_TEST(test_talk);
  RUN_TEST(test_circle);
  RUN_TEST(test_keys);
  RUN_TEST(test_robot);
  RUN_TEST(test_swipe);
  RUN_TEST(test_clock);
  return UNITY_END();
}
