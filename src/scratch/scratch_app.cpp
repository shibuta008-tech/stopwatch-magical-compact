// DJ scratch: hold the yellow button to record, press the blue one to play or stop, turn the record with a finger.
// The label leads back to the menu. A motor at the Grove port, if there is one, is the record (platter.h).
//
// Tasks:  audio   (core 1, prio 5):  the record -> M5.Speaker (prio 10)
//         control (core 0, prio 4):  buttons, touch, recording
//         loop    (core 1, prio 1):  the screen
#include <M5Unified.h>

#include "../app.h"
#include "../idle.h"
#include "disc_face.h"
#include "platter.h"
#include "player.h"
#include "trim.h"

namespace {

constexpr uint32_t MOST = disc::IN_RATE * 10;  // samples of a recording
constexpr size_t CHUNK = 512, BLOCK = 512;
constexpr uint8_t VOLUME = 176;                // of 255: as it was set on this device
constexpr uint32_t HEAD_CUT = disc::IN_RATE * 150 / 1000;  // the microphone's start and the button's click
constexpr uint32_t TAIL_CUT = disc::IN_RATE * 120 / 1000;  // the button let go

disc::Player s_player;
int16_t* s_buf[2] = {};  // the recording played, and the one being made
int s_now = 0;
uint8_t s_peaks[discface::RING] = {};
const char* volatile s_error = nullptr;

volatile bool s_playing = false, s_touching = false, s_has = false;
volatile bool s_motor = false;               // a motor is the record
portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
float s_turn = 0, s_turned = 0;              // the sound's speed by the disc: now, and summed over time since the last block (s)
uint32_t s_turnUs = 0;
float s_turnedFor = 0;
volatile float s_touch = 0;                  // samples since the finger was set down
volatile float s_head = 0, s_where = 0;
volatile bool s_pause = false, s_paused = false;
volatile bool s_off = false;                 // all is quiet: the screen's task turns the device off
volatile bool s_recording = false, s_going = false;
volatile uint32_t s_queued = 0, s_done = 0;  // samples given to the microphone, and written by it
volatile uint32_t s_blocks = 0, s_under = 0;

// The disc's speed is measured more often than sound is made: every bit of it counts, so that sound and disc stay together
void addTurn(uint32_t us) {
  const float dt = constrain((int32_t)(us - s_turnUs) / 1e6f, 0.0f, 0.05f);
  s_turned += s_turn * dt;
  s_turnedFor += dt;
  s_turnUs = us;
}
void setTurn(float speed) {
  portENTER_CRITICAL(&s_mux);
  addTurn(micros());
  s_turn = speed;
  portEXIT_CRITICAL(&s_mux);
}
float takeTurn() {
  portENTER_CRITICAL(&s_mux);
  addTurn(micros());
  const float v = s_turnedFor > 0 ? s_turned / s_turnedFor : s_turn;
  s_turned = s_turnedFor = 0;
  portEXIT_CRITICAL(&s_mux);
  return v;
}

void audioTask(void*) {
  static int16_t out[3][BLOCK];
  int k = 0;
  for (;;) {
    if (s_pause) {
      s_paused = true;
      while (s_pause) vTaskDelay(2);
      s_paused = false;
    }
    const float turn = takeTurn();
    s_player.run(out[k], BLOCK, s_playing, s_touching, s_touch, s_motor ? &turn : nullptr);
    s_head = s_player.head();
    s_where = s_player.where();
    if (s_has && !M5.Speaker.isPlaying(0)) s_under = s_under + 1;
    while (!M5.Speaker.playRaw(out[k], BLOCK, disc::OUT_RATE, false, 1, 0) && !s_pause) vTaskDelay(1);
    s_blocks = s_blocks + 1;
    k = (k + 1) % 3;
  }
}

void buzz(uint8_t level, uint32_t ms) {
  M5.Power.setVibration(level);
  delay(ms);
  M5.Power.setVibration(0);
}

// The microphone's task calls this with every chunk done: the next one is queued here, whatever else is busy
void onChunk(void*, void* data, size_t length) {
  int16_t* const rec = s_buf[1 - s_now];
  s_done = (uint32_t)((int16_t*)data - rec) + length;
  if (s_going && s_queued + CHUNK <= MOST && M5.Mic.record(rec + s_queued, CHUNK)) s_queued = s_queued + CHUNK;
}

void makePeaks(const int16_t* x, uint32_t from, uint32_t to) {
  int top = 1, m[discface::RING] = {};
  for (int k = 0; k < discface::RING; ++k) {
    const uint32_t len = to - from;
    for (uint32_t i = from + (uint64_t)len * k / discface::RING; i < from + (uint64_t)len * (k + 1) / discface::RING; ++i)
      m[k] = std::max(m[k], abs((int)x[i]));
    top = std::max(top, m[k]);
  }
  for (int k = 0; k < discface::RING; ++k) s_peaks[k] = (uint8_t)(m[k] * 255 / top);
}

// held(): the button is still down
template <class F> void record(F held) {
  platter::stop();  // quiet for the microphone
  setTurn(0);
  s_pause = true;
  while (!s_paused) delay(1);
  M5.Speaker.stop();
  M5.Speaker.end();
  s_playing = false;
  s_touching = false;
  s_done = 0;
  s_recording = true;
  buzz(160, 40);  // over before the microphone listens
  int16_t* const rec = s_buf[1 - s_now];
  const bool mic = M5.Mic.begin();
  uint32_t end = 0;
  bool letGo = false;
  if (mic) {
    s_queued = 2 * CHUNK;
    s_going = true;
    M5.Mic.record(rec, CHUNK, disc::IN_RATE);
    M5.Mic.record(rec + CHUNK, CHUNK, disc::IN_RATE);
    while (M5.Mic.isRecording()) {
      if (!held()) { letGo = true; break; }
      delay(5);
    }
    end = s_done;
    s_going = false;
    while (M5.Mic.isRecording()) delay(1);
    if (letGo) end = end > TAIL_CUT ? end - TAIL_CUT : 0;
    else end = s_done;
  } else {
    s_error = "マイクエラー";
  }
  M5.Mic.end();
  M5.Speaker.begin();
  M5.Speaker.setVolume(VOLUME);

  uint32_t from = HEAD_CUT, to = end;
  if (to >= from + disc::IN_RATE / 10) {  // shorter: the recording before stays
    trim::declick(rec, from, to);
    trim::findSound(rec, from, to, from, to);  // (finds nothing long enough: all of it)
    s_now = 1 - s_now;
    makePeaks(rec, from, to);
    s_player.load(rec, from, to);
    s_head = 0;
    s_where = 0;
    s_has = true;
  }
  Serial.printf("scratch: recorded %lu samples, loop %lu-%lu\n", (unsigned long)s_done, (unsigned long)from, (unsigned long)to);
  s_recording = false;
  buzz(160, 40);
  s_pause = false;
}

void silence() {
  platter::stop();
  s_pause = true;
  while (!s_paused) delay(1);
  M5.Speaker.stop();
  M5.Speaker.end();
}
void leave() {
  silence();
  app::go(app::MENU);
}

void stat() {
  Serial.printf("scratch: motor=%d turn=%.2f\n", (int)s_motor, s_turn);
  Serial.printf("scratch: blk=%lu under=%lu has=%d playing=%d touching=%d head=%.0f where=%.2f heap=%u least=%u\n", (unsigned long)s_blocks,
                (unsigned long)s_under, (int)s_has, (int)s_playing, (int)s_touching, (float)s_head, (float)s_where,
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
  s_blocks = 0;
  s_under = 0;
}

void controlTask(void*) {
  bool was = false, scratching = false, label = false, had = false;
  float x0 = 0, y0 = 0, far = 0, last = 0, turned = 0;
  uint32_t at = 0;
  for (;;) {
    M5.update();
    // Playing, it stays on. A hand on the motor's disc counts as a touch
    const bool waking = idle::watch(s_playing, s_motor && (s_playing ? platter::g_ttHand : fabsf(s_turn) > 0.1f));
    if (idle::over()) {
      silence();
      s_off = true;
      vTaskDelete(nullptr);
    }
    if (!waking && M5.BtnA.wasPressed()) {
      record([] { M5.update(); return M5.BtnA.isPressed(); });
      was = scratching = false;
      continue;
    }
    if (!waking && M5.BtnB.wasPressed() && s_has) s_playing = !s_playing;

    const auto t = M5.Touch.getDetail();
    const bool now = !waking && M5.Touch.getCount() > 0 && t.isPressed();
    const float dx = t.x - discface::M, dy = t.y - discface::M;
    if (now && !was) {
      at = millis();
      x0 = t.x; y0 = t.y; far = 0;
      label = discface::onLabel(t.x, t.y);
      had = false;
      turned = 0;
      s_touch = 0;
      scratching = !label && s_has;
    }
    if (now) {
      far = fmaxf(far, hypotf(t.x - x0, t.y - y0));
      if (hypotf(dx, dy) >= 12) {  // nearer the middle the direction means nothing
        const float a = atan2f(dy, dx);
        if (had) turned += remainderf(a - last, 2 * (float)M_PI);  // clockwise is forwards
        last = a;
        had = true;
      } else had = false;
      s_touch = turned / (2 * (float)M_PI) * disc::SAMPLES_PER_REV;
    } else if (was && label && far <= 20 && millis() - at < 800) {
      leave();
    }
    s_touching = now && scratching;
    was = now;

    float turn = 0;
    platter::g_playing = s_playing;
    s_motor = platter::run(s_touching, turn);
    setTurn(turn);
    if (!platter::g_playing) s_playing = false;  // it ran away

    switch (Serial.available() ? Serial.read() : 0) {  // tests from the computer
      case 'm': leave(); break;
      case 's': stat(); break;
      case 'p': if (s_has) s_playing = !s_playing; stat(); break;
      case 'o': idle::g_watch.skip(); break;
      case 'l': platter::g_log = !platter::g_log; break;
      case 'r': { const uint32_t t0 = millis(); record([t0] { return millis() - t0 < 2000; }); break; }
      default: break;
    }
    delay(4);
  }
}

}  // namespace

void scratch::setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  cfg.internal_imu = false;
  M5.begin(cfg);
  Serial.setTxTimeoutMs(5);
  M5.Display.setBrightness(200);
  for (int16_t*& b : s_buf) b = (int16_t*)heap_caps_malloc(MOST * sizeof(int16_t), MALLOC_CAP_SPIRAM);
  if (!s_buf[0] || !s_buf[1]) { s_error = "メモリーエラー"; return; }

