#include "codec.h"

#include <M5Unified.h>
#include <utility/M5IOE1_Class.hpp>

namespace codec {
namespace {
constexpr uint8_t ADDR = 0x18;
constexpr uint32_t HZ = 100000;
}  // namespace

uint8_t read(uint8_t reg) { return M5.In_I2C.readRegister8(ADDR, reg, HZ); }

bool write(uint8_t reg, uint8_t value) {
  for (int i = 0; i < 3; ++i) {
    if (M5.In_I2C.writeRegister8(ADDR, reg, value, HZ)) return true;
    delay(2);
  }
  return false;
}

void amplifier(bool on) { M5.getIOExpander(0).digitalWrite(m5::M5IOE1_Class::gpio10, on); }

bool begin() {
  amplifier(false);
  M5.getIOExpander(0).digitalWrite(m5::M5IOE1_Class::gpio3, true);  // audio power
  delay(20);
  bool ok = write(0x00, 0x1F);  // reset
  delay(20);
  static constexpr uint8_t SET[][2] = {
    { 0x00, 0x80 },  // on, clocks from outside
    { 0x01, 0xBF },  // all clocks on, made from the bit clock (32 per frame)
    { 0x02, 0x18 },  // x 8 = 256 per frame
    { 0x03, 0x10 }, { 0x04, 0x10 }, { 0x05, 0x00 },
    { 0x09, 0x0C }, { 0x0A, 0x0C },  // I2S, 16 bits, in and out
    { 0x0D, 0x01 }, { 0x0E, 0x02 }, { 0x12, 0x00 }, { 0x13, 0x10 },  // analogue parts, both converters, output driver
    { 0x14, 0x14 },  // microphone, +12 dB: leaves room for the speaker right next to it
    { 0x17, 0xBF },  // microphone 0 dB
    { 0x1C, 0x6A },  // no equalizer, no direct current
    { 0x32, 0xBF },  // speaker 0 dB
    { 0x37, 0x08 },  // no equalizer
  };
  for (const auto& r : SET) ok = write(r[0], r[1]) && ok;
  // The microphone's side wakes up only when told so with the clock running for a while (seen by M5Unified, too)
  for (int i = 0; i < 3; ++i) { delay(30); ok = write(0x0D, 0x01) && ok; }
  amplifier(true);
  return ok;
}

}  // namespace codec
