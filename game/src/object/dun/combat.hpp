#pragma once

#include "colprim.hpp"
#include "dng_main.hpp"
#include <algorithm>

namespace dc2::combat {

// A hit may begin before the end frame. A live primitive gets its last
// collision sample on the end frame. A skipped window never spawns late.
enum class Transition { Wait, Begin, Sustain, End, Retire };

struct Window {
    float first, last;
    bool Contains(float frame) const { return frame >= first && frame < last; }
    Transition Sample(float frame, const AttackBinding &attack) const {
        if (attack.Expired()) return Transition::Retire;
        if (!attack.Get()) return Contains(frame) ? Transition::Begin : Transition::Wait;
        return frame >= first && frame <= last ? Transition::Sustain : Transition::End;
    }
};

// SetDamage initializes the pool slot and mints its generation. Only publish
// the binding afterwards. A free slot may still carry an old generation.
inline CColPrim *Begin(AttackBinding &binding, const char *name, int owner) {
    auto *p = ColPrimMan.GetPrim();
    if (!p || !p->SetDamage(name, owner)) return nullptr;
    binding = p;
    return p;
}

inline void Release(AttackBinding &binding, int owner = -1) {
    if (auto *p = binding.Get()) p->Delete(owner);
    binding = nullptr;
}

inline float StepImpulse(float &speed, float deceleration, float &remaining, float elapsed) {
    if (speed <= 0.0f || remaining == 0.0f) {
        return 0.0f;
    }
    if (remaining < 0.0f) {
        return speed * elapsed;
    }

    const float interval = std::min(elapsed, remaining);
    // Preserve the displacement of an authored step when it is split into
    // two updates. The original impulse moves before applying deceleration.
    const float distance = interval * (speed + 0.5f * (1.0f - interval) * deceleration);
    remaining -= interval;
    speed = remaining > 0.0f ? speed - deceleration * interval : 0.0f;
    return distance;
}

} // namespace dc2::combat
