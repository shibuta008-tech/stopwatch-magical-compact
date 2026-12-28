// The voice changer: speak, and draw a finger sideways to make the voice higher or lower.
//
// Tasks:  audio  (core 1, prio 20): full-duplex I2S, 64 frames at a time (audio.cpp)
//         screen (core 0, prio 2):  touch, buttons, drawing, the converter's I2C, saving, serial commands (here)
#include <M5Unified.h>
#include <Preferences.h>

#include "../app.h"
#include "../idle.h"
#include "audio.h"
#include "codec.h"
#include "face.h"
#include "knob.h"

namespace {

constexpr uint32_t FRAME_MS = 40, STAT_MS = 2000, SAVE_MS = 2000, VOLUME_LIT_MS = 1500;
constexpr int VOLUME_STEP = 5;

M5Canvas s_c(&M5.Display);
Preferences s_nvs;  // a name of its own: what other firmware saved stays
Knob s_knob;
face::State s_face;
int s_volume = 40;  // %
bool s_log = true, s_dirty = false;
uint32_t s_changedAt = 0, s_volumeAt = 0;
idle::Talk s_talk;

void apply() {
  audio::shift = s_knob.value();
  const float v = s_volume / 100.0f;
  audio::volume = 2 * v * v;  // by ear; 100 %: twice what the microphone heard
}
void changed() {
  apply();
  s_dirty = true;
  s_changedAt = millis();
}
void setVolume(int v) {
  s_volume = v < 0 ? 0 : v > 100 ? 100 : v;
  s_volumeAt = millis();
  s_face.volume = s_volume;
  s_face.volumeLit = true;
  changed();
}

void store() {
  s_dirty = false;
  s_nvs.putFloat("shift", s_knob.value());
  s_nvs.putInt("volume", s_volume);
}
// Writing to the flash stops the sound for a moment: only while nobody speaks
void save(uint32_t now) {
  if (s_dirty && now - s_changedAt >= SAVE_MS && !audio::voice.open()) store();
}
void silence() {
  audio::volume = 0;
  delay(60);
  codec::amplifier(false);
  if (s_dirty) store();
}
void leave() {
  silence();
  app::go(app::MENU);
}

void hands(uint32_t now) {
  static bool down = false, back = false;  // back: it was set down on the button there
  static int lx = 0, ly = 0;
  static Finger finger;
  const auto t = M5.Touch.getDetail();
  const bool d = M5.Touch.getCount() > 0 && t.isPressed();
  if (d) { lx = t.x; ly = t.y; }
  if (!d && down && back && face::onBack(lx, ly)) leave();
  if (d && !down) {
    back = face::onBack(lx, ly);
    finger.down(t.x, t.y);
  } else if (d && !back && finger.move(s_knob, t.x, t.y)) changed();
  else if (!d) finger.up();
  down = d;

  static uint32_t again[2] = {};
  m5::Button_Class* const b[2] = { &M5.BtnA, &M5.BtnB };  // yellow: softer, blue: louder; held: goes on
  for (int i = 0; i < 2; ++i) {
    if (b[i]->wasPressed()) again[i] = now + 400;
    else if (b[i]->isPressed() && (int32_t)(now - again[i]) >= 0) again[i] = now + 120;
    else continue;
    setVolume(s_volume + (i ? VOLUME_STEP : -VOLUME_STEP));
  }
  if (now - s_volumeAt > VOLUME_LIT_MS) s_face.volumeLit = false;
}

void frame() {
  static face::State last;
  static bool first = true;
  s_face.shift = s_knob.value();
  s_face.level = audio::voice.open() ? audio::voice.level() : 0;
  s_face.getReady = audio::voice.ear.learning();
  const auto step = [](float l) { return (int)(24 * sqrtf(l > 1 ? 1 : l)); };
  if (!first && last.shift == s_face.shift && step(last.level) == step(s_face.level) && last.getReady == s_face.getReady &&
      last.volume == s_face.volume && last.volumeLit == s_face.volumeLit && last.error == s_face.error) return;
  first = false;
  last = s_face;
  face::draw(s_c, s_face);
  s_c.pushSprite(0, 0);
}

void stat() {
  const audio::Stats a = audio::takeStats();
  Serial.printf("room=%.3f quiet for %lu s | ", s_talk.room, (unsigned long)((millis() - idle::g_watch.use) / 1000));
  Serial.printf("blocks=%lu under=%lu over=%lu work=%.0f/%.0fus of %.0f | mic=%.4f voice=%.3f open=%d out=%.3f echo=%.1fdB sung=%.1f | shift=%+.1f volume=%d\n",
                (unsigned long)a.blocks, (unsigned long)a.underruns, (unsigned long)a.overruns, a.avgUs, a.maxUs, 1e6f * audio::BLOCK / audio::RATE,
                a.in, audio::voice.level(), (int)audio::voice.open(), a.out, audio::voice.ear.reduction(), audio::voice.sung(), s_knob.value(), s_volume);
}

void hex(const uint16_t* px, int n, bool swap) {
  static const char DIG[] = "0123456789abcdef";
  char b[128];
  int k = 0;
  for (int i = 0; i < n; ++i) {
    const uint16_t c = swap ? __builtin_bswap16(px[i]) : px[i];
    for (int j = 12; j >= 0; j -= 4) b[k++] = DIG[(c >> j) & 15];
    if (k == (int)sizeof(b) || i == n - 1) {
      for (int w = 0; w < 200 && Serial.availableForWrite() < k; ++w) delay(1);
      Serial.write((const uint8_t*)b, k);
      k = 0;
    }
  }
  Serial.println();
}

void command(const char* s) {
  int a = 0;
  unsigned r = 0, v = 0;
  float f = 0;
  if (!strcmp(s, "stat")) stat();
  else if (!strcmp(s, "menu")) leave();
  else if (!strcmp(s, "idle")) idle::g_watch.skip();
  else if (sscanf(s, "log %d", &a) == 1) s_log = a;
  else if (sscanf(s, "shift %f", &f) == 1) { s_knob.set(f); changed(); }
  else if (sscanf(s, "vol %d", &a) == 1) setVolume(a);
  else if (sscanf(s, "gain %f", &f) == 1) audio::voice.gain = f;
  else if (sscanf(s, "gate %f", &f) == 1) audio::voice.gate = f;
  else if (sscanf(s, "softer %f", &f) == 1) audio::voice.softer = f;
  else if (sscanf(s, "lift %f", &f) == 1) audio::voice.lift = f;
  else if (sscanf(s, "bright %f", &f) == 1) audio::voice.bright = f;
  else if (sscanf(s, "hz %f", &f) == 1) audio::testHz = f;
  else if (sscanf(s, "probe %f", &f) == 1) audio::probe(f);
  else if (sscanf(s, "aec %d", &a) == 1) audio::voice.ear.echoOff = !a;
  else if (!strcmp(s, "learn")) audio::voice.ear.learn();
  else if (sscanf(s, "cw %x %x", &r, &v) == 2) Serial.printf("codec write %s\n", codec::write((uint8_t)r, (uint8_t)v) ? "ok" : "not taken");
  else if (sscanf(s, "cr %x", &r) == 1) Serial.printf("codec %02x = %02x\n", r, codec::read((uint8_t)r));
  else if (!strcmp(s, "shot")) {
    const uint16_t* px = (const uint16_t*)s_c.getBuffer();
    if (px) for (int y = 0; y < face::SIZE; ++y) hex(px + y * face::SIZE, face::SIZE, true);  // the panel's byte order
    Serial.println("SHOT END");
  } else if (!strcmp(s, "echo")) {  // 1.5 s of the microphone and of what was sent to the speaker
    constexpr int N = 65536;
    int16_t* x = (int16_t*)heap_caps_malloc(N * 4, MALLOC_CAP_SPIRAM);
    if (x && audio::capture(x, N)) for (int i = 0; i < N; i += 128) hex((const uint16_t*)x + i * 2, 256, false);
    Serial.println("CAP END");
    heap_caps_free(x);
  } else Serial.println("commands: stat | menu | idle | log 0/1 | shift -12..12 | vol % | gain x | gate x | softer dB | lift dB | bright dB | hz n | probe level | aec 0/1 | learn | echo | shot | cr reg | cw reg val");
}

void readSerial() {
  static char line[64];
  static int n = 0;
  while (Serial.available()) {
    const int c = Serial.read();
    if (c == '\n' || c == '\r') {
      line[n] = 0;
      if (n) command(line);
      n = 0;
    } else if (n < (int)sizeof(line) - 1) {
      line[n++] = (char)c;
    }
  }
}

void screen(void*) {
  uint32_t frameAt = 0, statAt = 0;
  delay(50);  // the clocks run
  if (!s_face.error) {
    if (codec::begin()) audio::mute = false;
    else s_face.error = "音声エラー";
  }
  for (;;) {
    const uint32_t now = millis();
    M5.update();
    if (!idle::watch(s_talk.step(now, audio::voice.level()))) hands(now);  // stays on while somebody speaks
    idle::light();
    if (idle::over()) { silence(); idle::off(); }
    save(now);
    readSerial();
    if (now - frameAt >= FRAME_MS) { frameAt = now; frame(); }
    if (s_log && now - statAt >= STAT_MS) { statAt = now; stat(); }
    vTaskDelay(pdMS_TO_TICKS(8));
  }
}

}  // namespace

void voiceapp::setup() {
  auto c = M5.config();
  c.serial_baudrate = 115200;
  c.internal_spk = false;  // the port is driven here, both ways at once
  c.internal_mic = false;
  c.internal_imu = false;
  M5.begin(c);
  Serial.setTxTimeoutMs(5);  // a computer that does not listen does not hold up the screen
  Serial.printf("\nstopwatch_voice: board=%d (%s)\n", (int)M5.getBoard(), M5.getBoard() == m5::board_t::board_M5StopWatch ? "StopWatch" : "NOT a StopWatch");
  if (M5.getBoard() != m5::board_t::board_M5StopWatch) return;  // its pins mean something else elsewhere
  s_nvs.begin("swvoice");
  s_knob.set(s_nvs.getFloat("shift", -5));
  s_face.volume = s_volume = s_nvs.getInt("volume", s_volume);
  apply();
  s_c.setColorDepth(16);
  s_c.setPsram(true);
  if (!s_c.createSprite(face::SIZE, face::SIZE)) Serial.println("screen: no memory");
  if (!audio::begin()) s_face.error = "音声エラー";
  xTaskCreatePinnedToCore(screen, "screen", 8192, nullptr, 2, nullptr, 0);
}

