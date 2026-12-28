// The StopWatch's converter (ES8311, microphone and speaker at once) and its speaker amplifier.
#pragma once
#include <stdint.h>

namespace codec {
static constexpr int PIN_MCK = 18, PIN_BCK = 17, PIN_WS = 15, PIN_DIN = 16, PIN_DOUT = 21;

bool begin();                // the I2S clocks have to run already
void amplifier(bool on);
uint8_t read(uint8_t reg);
bool write(uint8_t reg, uint8_t value);
}  // namespace codec
