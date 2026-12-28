#include "audio.h"

#include <Arduino.h>
#include <driver/i2s_std.h>
#include <esp_cpu.h>

#include <atomic>

#include "codec.h"

namespace audio {

changer::Changer voice;
void (*instead)(const float*, const float*, float*, float) = nullptr;
volatile float shift = 0, volume = 0, testHz = 0;
volatile bool mute = true;

namespace {

i2s_chan_handle_t s_tx = nullptr, s_rx = nullptr;
std::atomic<uint32_t> s_under{ 0 }, s_over{ 0 }, s_blocks{ 0 }, s_cycSum{ 0 }, s_cycMax{ 0 };
volatile float s_in = 0, s_out = 0;
int16_t* volatile s_cap = nullptr;
volatile int s_capLeft = 0, s_probeLeft = 0;
volatile float s_probe = 0;
TaskHandle_t s_task = nullptr;

bool IRAM_ATTR onUnder(i2s_chan_handle_t, i2s_event_data_t*, void*) { ++s_under; return false; }
bool IRAM_ATTR onOver(i2s_chan_handle_t, i2s_event_data_t*, void*) { ++s_over; return false; }

bool open() {
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  cc.dma_desc_num = DMA_BLOCKS;
  cc.dma_frame_num = BLOCK;
  cc.auto_clear = true;  // late = silence, not the last block again
  if (i2s_new_channel(&cc, &s_tx, &s_rx) != ESP_OK) return false;
  i2s_std_config_t sc = {};
  sc.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG((uint32_t)RATE);
  sc.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  sc.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  sc.gpio_cfg.mclk = (gpio_num_t)codec::PIN_MCK;
  sc.gpio_cfg.bclk = (gpio_num_t)codec::PIN_BCK;
  sc.gpio_cfg.ws = (gpio_num_t)codec::PIN_WS;
  sc.gpio_cfg.dout = (gpio_num_t)codec::PIN_DOUT;
  sc.gpio_cfg.din = (gpio_num_t)codec::PIN_DIN;
  // the same configuration for both: the port runs full duplex on one clock
  bool ok = i2s_channel_init_std_mode(s_tx, &sc) == ESP_OK && i2s_channel_init_std_mode(s_rx, &sc) == ESP_OK;
  i2s_event_callbacks_t tcb = {}, rcb = {};
  tcb.on_send_q_ovf = onUnder;
  rcb.on_recv_q_ovf = onOver;
  ok = ok && i2s_channel_register_event_callback(s_tx, &tcb, nullptr) == ESP_OK &&
       i2s_channel_register_event_callback(s_rx, &rcb, nullptr) == ESP_OK;
  return ok && i2s_channel_enable(s_tx) == ESP_OK && i2s_channel_enable(s_rx) == ESP_OK;
}

void AUDIO_HOT process(const int16_t* in, int16_t* out) {
  static float mic[BLOCK], sent[BLOCK] = {}, y[BLOCK];
  float pi = 0, po = 0;
  for (int i = 0; i < BLOCK; ++i) {
    mic[i] = in[2 * i] * (1.0f / 32768);
    if (fabsf(mic[i]) > pi) pi = fabsf(mic[i]);
  }
  if (testHz > 0) {
    static float ph = 0;
    for (int i = 0; i < BLOCK; ++i) {
      ph += testHz / RATE;
      if (ph >= 1) ph -= 1;
      mic[i] += (0.4f * (1 - ph) * (1 - ph) - 0.13f) / voice.gain;
    }
  }
  if (mute) {
    memset(y, 0, sizeof(y));
  } else if (instead) {
    instead(mic, sent, y, volume);
  } else {
    voice.run(mic, sent, y, shift, volume);
  }
  if (s_probeLeft > 0) {
    s_probeLeft = s_probeLeft - 1;
    static uint32_t r = 1;
    static float a = 0, b = 0, c = 0;
    for (float& v : y) {  // about 400 .. 3000 Hz
      r = r * 1664525u + 1013904223u;
      a += ((int32_t)r / 2147483648.0f - a) * 0.35f;
      b += (a - b) * 0.055f;
      c = 1.6f * (a - b);
      v = s_probe * fmaxf(-1.0f, fminf(1.0f, c));
    }
  }
  for (int i = 0; i < BLOCK; ++i) {
    if (fabsf(y[i]) > po) po = fabsf(y[i]);
    out[2 * i] = out[2 * i + 1] = (int16_t)(y[i] * 32600.0f);
    sent[i] = y[i];
  }
  if (pi > s_in) s_in = pi;
  if (po > s_out) s_out = po;
}

void AUDIO_HOT task(void*) {
  alignas(4) static int16_t in[BLOCK * 2], out[BLOCK * 2] = {};
  for (;;) {
    size_t got = 0, put = 0;
    if (i2s_channel_read(s_rx, in, sizeof(in), &got, 100) != ESP_OK) {
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }
    if (s_capLeft >= BLOCK) {
      for (int i = 0; i < BLOCK; ++i) { s_cap[2 * i] = in[2 * i]; s_cap[2 * i + 1] = out[2 * i]; }  // (out: still the last block)
      s_cap = s_cap + BLOCK * 2;
      s_capLeft = s_capLeft - BLOCK;
    }
    const uint32_t c0 = esp_cpu_get_cycle_count();
    process(in, out);
    const uint32_t c = esp_cpu_get_cycle_count() - c0;
    s_cycSum += c;
    if (c > s_cycMax) s_cycMax = c;
    ++s_blocks;
    i2s_channel_write(s_tx, out, sizeof(out), &put, 100);
  }
}

}  // namespace

void probe(float level) {
  s_probe = fminf(1.0f, level);
  s_probeLeft = 21 * RATE / 10 / BLOCK;
}

bool begin() {
  voice.begin(RATE);
  if (!open()) return false;
  return xTaskCreatePinnedToCore(task, "audio", 10240, nullptr, 20, &s_task, 1) == pdPASS;
}

Stats takeStats() {
  Stats s = {};
  s.stack = s_task ? uxTaskGetStackHighWaterMark(s_task) : 0;
  s.blocks = s_blocks.exchange(0);
  s.underruns = s_under.exchange(0);
  s.overruns = s_over.exchange(0);
  const float mhz = getCpuFrequencyMhz();
  const uint32_t sum = s_cycSum.exchange(0);
  s.avgUs = s.blocks ? sum / mhz / s.blocks : 0;
  s.maxUs = s_cycMax.exchange(0) / mhz;
  s.in = s_in;
  s.out = s_out;
  s_in = 0;
  s_out = 0;
  return s;
}

bool capture(int16_t* buf, int frames) {
  s_cap = buf;
  s_capLeft = frames;
  const uint32_t t0 = millis();
  while (s_capLeft >= BLOCK && millis() - t0 < 3000) delay(5);
  const bool ok = s_capLeft < BLOCK;
  s_capLeft = 0;
  delay(3);
  return ok;
}

}  // namespace audio
