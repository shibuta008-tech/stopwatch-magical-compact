// Measures M5Stack's Unit Mic (U096) at the Grove port: a few seconds of it go to the Mac over USB.
// Its sound is on the white wire: G11 (ADC2, one reading at a time only). With yellow and white exchanged in the cable: G10 (ADC1).
#pragma once
#include <Arduino.h>
#include <esp_adc/adc_oneshot.h>

namespace unitmic {

constexpr uint32_t N = 48000;

inline bool record(int pin, uint32_t rate, uint16_t* x) {
  adc_unit_t unit;
  adc_channel_t ch;
  adc_oneshot_unit_handle_t adc = nullptr;
  if (!x || adc_oneshot_io_to_channel(pin, &unit, &ch) != ESP_OK) return false;
  adc_oneshot_unit_init_cfg_t u = {};
  u.unit_id = unit;
  adc_oneshot_chan_cfg_t c = {};
  c.atten = ADC_ATTEN_DB_12;  // to about 3.1 V
  c.bitwidth = ADC_BITWIDTH_12;
  if (adc_oneshot_new_unit(&u, &adc) != ESP_OK) return false;
  if (adc_oneshot_config_channel(adc, ch, &c) != ESP_OK) { adc_oneshot_del_unit(adc); return false; }
  uint32_t late = 0, bad = 0;
  const uint32_t step = getCpuFrequencyMhz() * 1000000u / rate;
  uint32_t next = ESP.getCycleCount();
  for (uint32_t i = 0; i < N; ++i) {
    next += step;
    if ((int32_t)(ESP.getCycleCount() - next) > 0) { ++late; next = ESP.getCycleCount(); }
    while ((int32_t)(ESP.getCycleCount() - next) < 0) {}
    int v = 0;
    if (adc_oneshot_read(adc, ch, &v) != ESP_OK) ++bad;
    x[i] = v;
  }
  adc_oneshot_del_unit(adc);
  Serial.printf("mic: G%d, %lu samples, %lu Hz, late %lu, bad %lu\n", pin, (unsigned long)N, (unsigned long)rate, (unsigned long)late, (unsigned long)bad);
  return true;
}

inline void send(const uint16_t* x) {
  if (!x) { Serial.println("mic: nothing recorded"); return; }
  char line[257];
  for (uint32_t i = 0; i < N; i += 64) {
    for (int k = 0; k < 64; ++k) snprintf(line + 4 * k, 5, "%04x", x[i + k]);
    Serial.println(line);
    Serial.flush();
  }
  Serial.println("MIC END");
}

inline void measure(int pin, uint32_t rate) {
  uint16_t* const x = (uint16_t*)ps_malloc(N * 2);
  Serial.println("mic: speak now");
  if (record(pin, rate, x)) send(x);
  else Serial.println("mic: cannot start");
  free(x);
}

}  // namespace unitmic