  M5.Mic.end();
  auto mic = M5.Mic.config();
  mic.dma_buf_len = 256;
  mic.dma_buf_count = 8;
  mic.task_priority = 10;
  mic.task_pinned_core = 1;
  M5.Mic.config(mic);
  M5.Mic.setBufferReleaseCallback(nullptr, onChunk);
  auto spk = M5.Speaker.config();
  spk.sample_rate = disc::OUT_RATE;
  spk.dma_buf_len = 512;
  spk.dma_buf_count = 8;
  spk.task_priority = 10;
  spk.task_pinned_core = 1;
  M5.Speaker.config(spk);
  M5.Speaker.begin();
  M5.Speaker.setVolume(VOLUME);
  platter::load();
  xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 5, nullptr, 1);
  xTaskCreatePinnedToCore(controlTask, "ctrl", 8192, nullptr, 4, nullptr, 0);
  Serial.println("scratch: r record 2 s | p play | s stat | l motor log | m menu");
}

void scratch::loop() {
  static uint32_t at = 0;
  if (s_off) idle::off();
  idle::light();
  const uint32_t now = millis();
  if (now - at >= 33) {
    at = now;
    discface::State s;
    s.has = s_has;
    s.playing = s_playing;
    s.touching = s_touching;
    s.where = s_where;
    s.recording = s_recording ? s_done / (float)disc::IN_RATE : -1;
    s.most = MOST / (float)disc::IN_RATE;
    s.peaks = s_peaks;
    s.error = s_error;
    M5.Display.startWrite();  // (the panel keeps a picture of its own: no flicker)
    discface::draw(M5.Display, s);
    M5.Display.endWrite();
  }
  delay(1);
}
