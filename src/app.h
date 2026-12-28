// The apps of this firmware. Only one runs from one start of the device to the next: each has the sound hardware, the
// buttons and the memory for itself, as if it were alone.
#pragma once
#include <stdint.h>

namespace app {
enum Id : uint32_t { MENU, VOICE, SCRATCH, TAROT, PEN, COUNT };
[[noreturn]] void go(Id id);  // restarts into it
}  // namespace app

namespace voiceapp { void setup(); }
namespace scratch { void setup(); void loop(); }
namespace tarotapp { void setup(); void loop(); }
namespace penapp { void setup(); void loop(); }
