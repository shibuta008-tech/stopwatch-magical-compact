// The screen's pictures, drawn on the Mac with the device's own drawing code
#include "../../src/intro/intro_face.h"
#include "../../src/menu_face.h"
#include "../../src/menu_swipe.h"
#include "../../src/vocoder/vocoder_face.h"
#include "../../src/clock/clock_face.h"
#include "../../src/pen/pen_face.h"
#include "../../src/scratch/disc_face.h"
#include "../../src/tarot/tarot_face.h"
#include "../../src/voice/face.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>

void astroPictures(M5Canvas& c, const std::function<void(const std::string&)>& save);  // astro.cpp

static bool save(M5Canvas& c, const std::string& name) {
  FILE* f = fopen((name + ".ppm").c_str(), "wb");
  if (!f) return false;
  constexpr int N = face::SIZE;
  fprintf(f, "P6 %d %d 255\n", N, N);
  for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {
    const auto p = c.readPixelRGB(x, y);
    const int dx = 2 * x - N + 1, dy = 2 * y - N + 1;
    const bool in = dx * dx + dy * dy <= N * N;  // the round glass
    const unsigned char o[3] = { in ? p.R8() : (unsigned char)60, in ? p.G8() : (unsigned char)60, in ? p.B8() : (unsigned char)60 };
    fwrite(o, 1, 3, f);
  }
  fclose(f);
  return true;
}

// Letters the fonts do not have
static int missing(const lgfx::IFont& font, const char* s) {
  int n = 0;
  for (; *s; s += tarotface::letter(s)) {
    const uint8_t* u = (const uint8_t*)s;
    const int l = tarotface::letter(s);
    const uint16_t code = l == 1 ? u[0] : l == 2 ? (u[0] & 31) << 6 | (u[1] & 63) : (u[0] & 15) << 12 | (u[1] & 63) << 6 | (u[2] & 63);
    lgfx::FontMetrics m;
    font.getDefaultMetric(&m);
    if (!font.updateFontMetric(&m, code)) { printf("MISSING U+%04X %.*s\n", code, l, s); ++n; }
  }
  return n;
}

static void menu(M5Canvas& c, float at) {
  static menuface::Cards cards;
  static M5Canvas strip;
  static const bool ok = (strip.setColorDepth(16), strip.createSprite(menuface::SIZE, menuface::STRIP_H)) && cards.begin();
  if (!ok) exit(1);
  menuface::draw(c);
  menuface::strip(strip, cards, at, Swipe::PITCH);
  strip.pushSprite(&c, 0, menuface::STRIP_Y);
}

