// M5Stack StopWatch: a menu of seven apps and a setting, shown at every start.
#include <M5Unified.h>
#include <Preferences.h>
#include <bootloader_random.h>
#include <esp_random.h>

#include "app.h"
#include "idle.h"
#include "intro/intro_face.h"
#include "menu_face.h"
#include "menu_swipe.h"
#include "unit_mic.h"

extern const uint8_t INTRO[] asm("_binary_assets_intro_pcm_start");
extern const uint8_t INTRO_END[] asm("_binary_assets_intro_pcm_end");

static_assert(menuface::STRIP_Y + menuface::CARD_Y == Swipe::CARD_MIDDLE && menuface::CARD_H == 2 * Swipe::CARD_HALF, "the cards");

namespace {

// Kept through a restart, not through power off or a crash of the app: then the menu comes
struct Order { uint32_t magic, id; };
RTC_NOINIT_ATTR Order s_order;
constexpr uint32_t MAGIC = 0x5A17C0DE;

app::Id s_app = app::MENU;
M5Canvas s_c(&M5.Display), s_strip(&M5.Display);
menuface::Cards s_cards;
Swipe s_row;
M5Canvas s_band[2] = { M5Canvas(&M5.Display), M5Canvas(&M5.Display) };  // of the cards while they move; intro() needs the memory
int s_dots = -1;                                                         // the card the dots show

bool s_ringing = false;  // the opening's sound goes on a little over the menu

void quiet() {
  if (!s_ringing) return;
  s_ringing = false;
  M5.Speaker.stop();
  M5.Speaker.end();  // turns the amplifier off
}

int s_volume = 6;       // of the effects, in tenths: the setting. 10 is 120 of the speaker's 255 (it works by the square)
constexpr uint32_t RATE = 32000;  // of tools/intro_sound.py
size_t each() { return (INTRO_END - INTRO) / 2 / introface::KINDS; }  // samples: the sounds are of one length

bool loud() {  // the speaker on, as loud as set
  if (!s_volume) return false;
  auto k = M5.Speaker.config();
  k.sample_rate = 48000;
  k.task_priority = 10;
  k.task_pinned_core = 0;  // the drawing is on core 1
  M5.Speaker.config(k);
  M5.Speaker.setVolume(12 * s_volume);
  return M5.Speaker.begin();
}

// The other core draws every second band of the opening
struct Helper {
  introface::Band band;
  float t;
  int kind;
  bool end;
  SemaphoreHandle_t go, done;
};
void helperTask(void* p) {
  Helper& h = *(Helper*)p;
  for (;;) {
    xSemaphoreTake(h.go, portMAX_DELAY);
    if (h.end) break;
    introface::draw(h.band, h.t, h.kind);
    xSemaphoreGive(h.done);
  }
  xSemaphoreGive(h.done);
  vTaskDelete(nullptr);
}

// The compact opens, in one of its ways, each with its sound. A touch or a button skips it
void intro(int kind, bool sound = true) {
  for (M5Canvas& b : s_band) b.deleteSprite();
  s_ringing = sound && loud();
  // Bands in the fast memory, two at a time, one by each core: a whole picture in the PSRAM came to 14 a second only
  constexpr int H = 60;
  static_assert((introface::SIZE + H - 1) / H % 2 == 0, "pairs of bands");
  M5Canvas band[2] = { M5Canvas(&M5.Display), M5Canvas(&M5.Display) };
  for (M5Canvas& b : band) {
    b.setColorDepth(16);
    b.setPsram(false);
    if (!b.createSprite(introface::SIZE, H)) { Serial.println("intro: no memory"); return; }
  }
  Helper other = { { band[1], 0, H }, 0, kind, false, xSemaphoreCreateBinary(), xSemaphoreCreateBinary() };
  if (xTaskCreatePinnedToCore(helperTask, "intro", 6144, &other, 2, nullptr, 0) != pdPASS) { Serial.println("intro: no task"); return; }
  const auto frame = [&](float t) {
    M5.Display.startWrite();
    for (int y = 0; y < introface::SIZE; y += 2 * H) {
      M5.Display.waitDMA();  // both bands are free
      other.band.top = y + H;
      other.t = t;
      xSemaphoreGive(other.go);
      introface::Band b = { band[0], y, H };
      introface::draw(b, t, kind);
      band[0].pushSprite(0, y);
      xSemaphoreTake(other.done, portMAX_DELAY);
      M5.Display.waitDMA();
      band[1].pushSprite(0, y + H);
    }
    M5.Display.waitDMA();
    M5.Display.endWrite();
  };
  frame(0);
  if (s_ringing) M5.Speaker.playRaw((const int16_t*)INTRO + kind * each(), each(), RATE);
  const uint32_t from = millis();
  uint32_t frames = 0;
  uint32_t looked = from;
  for (float t = 0; t < introface::END; t = (millis() - from) / 1000.0f, ++frames) {
    const bool look = millis() - looked >= 90;  // (reading them takes a little: not with every picture)
    if (look) { looked = millis(); M5.update(); }
    if (look && (M5.Touch.getCount() > 0 || M5.BtnA.wasPressed() || M5.BtnB.wasPressed())) {
      quiet();
      while (M5.Touch.getCount() > 0 || M5.BtnA.isPressed() || M5.BtnB.isPressed()) { delay(5); M5.update(); }
      M5.update();  // letting go is no choice in the menu
      break;
    }
    frame(t);
    delay(1);
  }
  other.end = true;
  xSemaphoreGive(other.go);
  xSemaphoreTake(other.done, portMAX_DELAY);
  delay(2);
  vSemaphoreDelete(other.go);
  vSemaphoreDelete(other.done);
  Serial.printf("intro %c: %lu frames in %lu ms, heap %u\n", 'a' + kind, (unsigned long)frames, (unsigned long)(millis() - from),
                (unsigned)ESP.getFreeHeap());
}

// By chance, but not the one of the last time
int anyIntro() {
  bootloader_random_enable();  // (no radio runs: see the tarot)
  delay(2);
  const uint32_t r = esp_random();
  bootloader_random_disable();
  Preferences p;
  p.begin("menu");
  const int was = p.getInt("intro", -1);
  const int k = was < 0 || was >= introface::KINDS ? r % introface::KINDS : (was + 1 + r % (introface::KINDS - 1)) % introface::KINDS;
  p.putInt("intro", k);
  p.end();
  return k;
}

void draw() {
  menuface::draw(s_c);
  menuface::strip(s_strip, s_cards, s_row.at, Swipe::PITCH);
  s_strip.pushSprite(&s_c, 0, menuface::STRIP_Y);
  s_c.pushSprite(0, 0);
  s_dots = (int)lroundf(s_row.at);
}
void drawRow() {
  // Bands in the fast memory, one drawn while the other goes to the screen (as in intro())
  constexpr int H = 32, CARDS = menuface::CARD_Y - menuface::CARD_H / 2;
  for (M5Canvas& b : s_band) if (!b.getBuffer()) {
    b.setColorDepth(16);
    b.setPsram(false);
    if (!b.createSprite(menuface::SIZE, H)) return;
  }
  const int mid = (int)lroundf(s_row.at);
  int k = 0;
  M5.Display.startWrite();
  for (int top = CARDS; top < CARDS + menuface::CARD_H; top += H, k ^= 1) {
    menuface::strip(s_band[k], s_cards, s_row.at, Swipe::PITCH, top);
    M5.Display.waitDMA();
    M5.Display.pushImageDMA(0, menuface::STRIP_Y + top, menuface::SIZE, H, (const lgfx::swap565_t*)s_band[k].getBuffer());
  }
  M5.Display.waitDMA();
  if (mid != s_dots) {
    s_dots = mid;
    constexpr int TOP = menuface::STRIP_H - H;
    menuface::strip(s_band[0], s_cards, s_row.at, Swipe::PITCH, TOP);
    M5.Display.pushImageDMA(0, menuface::STRIP_Y + TOP, menuface::SIZE, H, (const lgfx::swap565_t*)s_band[0].getBuffer());
    M5.Display.waitDMA();
  }
  M5.Display.endWrite();
}

// The settings screen, in the menu itself
bool s_set = false;
int s_saved = 6;
uint32_t s_changed = 0;

void save() {
  if (s_volume == s_saved) return;
  s_saved = s_volume;
  Preferences p;
  p.begin("menu");
  p.putInt("volume", s_volume);
  p.end();
}
void showSettings() {
  menuface::settings(s_c, s_volume);
  s_c.pushSprite(0, 0);
}
void ring() {  // the music box's last chord, to hear how loud it is
  constexpr uint32_t CHORD = 2.42f * RATE;
  s_changed = millis();
  if (s_ringing) M5.Speaker.stop();
  if (!s_volume) return quiet();
  s_ringing = loud();
  if (s_ringing) M5.Speaker.playRaw((const int16_t*)INTRO + each() + CHORD, each() - CHORD, RATE);
}
void setVolume(int v, bool sound = true) {
  v = std::max(0, std::min(10, v));
  if (v != s_volume) { s_volume = v; s_changed = millis(); showSettings(); }
  if (sound) ring();
}
void leaveSettings() {
  save();
  quiet();
  s_set = false;
  intro(anyIntro());
  draw();
  Serial.println("menu: back from the settings");
}

void settingsLoop() {
  static bool down = false, bar = false, back = false;
  static int x = 0, y = 0;
  const auto t = M5.Touch.getDetail();
  const bool d = M5.Touch.getCount() > 0 && t.isPressed();
  if (d) { x = t.x; y = t.y; }
  if (d && !down) { bar = menuface::onBar(x, y); back = menuface::onBack(x, y); }
  if (d && bar) setVolume(menuface::barAt(x), false);
  const bool up = !d && down;
  down = d;
  if (up && bar) ring();
  if (M5.BtnA.wasPressed()) setVolume(s_volume - 1);
  if (M5.BtnB.wasPressed()) setVolume(s_volume + 1);
  if (!d && s_volume != s_saved && millis() - s_changed > 1500) save();
  const int k = Serial.available() ? Serial.read() : 0;
  if (k == '-' || k == '+') { setVolume(s_volume + (k == '+' ? 1 : -1)); Serial.printf("settings: volume %d\n", s_volume * 10); }
  if ((up && back && menuface::onBack(x, y)) || k == 'q') leaveSettings();
}

void choose(int i) {
  quiet();
  s_row.set(i);
  draw();
  menuface::card(s_c, i, menuface::SIZE / 2, menuface::STRIP_Y + menuface::CARD_Y, true);
  s_c.pushSprite(0, 0);
  Preferences p;
  p.begin("menu");
  if (p.getInt("last", 0) != i) p.putInt("last", i);
  p.end();
  if (i == menuface::ROWS - 1) {
    s_set = true;
    showSettings();
    Serial.println("settings: + louder | - softer | q back");
    return;
  }
  app::go((app::Id)(app::VOICE + i));
}

// back: from an app
void menuSetup(bool back) {
  const esp_reset_reason_t why = esp_reset_reason();  // after a crash: the menu at once
  const bool opening = back || why == ESP_RST_POWERON || why == ESP_RST_EXT || why == ESP_RST_USB || why == ESP_RST_DEEPSLEEP;
  auto c = M5.config();
  c.serial_baudrate = 115200;
  c.internal_spk = true;  // (stays off but for the opening)
  c.internal_mic = false;
  c.internal_imu = false;
  M5.begin(c);
  if (!idle::keepClock()) Serial.println("the clock will stop at power off");
  Serial.setTxTimeoutMs(5);
  Preferences p;
  p.begin("menu");
  const int last = p.getInt("last", 0);
  s_row.cards = menuface::ROWS;
  s_row.set(last >= 0 && last < menuface::ROWS ? last : 0);
  s_volume = s_saved = std::max(0, std::min(10, (int)p.getInt("volume", 6)));
  p.end();
  if (!opening) {  // the scratch app may have crashed with its motor running: off
    const uint8_t off = 0;
    M5.Ex_I2C.begin();
    M5.Ex_I2C.writeRegister(0x64, 0x00, &off, 1, 400000);
  }
  s_c.setColorDepth(16);
  s_c.setPsram(true);
  if (!s_c.createSprite(menuface::SIZE, menuface::SIZE)) Serial.println("menu: no memory");
  s_strip.setColorDepth(16);
  s_strip.setPsram(true);
  if (!s_strip.createSprite(menuface::SIZE, menuface::STRIP_H) || !s_cards.begin()) Serial.println("menu: no memory for the cards");
  if (opening) intro(anyIntro());
  draw();
  Serial.println("menu: 1 voice | 2 vocoder | 3 scratch | 4 tarot | 5 astrology | 6 pens | 7 clock | 8 settings");
}

// A try of the Unit Mic without the USB cable: it may bring in noise. What is recorded stays in the PSRAM till the next start
uint16_t* s_take[2] = {};  // silence, a voice

void say(const char* a, const char* b) {
  s_c.fillScreen(marks::BACK);
  s_c.setTextDatum(middle_center);
  s_c.setTextColor(TFT_WHITE);
  s_c.setFont(&fonts::lgfxJapanGothicP_32);
  s_c.drawString(a, menuface::SIZE / 2, 205);
  s_c.drawString(b, menuface::SIZE / 2, 260);
  s_c.pushSprite(0, 0);
}
void unplugged() {
  quiet();
  Serial.println("mic: waiting for the cable to go (blue button: stop)");
  say("USB を外して", "ください");
  for (uint32_t gone = millis(); millis() - gone < 1500; delay(10)) {
    M5.update();
    if (Serial.isPlugged()) gone = millis();
    if (M5.BtnB.wasClicked()) { draw(); Serial.println("mic: stopped"); return; }
  }
  for (uint16_t*& x : s_take) if (!x) x = (uint16_t*)ps_malloc(unitmic::N * 2);
  say("3 秒間", "静かにして");
  delay(1500);
  bool ok = unitmic::record(11, 16000, s_take[0]);
  for (const char* n : { "3", "2", "1" }) { say("次に話します", n); delay(800); }
  say("いま", "話してください");
  ok = unitmic::record(11, 16000, s_take[1]) && ok;
  int16_t* const y = (int16_t*)ps_malloc(unitmic::N * 2);
  if (ok && y) {
    say("録った音を", "再生しています");
    float m = 0;
    for (uint32_t i = 0; i < unitmic::N; ++i) m += s_take[1][i];
    m /= unitmic::N;
    for (uint32_t i = 0; i < unitmic::N; ++i) y[i] = (int16_t)constrain((s_take[1][i] - m) * 40, -32000.0f, 32000.0f);
    s_ringing = loud();
    if (s_ringing) {
      M5.Speaker.playRaw(y, unitmic::N, 16000);
      while (M5.Speaker.isPlaying()) delay(10);
    }
    quiet();
  }
  free(y);
  say(ok ? "USB を" : "録音できません", ok ? "つないでください" : "でした");
}

void menuLoop() {
  M5.update();
  const bool waking = idle::watch();
  idle::light();
  if (s_ringing && !M5.Speaker.isPlaying()) quiet();
  if (idle::over()) { save(); quiet(); idle::off(); }
  if (waking) { delay(8); return; }
  if (s_set) { settingsLoop(); delay(8); return; }
  const auto t = M5.Touch.getDetail();
  const uint32_t now = millis();
  static bool down = false;
  static uint32_t ticked = 0, frames = 0, moving = 0;
  const bool d = M5.Touch.getCount() > 0 && t.isPressed();
  int tapped = Swipe::NOTHING;
  if (d && !down) s_row.down(t.x, t.y, now);
  else if (d) s_row.move(t.x, t.y, now);
  else if (down) tapped = s_row.up(now);
  down = d;
  if (M5.BtnA.wasPressed()) s_row.next();
  static float shown = s_row.at;
  const float sec = std::min(50u, (unsigned)(now - ticked)) / 1000.0f;
  ticked = now;
  s_row.tick(sec);
  if (s_row.at != shown) {
    if (!frames++) moving = now;
    shown = s_row.at;
    drawRow();
  } else if (frames && s_row.still()) {
    Serial.printf("menu: card %d, %lu pictures in %lu ms\n", s_row.middle() + 1, (unsigned long)frames, (unsigned long)(now - moving));
    frames = 0;
  }
  if (tapped >= 0) return choose(tapped);
  if (M5.BtnB.wasClicked()) return choose(s_row.middle());  // on letting go: the app does not find it pressed
  const int k = Serial.available() ? Serial.read() : 0;
  if (k >= '1' && k < '1' + menuface::ROWS) choose(k - '1');
  if (k >= 'a' && k < 'a' + introface::KINDS) { intro(k - 'a'); draw(); }
  if (k == '>' || k == '<') s_row.next(k == '>' ? 1 : -1);
  if (k == 'u') unplugged();
  if (k == 'o') idle::g_watch.skip();
  if (k == 'i') {  // what answers at the Grove port (nothing is written to it)
    M5.Ex_I2C.begin();
    Serial.print("grove:");
    for (int a = 8; a < 0x78; ++a) if (M5.Ex_I2C.scanID(a)) Serial.printf(" 0x%02X", a);
    Serial.println(" end");
    for (int a : { 0x64, 0x65 }) {
      uint8_t v[2] = {};
      int32_t volt = 0, temp = 0;
      if (!M5.Ex_I2C.scanID(a)) continue;
      const bool ok = M5.Ex_I2C.readRegister(a, 0xFE, v, 2, 400000) && M5.Ex_I2C.readRegister(a, 0x34, (uint8_t*)&volt, 4, 400000) &&
                      M5.Ex_I2C.readRegister(a, 0x38, (uint8_t*)&temp, 4, 400000);
      Serial.printf("grove: 0x%02X %s firmware %d, says address 0x%02X, %.2f V, %ld C\n", a, ok ? "read," : "not read,", v[0], v[1], volt / 100.0f, (long)temp);
    }
  }
  if (k == 'd' || k == 'e') unitmic::send(s_take[k - 'd']);
  if (k == 'w' || k == 'W' || k == 'y') { quiet(); unitmic::measure(k == 'y' ? 10 : 11, k == 'W' ? 20000 : 16000); }  // the Unit Mic on the white, the yellow wire
  if (k >= 'A' && k < 'A' + introface::KINDS) { intro(k - 'A', false); draw(); }
  delay(8);
}

}  // namespace

void app::go(Id id) {
  s_order = { MAGIC, id };
  Serial.flush();
  esp_restart();
}

void setup() {
  const bool ordered = esp_reset_reason() == ESP_RST_SW && s_order.magic == MAGIC && s_order.id < app::COUNT;
  if (ordered) s_app = (app::Id)s_order.id;
  s_order.magic = 0;
  switch (s_app) {
    case app::VOICE: voiceapp::setup(); break;
    case app::VOCODER: vocoderapp::setup(); break;
    case app::SCRATCH: scratch::setup(); break;
    case app::TAROT: tarotapp::setup(); break;
    case app::ASTRO: astroapp::setup(); break;
    case app::PEN: penapp::setup(); break;
    case app::CLOCK: clockapp::setup(); break;
    default: menuSetup(ordered);
  }
}

void loop() {
  switch (s_app) {
    case app::VOICE:
    case app::VOCODER:
    case app::CLOCK:
    case app::ASTRO: vTaskDelete(nullptr); break;  // they have tasks of their own
    case app::SCRATCH: scratch::loop(); break;
    case app::TAROT: tarotapp::loop(); break;
    case app::PEN: penapp::loop(); break;
    default: menuLoop();
  }
}
