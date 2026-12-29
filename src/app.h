// The apps of this firmware. Only one runs from one start of the device to the next: each has the sound hardware, the
// buttons and the memory for itself, as if it were alone.
#pragma once
#include <stdint.h>

namespace app {
enum Id : uint32_t { MENU, VOICE, VOCODER, SCRATCH, TAROT, ASTRO, PEN, CLOCK, COUNT };
[[noreturn]] void go(Id id);  // restarts into it
}  // namespace app

namespace voiceapp { void setup(); }
namespace vocoderapp { void setup(); }  // so does this one
namespace scratch { void setup(); void loop(); }
namespace tarotapp { void setup(); void loop(); }
namespace astroapp { void setup(); }  // it runs in a task of its own
namespace clockapp { void setup(); }  // and this one
namespace penapp { void setup(); void loop(); }
