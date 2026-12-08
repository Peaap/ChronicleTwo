#pragma once

#include <algorithm>
#include <cmath>

#include "platform/native_60.hpp"
#include "render/renderer.hpp"

namespace event_clock {
// Scene commands sometimes advance a fade themselves, inside an authored tick.
inline thread_local bool inside_tick = false;

inline float StepSeconds() {
    return inside_tick ? native60::AuthoredStepSeconds() : native60::SimulationStepSeconds();
}

inline float StepFraction() {
    return StepSeconds() / native60::AuthoredStepSeconds();
}
inline bool IntegerStepDue() {
    return StepFraction() == 1.0f || mgPortFrameCount() % native60::authored_fields == 0;
}

// Script-driven camera controls may be called on either field. Other camera
// callers keep their existing step semantics.
inline thread_local float camera_step = 1.0f;

class ScopedCameraStep {
    float previous = camera_step;

public:
    explicit ScopedCameraStep(float elapsed) { camera_step = elapsed; }
    ~ScopedCameraStep() { camera_step = previous; }

    ScopedCameraStep(const ScopedCameraStep &) = delete;
    ScopedCameraStep &operator=(const ScopedCameraStep &) = delete;
};

inline float CameraStepRate(float rate) {
    if (camera_step == 1.0f) {
        return rate;
    }
    return 1.0f - std::pow(1.0f - std::min(rate, 1.0f), camera_step);
}
}
