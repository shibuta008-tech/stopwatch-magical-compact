// The vocoder: hold a chord of the circle of fifths and speak; the chord says it. ♥: the chord goes on by itself, ★: back.
//
// Tasks as in the voice changer (../voice/voice_app.cpp), and the same sound port with this chain in it.
#include <M5Unified.h>
#include <Preferences.h>

#include "../app.h"
#include "../idle.h"
#include "../voice/audio.h"
#include "../voice/codec.h"
#include "robot.h"
#include "vocoder_face.h"

namespace {

constexpr uint32_t FRAME_MS = 40, STAT_MS = 2000, SAVE_MS = 2000;
constexpr int TOUCH_UP = -10;  // a finger lands lower than it aims (as in the astrology)

M5Canvas s_c(&M5.Display);
Preferences s_nvs;
robot::Robot s_robot;
circle::Keys s_keys;
vocoderface::State s_face;
bool s_settings = false, s_log = false, s_dirty = false;
uint32_t s_changedAt = 0;
idle::Talk s_talk;

void AUDIO_HOT chain(const float* mic, const float* sent, float* out, float volume) { s_robot.run(mic, sent, out, volume); }

void apply() {
  const float v = s_face.volume / 10.0f;
  audio::volume = 4 * v * v;
  s_robot.less = s_face.mic * s_face.mic / 1e4f;
  s_robot.lowpass = s_face.lowpass / 100.0f;
  s_robot.chord(circle::chord(s_keys.sounding));
}
void changed() {
  apply();
  s_dirty = true;
  s_changedAt = millis();
}
void store() {
  s_dirty = false;
  s_nvs.putInt("volume", s_face.volume);
  s_nvs.putInt("lpf", s_face.lowpass);
  s_nvs.putInt("mic", s_face.mic);
}
// Writing to the flash stops the sound for a moment: only while nothing sounds
void save(uint32_t now) {
  if (s_dirty && now - s_changedAt >= SAVE_MS && (s_keys.sounding < 0 || !s_robot.open())) store();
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
void hold() {
  s_keys.setHold(!s_keys.hold);
  apply();
}
void pick(int h) {
  if (h == vocoderface::CLOSE) s_settings = false;
}
void setVolume(int v) {
  v = v < 0 ? 0 : v > 10 ? 10 : v;
  if (v == s_face.volume) return;
  s_face.volume = v;
  changed();
}

void setLowpass(int v) {
  v = v < 0 ? 0 : v > 100 ? 100 : v;
  if (v == s_face.lowpass) return;
  s_face.lowpass = v;
  changed();
}

void setMic(int v) {
  v = v < vocoderface::MIC_MIN ? (int)vocoderface::MIC_MIN : v > 100 ? 100 : v;
  if (v == s_face.mic) return;
  s_face.mic = v;
  changed();
}

void hands() {
  static bool down = false;
  static int from = 0, lx = 0, ly = 0;  // from: what it was set down on
  const auto t = M5.Touch.getDetail();
  const bool d = M5.Touch.getCount() > 0 && t.isPressed();
  if (d) { lx = t.x; ly = t.y + TOUCH_UP; }
  if (s_settings) {
    if (d && !down) from = vocoderface::hit(lx, ly);
    if (d && from == vocoderface::VOLUME) setVolume(vocoderface::tenths(lx));
    if (d && from == vocoderface::MIC) setMic(vocoderface::percent(lx));
    if (d && from == vocoderface::LOWPASS) setLowpass(vocoderface::percent(lx));
    if (!d && down && from == vocoderface::hit(lx, ly)) pick(from);
  } else {
    if (d && !down) {
      from = circle::at(lx, ly) == circle::BUTTON ? (int)circle::BUTTON : 0;
      s_keys.down(lx, ly);
    } else if (d) s_keys.move(lx, ly);
    else if (down) {
      s_keys.up();
      if (from == circle::BUTTON && circle::at(lx, ly) == circle::BUTTON) s_settings = true;
      from = vocoderface::NOTHING;
    }
    if (d || down) apply();
  }
  down = d;
  if (M5.BtnB.wasPressed()) hold();
  if (M5.BtnA.wasClicked()) {  // on letting go: the menu does not find it pressed
    if (s_settings) s_settings = false;
    else leave();
  }
}

void frame() {
  static vocoderface::State last;
  static int shown = -1;  // 0 the circle, 1 the settings
  s_face.sounding = s_keys.sounding;
  s_face.hold = s_keys.hold;
  s_face.level = s_robot.level();
  s_face.getReady = s_robot.ear.learning();
  const auto step = [](float l) { return (int)(9 * sqrtf(l > 1 ? 1 : l)); };
  if (s_settings) {
    if (shown == 1 && last.volume == s_face.volume && last.lowpass == s_face.lowpass && last.mic == s_face.mic) return;
    vocoderface::settings(s_c, s_face);
  } else {
    const bool rest = last.hold == s_face.hold && last.getReady == s_face.getReady && last.error == s_face.error && step(last.level) == step(s_face.level);
    if (shown == 0 && rest && last.sounding == s_face.sounding) return;
    if (shown != 0) vocoderface::draw(s_c, s_face);
    else {  // only what is different: the whole circle takes long
      if (last.sounding != s_face.sounding)
        for (int s : { last.sounding, s_face.sounding }) if (s >= 0) vocoderface::sector(s_c, s, s == s_face.sounding);
      vocoderface::middle(s_c, s_face);
    }
  }
  shown = s_settings;
  last = s_face;
  s_c.pushSprite(0, 0);
}

void stat() {
  const audio::Stats a = audio::takeStats();
  Serial.printf("blocks=%lu under=%lu over=%lu work=%.0f/%.0fus of %.0f | mic=%.4f voice=%.3f open=%d out=%.3f echo=%.1fdB | chord=%s hold=%d volume=%d lowpass=%d gain=%d%% | heap=%u stack=%u\n",
                (unsigned long)a.blocks, (unsigned long)a.underruns, (unsigned long)a.overruns, a.avgUs, a.maxUs, 1e6f * audio::BLOCK / audio::RATE,
                a.in, s_robot.level(), (int)s_robot.open(), a.out, s_robot.ear.reduction(), s_keys.sounding < 0 ? "-" : circle::name(s_keys.sounding),
                (int)s_keys.hold, s_face.volume, s_face.lowpass, s_face.mic, (unsigned)ESP.getFreeHeap(), (unsigned)a.stack);
}

void command(const char* s) {
  int a = 0;
  float f = 0;
  if (!strcmp(s, "stat")) stat();
  else if (!strcmp(s, "menu")) leave();
  else if (!strcmp(s, "idle")) idle::g_watch.skip();
  else if (!strcmp(s, "hold")) hold();
  else if (!strcmp(s, "set")) s_settings = !s_settings;
  else if (sscanf(s, "log %d", &a) == 1) s_log = a;
  else if (sscanf(s, "chord %d", &a) == 1) { s_keys.sounding = a < 0 || a >= circle::CHORDS ? (int)circle::NONE : a; apply(); }
  else if (sscanf(s, "vol %d", &a) == 1) setVolume(a);
  else if (sscanf(s, "low %d", &a) == 1) setLowpass(a);
  else if (sscanf(s, "mic %d", &a) == 1) setMic(a);
  else if (sscanf(s, "gain %f", &f) == 1) s_robot.gain = f;
  else if (sscanf(s, "gate %f", &f) == 1) s_robot.gate = f;
  else if (sscanf(s, "wary %f", &f) == 1) s_robot.wary = f;
  else if (sscanf(s, "lift %f", &f) == 1) s_robot.lift = f;
  else if (sscanf(s, "noise %f", &f) == 1) s_robot.noise = f;
  else if (sscanf(s, "detune %f", &f) == 1) s_robot.detune = f;
  else if (sscanf(s, "hz %f", &f) == 1) audio::testHz = f;
  else if (sscanf(s, "aec %d", &a) == 1) s_robot.ear.echoOff = !a;
  else Serial.println("commands: stat | menu | idle | set | hold | log 0/1 | chord 0..23, -1 | vol 0..10 | low 0..100 | mic 10..100 | gain x | gate x | wary x | lift dB | noise x | detune x | hz n | aec 0/1");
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
    if (!idle::watch(s_talk.step(now, s_robot.level() / s_robot.less))) hands();  // stays on while somebody speaks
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

void vocoderapp::setup() {
  auto c = M5.config();
  c.serial_baudrate = 115200;
  c.internal_spk = false;  // the port is driven here, both ways at once
  c.internal_mic = false;
  c.internal_imu = false;
  M5.begin(c);
  Serial.setTxTimeoutMs(5);
  if (M5.getBoard() != m5::board_t::board_M5StopWatch) return;
  s_nvs.begin("swvocoder");
  const auto within = [](int v, int top) { return v < 0 ? 0 : v > top ? top : v; };
  s_face.volume = within(s_nvs.getInt("volume", 5), 10);
  s_face.lowpass = within(s_nvs.getInt("lpf", s_face.lowpass), 100);
  setMic(s_nvs.getInt("mic", 100));
  s_dirty = false;
  s_robot.begin(audio::RATE);
  audio::instead = chain;
  apply();
  s_c.setColorDepth(16);
  s_c.setPsram(true);
  if (!s_c.createSprite(vocoderface::SIZE, vocoderface::SIZE)) Serial.println("screen: no memory");
  if (!audio::begin()) s_face.error = "音声エラー";
  Serial.println("vocoder: ready (any word lists the commands)");
  xTaskCreatePinnedToCore(screen, "screen", 8192, nullptr, 2, nullptr, 0);
}
