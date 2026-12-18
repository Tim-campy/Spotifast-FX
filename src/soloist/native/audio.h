// The native adapters own the OS objects. Rust owns DSP and visualizer state.
// No callback retains its buffer. Only control() runs on audio callbacks;
// process() and event() run on the dedicated worker, never on the UI thread.
#pragma once
#include <cstddef>
#include <cstdint>
using Control = uint32_t (*)(void *); // bit 0: stop; bit 1: playing; Windows: bit 2: FX route
// allowed, bit 3: a capture loss may keep the FX route
using Process = void (*)(void *, float *, size_t, uint32_t);
using Event = void (*)(void *, uint32_t); // 1: routed, 2: reset, 3: failure
// Windows FX route: 4: rendering, 5: rerouted (restart Soloist), 6: route
// failed (restart Soloist on its ordinary output), 7: capture lost (restart,
// route kept), 0x10000 | ms: output delay;
// at the end, 0x20000 | ms dropped, 0x40000 | refills, 0x80000 | minutes played.
extern "C" int spotifast_soloist_audio(uint32_t, void *, Control, Process, Event);
