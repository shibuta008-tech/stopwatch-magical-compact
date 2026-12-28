// How loud the vocoder may be before a held chord goes on by itself (see lim.cpp):
//   clang++ -std=c++17 -O2 -Isrc tools/lim_robot.cpp -o /tmp/limr && /tmp/limr docs/measured-way.f32
#include <algorithm>
#include <cstdio>
#include <vector>

#include "vocoder/circle.h"
#include "vocoder/robot.h"

static robot::Robot c;
static float wary = 0.2f;
static std::vector<float> h(640);
struct R { float words, rest; };  // RMS while somebody speaks, and in the pauses
static R run(int key, float low, float vol, bool cancel, float moved, float bend, bool change, float room) {
  const int B = 64;
  const float SR = 44643;
  c = robot::Robot(); c.begin(SR); c.ear.echoOff = !cancel; c.lowpass = low; c.wary = wary;
  std::vector<float> sent(2048, 0.f), g = h;
  uint32_t r = 7, q = 3;
  float ph = 0, a1 = 0, a2 = 0;
  for (int k = 200; k < 640; k++) { q = q * 1664525u + 1013904223u; g[k] = h[k] + moved * ((int32_t)q / 2147483648.f) * .07f * expf(-(k - 200) / 50.f); }
  double sp = 0, wo = 0; int na = 0, nw = 0;
  for (int b = 0; b < 4600; b++) {
    float m[B], y[B];
    const long n = sent.size();
    const bool talk = b > 1500 && (b / 240) % 3;
    const auto& w = b < 1500 ? h : g;
    c.chord(circle::chord(change ? (key + b / 300) % 24 : key));
    for (int i = 0; i < B; i++) {
      r = r * 1664525u + 1013904223u;
      float e = 0;
      for (int k = 190; k < 450; k++) { const float s = sent[n - B + i - k]; e += w[k] * (s - bend * s * fabsf(s)); }
      ph += (130 + 20 * sinf(b * .01f)) / SR;
      float p = 0;
      if (ph >= 1) { ph -= 1; p = 1; }
      const float y0 = p + 1.93f * a1 - .95f * a2; a2 = a1; a1 = y0;
      m[i] = std::max(-1.f, std::min(1.f, e + (talk ? .02f * .12f * y0 : 0) + room * ((int32_t)r / 2147483648.f)));
    }
    c.run(m, &sent[n - B], y, vol);
    sent.insert(sent.end(), y, y + B);
    if (b > 1900) for (float z : y) {
      if (!talk && b % 240 > 190) { sp += z * z; na++; }
      if (talk) { wo += z * z; nw++; }
    }
  }
  return { (float)sqrt(wo / nw), (float)sqrt(sp / na) };
}
int main(int, char** v) {
  FILE* f = fopen(v[1], "rb");
  if (!f || fread(h.data(), 4, 640, f) != 640) return 1;
  if (v[2]) wary = atof(v[2]);
  struct { const char* n; bool on; float mv, bd; } C[] = { { "canceller", 1, 0, .3 }, { "moved", 1, .5, .3 }, { "moved, distorting", 1, 1, 1 } };
  for (float low : { 1.f, 0.6f, 0.2f }) for (auto& k : C) {
    printf("low pass %.1f %-18s", low, k.n);
    for (int ch : { 0, 2, 5, 12, 18, 100 }) {
      float db = -24; R last = {}, now;
      for (; db < 18; db += 3) { now = run(ch % 100, low, powf(10, db / 20), k.on, k.mv, k.bd, ch == 100, .0003f); if (now.rest > .01) break; last = now; }
      printf(" %4s %+3.0f dB (%.3f)", ch == 100 ? "all" : circle::name(ch), db, last.words);
    }
    printf("\n"); fflush(stdout);
  }
}
