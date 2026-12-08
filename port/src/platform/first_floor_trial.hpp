#pragma once

#include "render/renderer.hpp"

// Game-thread state for character motion during a one-field trial update.
extern bool PortFirstFloorHalfStep;

// AI, environmental effects and their integer timers consume two 60 Hz fields.
inline bool DungeonWorldStepDue() {
    return !PortFirstFloorHalfStep || mgPortFrameCount() % 2 == 0;
}
