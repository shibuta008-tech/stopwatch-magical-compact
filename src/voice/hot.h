// The audio task's inner loops live in internal RAM (IRAM). The instruction cache is 16 KB and both cores share it,
// so code run from flash keeps being pushed out by the other core and fetched again sample by sample.
// AUDIO_HOT: a function placed in IRAM; AUDIO_INLINE: always inlined into its (IRAM) caller.
// Off the device (host tests) both are plain.
#pragma once
#if defined(ESP_PLATFORM)
#include <esp_attr.h>
#define AUDIO_HOT IRAM_ATTR
#else
#define AUDIO_HOT
#endif
#define AUDIO_INLINE inline __attribute__((always_inline))
