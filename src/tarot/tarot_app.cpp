// The tarot: one, two or three of the 78 cards, and what they say.
#include <M5Unified.h>
#include <Preferences.h>
#include <bootloader_random.h>
#include <esp_random.h>

#include "../app.h"
#include "../idle.h"
#include "tarot_face.h"

extern const uint8_t ART[] asm("_binary_assets_tarot_bin_start");

namespace {

using namespace tarot;
constexpr uint32_t FRAME_MS = 33, SHUFFLE_MS = 1700, TURN_MS = 360;
constexpr int TAP = 14, SWIPE = 50;  // pixels

M5Canvas s_c(&M5.Display), s_back, s_art;
Flow s_f;
tarotface::Page s_page;
Preferences s_nvs;
float s_scroll = 0, s_speed = 0;  // the page: pixels, pixels a frame
uint32_t s_at = 0;                // when the shuffling or the turning began
bool s_turning = false, s_dirty = true;
int s_loaded = -1;                // the card in s_art (+ 100: reversed)

void art() {
  const int card = s_f.reading.card[s_f.pos];
  const bool rev = s_f.reading.reversed[s_f.pos];
  const int id = card + (rev ? 100 : 0);
  if (id == s_loaded) return;
  if (!tarotface::loadArt(s_art, ART, card, rev)) Serial.printf("tarot: picture %d not drawn\n", card);
  s_loaded = id;
}

void start(int spread) {
  bootloader_random_enable();  // no radio runs: without this the generator has little true chance to draw from
  delay(2);
  const Reading r = drawCards(SPREAD[spread].cards, [] { return esp_random(); });
  bootloader_random_disable();
  if (s_nvs.getInt("spread", 0) != spread) s_nvs.putInt("spread", spread);
  s_f.start(spread, r);
  s_at = millis();
  s_dirty = true;
}

void next() {
  if (s_turning) return;
  if (s_f.screen == HOME) return start(s_f.spread);
  const bool closed = s_f.screen == SHOW && !s_f.open[s_f.pos];
  s_f.next();
  if (closed) { art(); s_turning = true; s_at = millis(); }
  if (s_f.screen == PAGE) { s_page = tarotface::layout(s_c, s_f.now(), s_f.reading); s_scroll = s_speed = 0; }
  s_dirty = true;
}
void back() {
  if (s_turning) return;
  if (!s_f.back()) app::go(app::MENU);
  s_dirty = true;
}

void hands() {
  static int x0 = 0, y0 = 0, yl = 0, x = 0, y = 0;
  static bool down = false, moved = false;
  const auto t = M5.Touch.getDetail();
  const bool d = M5.Touch.getCount() > 0 && t.isPressed();
  if (d) { x = t.x; y = t.y; }
  if (d && !down) { x0 = x; y0 = yl = y; moved = false; s_speed = 0; }
  if (d && (abs(x - x0) > TAP || abs(y - y0) > TAP)) moved = true;
  if (d && moved && s_f.screen == PAGE && y != yl) {
    s_scroll -= y - yl;
    s_speed = 0.5f * s_speed - 0.5f * (y - yl);
    yl = y;
    s_dirty = true;
  }
  if (!d && down) {
    const int dx = x - x0, dy = y - y0;
    if (s_f.screen == HOME) {
      const int i = moved ? -1 : tarotface::rowAt(x, y);
      if (i >= 0) start(i);
    } else if (s_f.screen == SHOW) {
      if (!moved || (dx < -SWIPE && abs(dx) > abs(dy))) next();
      else if (dx > SWIPE && dx > abs(dy)) back();
    } else if (s_f.screen == SHUFFLE && !moved) {
      next();
    }
  }
  down = d;
  if (M5.BtnA.wasPressed()) back();
  if (M5.BtnB.wasPressed()) next();
  if (!d && s_f.screen == PAGE && fabsf(s_speed) > 0.3f) { s_scroll += s_speed; s_speed *= 0.97f; s_dirty = true; }
  const float most = s_page.most();
  if (s_scroll < 0) s_scroll = s_speed = 0;
  if (s_scroll > most) { s_scroll = most; s_speed = 0; }
}

void frame(uint32_t now) {
  if (s_f.screen == SHUFFLE) {
    const float t = (now - s_at) / (float)SHUFFLE_MS;
    if (t < 1) { tarotface::shuffle(s_c, s_back, t); s_c.pushSprite(0, 0); return; }
    s_f.shuffled();
    s_dirty = true;
  }
  if (!s_dirty) return;
  s_dirty = false;
  switch (s_f.screen) {
    case HOME: tarotface::home(s_c, s_f.spread); break;
    case SHOW: {
      const bool open = s_f.open[s_f.pos];
      if (s_turning) {
        const float t = (now - s_at) / (float)TURN_MS;
        if (t < 1) {
          tarotface::show(s_c, s_f, t < 0.5f ? s_back : s_art, true, 0.98f * fabsf(cosf(t * (float)M_PI)));
          s_dirty = true;
          break;
        }
        s_turning = false;
      }
      if (open) art();
      tarotface::show(s_c, s_f, open ? s_art : s_back, open);
      break;
    }
    case PAGE: tarotface::page(s_c, s_page, (int)s_scroll); break;
    default: break;
  }
  s_c.pushSprite(0, 0);
}

// Serial: the buttons, for tests from the computer
void readSerial() {
  switch (Serial.available() ? Serial.read() : 0) {
    case 'n': next(); break;
    case 'b': back(); break;
    case 'o': idle::g_watch.skip(); break;
    case 'm': app::go(app::MENU);
    default: return;
  }
  Serial.printf("tarot: screen=%d spread=%d pos=%d card=%d reversed=%d scroll=%d/%d heap=%u\n", s_f.screen, s_f.spread, s_f.pos,
                s_f.reading.card[s_f.pos], s_f.reading.reversed[s_f.pos], (int)s_scroll, s_page.most(), (unsigned)ESP.getFreeHeap());
}

}  // namespace

void tarotapp::setup() {
  auto c = M5.config();
  c.serial_baudrate = 115200;
  c.internal_spk = false;
  c.internal_mic = false;
  c.internal_imu = false;
  M5.begin(c);
  Serial.setTxTimeoutMs(5);
  s_nvs.begin("tarot");
  const int last = s_nvs.getInt("spread", 0);
  s_f.spread = last >= 0 && last < SPREADS ? last : 0;
  bool ok = true;
  for (M5Canvas* k : { &s_c, &s_back, &s_art }) {
    k->setColorDepth(16);
    k->setPsram(true);
    ok = (k == &s_c ? k->createSprite(tarotface::SIZE, tarotface::SIZE) : k->createSprite(ART_W_MAX, ART_H)) && ok;
  }
  if (!ok) Serial.println("tarot: no memory");
  tarotface::makeBack(s_back);
  Serial.println("tarot: n next | b back | m menu");
}

void tarotapp::loop() {
  static uint32_t at = 0;
  M5.update();
  if (!idle::watch()) hands();
  idle::light();
  if (idle::over()) idle::off();
  readSerial();
  const uint32_t now = millis();
  if (now - at >= FRAME_MS) { at = now; frame(now); }
  delay(5);
}
