// The pen factory: blue caps the pen and brings the next one, a touch turns it over, yellow ends the work: the payslip,
// then the menu.
#include <M5Unified.h>
#include <Preferences.h>
#include <esp_random.h>

#include "../app.h"
#include "../idle.h"
#include "pen_face.h"
#include "pen_sound.h"

namespace {

constexpr uint32_t FRAME_MS = 33, POP_MS = 700, SLIP_MS = 500;  // the payslip stays at least this long: quick presses go on

M5Canvas s_c(&M5.Display);
pengame::Game s_g;
Preferences s_nvs;
uint32_t s_from = 0, s_popAt = 0, s_slipAt = 0;
bool s_slip = false, s_pop = false;

void finish() {
  if (s_slip) return;
  s_slip = true;
  pensound::end();
  s_slipAt = millis();
  const uint32_t pens = s_nvs.getUInt("pens", 0) + s_g.made;
  const int32_t net = s_nvs.getInt("net", 0) + pengame::slip(s_g.yen()).net;
  if (s_g.made) { s_nvs.putUInt("pens", pens); s_nvs.putInt("net", net); }
  penface::slip(s_c, s_g.made, (s_slipAt - s_from) / 1000, pens, net);
  s_c.pushSprite(0, 0);
  Serial.printf("pen: end, made %lu, all time %lu pens, %ld yen\n", (unsigned long)s_g.made, (unsigned long)pens, (long)net);
}

// Serial: the buttons, for tests from the computer
void readSerial() {
  switch (Serial.available() ? Serial.read() : 0) {
    case 'n': s_g.press(); break;
    case 't': s_g.flip(); break;
    case 'e': finish(); return;
    case 'm': pensound::end(); app::go(app::MENU);
    case 'z':  // all time: from nothing again
      Serial.printf("pen: all time was %lu pens, %ld yen", (unsigned long)s_nvs.getUInt("pens", 0), (long)s_nvs.getInt("net", 0));
      s_nvs.remove("pens");
      s_nvs.remove("net");
      Serial.printf("; now %lu pens, %ld yen\n", (unsigned long)s_nvs.getUInt("pens", 0), (long)s_nvs.getInt("net", 0));
      return;
    case 'o': idle::g_watch.skip(); break;
    case 's': break;
    default: return;
  }
  Serial.printf("pen: state=%d tip=%s made=%lu blocked=%.1f slip=%d heap=%u\n", s_g.state, s_g.target == 0 ? "up" : "down",
                (unsigned long)s_g.made, s_g.blocked, s_slip, (unsigned)ESP.getFreeHeap());
}

}  // namespace

void penapp::setup() {
  auto c = M5.config();
  c.serial_baudrate = 115200;
  c.internal_spk = true;
  c.internal_mic = false;
  c.internal_imu = false;
  M5.begin(c);
  Serial.setTxTimeoutMs(5);
  s_nvs.begin("pen");
  s_c.setColorDepth(16);
  s_c.setPsram(true);
  if (!s_c.createSprite(penface::SIZE, penface::SIZE)) Serial.println("pen: no memory");
  s_g.start(esp_random() & 1);
  s_from = millis();
  pensound::begin();
  pensound::comes();
  Serial.println("pen: n next | t turn | e end | s stat | z all time to 0 | m menu");
}

void penapp::loop() {
  static uint32_t at = 0, last = micros();
  static bool down = false, armed = false;
  M5.update();
  readSerial();
  const uint32_t now = millis(), us = micros();
  const float dt = fminf(0.05f, (us - last) / 1e6f);
  last = us;
  const bool waking = idle::watch();
  idle::light();
  if (idle::over()) { finish(); idle::off(); }  // what was made is paid
  const bool d = M5.Touch.getCount() > 0, touched = d && !down && !waking;
  down = d;
  if (s_slip) {
    // a press begun on the payslip closes it, once let go: the menu does not find it pressed
    if (now - s_slipAt > SLIP_MS && (touched || (!waking && (M5.BtnA.wasPressed() || M5.BtnB.wasPressed())))) armed = true;
    if (armed && !d && !M5.BtnA.isPressed() && !M5.BtnB.isPressed()) app::go(app::MENU);
    delay(5);
    return;
  }
  if (!waking && M5.BtnA.wasPressed()) return finish();
  if (!waking && M5.BtnB.wasPressed()) s_g.press();
  if (touched) s_g.flip();
  if (s_g.step(dt, esp_random() & 1)) { s_pop = true; s_popAt = now; pensound::capped(); }
  if (now - at >= FRAME_MS) {
    at = now;
    if (now - s_popAt >= POP_MS) s_pop = false;
    penface::game(s_c, s_g, s_pop ? (now - s_popAt) / (float)POP_MS : -1);
    s_c.pushSprite(0, 0);
  }
  delay(2);
}