int main(int n_, char** v) {
  const std::string out = std::string(v[1]) + "/";
  M5Canvas c;
  c.setColorDepth(16);
  if (!c.createSprite(face::SIZE, face::SIZE)) return 1;
  if (n_ > 2) {  // frames of the opening, 30 a second, as raw RGB: for a film
    M5Canvas band;
    band.setColorDepth(16);
    if (!band.createSprite(face::SIZE, 60)) return 1;
    for (int f = 0; f < 120; ++f) {
      const float t = f / 30.0f;
      if (t < introface::END) for (int y = 0; y < face::SIZE; y += 60) {  // in bands, as on the device
        introface::Band b = { band, y, 60 };
        introface::draw(b, t, atoi(v[2]));
        band.pushSprite(&c, 0, y);
      } else menu(c, 0);
      for (int y = 0; y < face::SIZE; ++y) for (int x = 0; x < face::SIZE; ++x) {
        const auto p = c.readPixelRGB(x, y);
        const int dx = 2 * x - face::SIZE + 1, dy = 2 * y - face::SIZE + 1;
        const bool in = dx * dx + dy * dy <= face::SIZE * face::SIZE;
        const unsigned char o[3] = { in ? p.R8() : (unsigned char)60, in ? p.G8() : (unsigned char)60, in ? p.B8() : (unsigned char)60 };
        fwrite(o, 1, 3, stdout);
      }
    }
    return 0;
  }
  struct { const char* name; face::State s; } all[7];
  const char* n[7] = { "low", "plain", "high", "end", "volume", "ready", "error" };
  for (int i = 0; i < 7; ++i) { all[i].name = n[i]; all[i].s.volume = 40; }
  all[0].s.shift = -5; all[0].s.level = 0.4f;
  all[2].s.shift = 7; all[2].s.level = 0.8f;
  all[3].s.shift = -12;
  all[4].s.shift = 10; all[4].s.volume = 100; all[4].s.volumeLit = true;
  all[5].s.getReady = true;
  all[6].s.error = "音声エラー";
  for (auto& a : all) { face::draw(c, a.s); if (!save(c, out + a.name)) return 1; }

  menu(c, 0);
  save(c, out + "menu");
  menuface::settings(c, 6); save(c, out + "settings");
  menuface::settings(c, 0); save(c, out + "settings_off");
  menu(c, 1);
  save(c, out + "menu_vocoder");
  {
    vocoderface::State v;
    vocoderface::draw(c, v); save(c, out + "vocoder");
    v.sounding = 0; v.level = 0.4f; vocoderface::draw(c, v); save(c, out + "vocoder_chord");
    v.sounding = 17; v.hold = true; vocoderface::draw(c, v); save(c, out + "vocoder_hold");
    v.getReady = true; v.sounding = -1; vocoderface::draw(c, v); save(c, out + "vocoder_ready");
    vocoderface::settings(c, v); save(c, out + "vocoder_settings");
  }
  menu(c, 4);
  save(c, out + "menu_astro");
  for (int i = 2; i < 7; ++i) { menu(c, i); save(c, out + "menu_" + std::to_string(i)); }
  menu(c, 1.4f); save(c, out + "menu_moving");
  menu(c, menuface::ROWS - 1);
  save(c, out + "menu_last");

  M5Canvas ground;
  ground.setColorDepth(16);
  if (!ground.createSprite(face::SIZE, face::SIZE)) return 1;
  clockface::ground(ground);
  const auto clock = [&](princessclock::Now n, bool set, bool hint, const char* name) {
    clockface::still(c, ground, n, set, hint);
    if (set) clockface::moving(c, n, n.second + 0.02f);
    save(c, out + name);
  };
  clock({ 2026, 12, 29, 12, 34, 10 }, true, false, "clock");
  clock({ 2026, 12, 29, 9, 5, 50 }, true, true, "clock_hint");
  clock({ 2027, 10, 26, 20, 58, 38 }, true, false, "clock_2");
  clock({ 2027, 1, 3, 17, 46, 0 }, true, false, "clock_3");
  clock({}, false, true, "clock_unset");

  uint8_t peaks[discface::RING];
  for (int i = 0; i < discface::RING; ++i) peaks[i] = (uint8_t)(255 * fabsf(sinf(i * 0.21f) * cosf(i * 0.05f)));
  discface::State d;
  discface::draw(c, d); save(c, out + "scratch_empty");
  d.recording = 3.4f; discface::draw(c, d); save(c, out + "scratch_recording");
  d.recording = -1; d.has = true; d.peaks = peaks; discface::draw(c, d); save(c, out + "scratch_ready");
  d.playing = true; d.where = 0.6f; discface::draw(c, d); save(c, out + "scratch_playing");

  pengame::Game g;
  g.start(false);
  const auto run = [&](float s) { for (float t = 0; t < s; t += 0.01f) g.step(0.01f, true); };
  g.made = 11; run(0.6f); penface::game(c, g, -1); save(c, out + "pen_up");
  g.press(); run(0.13f); penface::game(c, g, -1); save(c, out + "pen_press");
  run(0.12f); penface::game(c, g, 0.3f); save(c, out + "pen_send");
  run(1.0f); g.press(); run(0.13f); penface::game(c, g, -1); save(c, out + "pen_blocked");
  run(0.3f); g.flip(); run(0.06f); penface::game(c, g, -1); save(c, out + "pen_flip");
  penface::slip(c, 123, 754, 4567, 7308); save(c, out + "pen_slip");
  if (missing(fonts::lgfxJapanGothicP_28, "¥本向きが逆です労働明細書差引支給額") + missing(fonts::lgfxJapanGothicP_24, "裏返すタッチ閉じる黄終わる青次へ工場組立") +
      missing(fonts::lgfxJapanGothicP_20, "×¥社会保障費税金総支給額これまで本分秒")) return 1;

  astroPictures(c, [&](const std::string& name) { save(c, out + name); });

  using namespace tarot;
  std::ifstream f("../../assets/tarot.bin", std::ios::binary);
  const std::vector<uint8_t> blob((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  M5Canvas back, art;
  for (M5Canvas* k : { &back, &art }) { k->setColorDepth(16); if (!k->createSprite(ART_W_MAX, ART_H)) return 1; }
  tarotface::makeBack(back);
  tarotface::home(c, 1); save(c, out + "tarot_home");
  tarotface::shuffle(c, back, 0.4f); save(c, out + "tarot_shuffle");
  Flow w;
  w.start(2, { { 0, 63, 77 }, { false, true, false } });
  w.shuffled();
  tarotface::show(c, w, back, false); save(c, out + "tarot_closed");
  tarotface::show(c, w, back, true, 0.5f); save(c, out + "tarot_turning");
  w.next();
  tarotface::loadArt(art, blob.data(), 0, false);
  tarotface::show(c, w, art, true); save(c, out + "tarot_open");
  w.next(); w.next();
  tarotface::loadArt(art, blob.data(), 63, true);
  tarotface::show(c, w, art, true); save(c, out + "tarot_reversed");
  auto p = tarotface::layout(c, SPREAD[2], w.reading);
  tarotface::page(c, p, 0); save(c, out + "tarot_page");
  tarotface::page(c, p, p.most()); save(c, out + "tarot_page_end");
  p = tarotface::layout(c, SPREAD[0], w.reading);
  tarotface::page(c, p, 0); save(c, out + "tarot_page_one");

  int bad = 0;
  for (const Card& k : CARD) {
    bad += missing(fonts::lgfxJapanGothicP_28, k.name) + missing(fonts::lgfxJapanGothic_24, k.name);
    c.setFont(&fonts::lgfxJapanGothicP_28);
    if (c.textWidth((std::string(k.name) + "（逆）").c_str()) > 350) printf("WIDE %s\n", k.name);
    for (const Side& s : k.side) {
      bad += missing(fonts::lgfxJapanGothicP_24, s.keyword);
      for (const char* t : s.text) bad += missing(fonts::lgfxJapanGothic_24, t);
    }
    if (!tarotface::loadArt(art, blob.data(), (int)(&k - CARD), false)) { printf("NO PICTURE %s\n", k.name); ++bad; }
  }
  printf("tarot: %d problems\n", bad);
  return bad ? 1 : 0;
}
