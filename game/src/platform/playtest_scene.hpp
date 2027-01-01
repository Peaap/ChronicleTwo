#pragma once

// Host telemetry only. The player controller never receives scene internals.
namespace playtest {
struct SceneSample {
    int map = -1;
    int previous = -1;
    int event = -1;
    int fade_mode = 0;
    float alpha = 0;
};
inline SceneSample town;
}
