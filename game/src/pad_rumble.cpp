#include "pad_rumble.hpp"

#include "platform/input.hpp"

// The input worker owns the SDL handles, including any Steam Input mirrors.
void PortPadRumble(bool small_motor, std::uint8_t large_motor) {
    for (int pad = 0; pad < kInputPadCount; ++pad) {
        InputSetRumble(pad, {.small_motor = small_motor, .large_motor = large_motor});
    }
}
