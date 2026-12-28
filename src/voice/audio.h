// The audio task: microphone -> changer -> speaker on one full-duplex I2S port, 64 frames (1.43 ms) at a time.
#pragma once
#include <stdint.h>

#include "changer.h"

namespace audio {

static constexpr int RATE = 44643;  // 160 MHz / 14 / 256: a whole divider, no jitter
static constexpr int BLOCK = changer::BLOCK;
static constexpr int DMA_BLOCKS = 4;  // the output waits 3 blocks behind the input's one (aec::Canceller::WAIT)

extern changer::Changer voice;
// Set before begin(): this runs in its place (the vocoder). It has to be in the internal RAM
extern void (*instead)(const float* mic, const float* sent, float* out, float volume);
extern volatile float shift, volume;  // semitones; 0..1
extern volatile bool mute;            // while the converter is set up
extern volatile float testHz;         // test: a tone instead of the microphone, 0 = off

void probe(float level);               // test: 2 s of noise like a voice's spectrum, of this peak level, instead of the output

bool begin();

struct Stats { uint32_t blocks, underruns, overruns; float avgUs, maxUs, in, out; uint32_t stack; };  // stack: never used, bytes
Stats takeStats();  // since the last call

// Test: microphone (left) and what was sent to the speaker (right)
bool capture(int16_t* buf, int frames);

}  // namespace audio
