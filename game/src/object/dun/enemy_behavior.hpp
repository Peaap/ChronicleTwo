#pragma once

#include <cmath>
#include <cstddef>
#include <vector>

namespace dc2::enemy {
enum class Motion { Native, Hold, Pursue, Retreat, Left, Right };

struct Step {
    Motion motion;
    int ticks;
    int speed;
};

struct Behavior {
    int range = 10000;
    int hpPercent = 100;
    std::vector<Step> steps;
};

// The cursor belongs to one activation. Pause during script reactions and
// restart on disengagement. Durations are simulation ticks at 60 Hz.
struct Cursor {
    std::size_t index = 0;
    float elapsed = 0;

    const Step *Advance(const Behavior &plan, int hp, int maximum, float distance, float ticks) {
        if (plan.steps.empty() || maximum <= 0 || hp <= 0 ||
            hp * 100LL > maximum * 1LL * plan.hpPercent || !(distance <= plan.range)) {
            *this = {};
            return nullptr;
        }
        // Simulation supplies one tick at 60 Hz or two at the legacy rate.
        if (!(ticks > 0 && ticks <= 2)) return nullptr;
        const auto &step = plan.steps[index];
        elapsed += ticks;
        while (elapsed >= plan.steps[index].ticks) {
            elapsed -= plan.steps[index].ticks;
            index = (index + 1) % plan.steps.size();
        }
        return &step;
    }
};

// Replace only horizontal steering. Gravity, knockback, collision, attacks
// and the retail script's next destination remain owned by the engine.
inline void Steer(const Step &step, float x, float z, float *toward) {
    if (step.motion == Motion::Native) return;
    const float length = std::hypot(x, z);
    toward[0] = toward[2] = 0;
    if (step.motion == Motion::Hold || !(length > 0.001f) || !std::isfinite(length)) return;
    float scale = step.speed / length;
    if (step.motion == Motion::Pursue && length < step.speed) scale = 1;
    if (step.motion == Motion::Left || step.motion == Motion::Right) {
        const float sign = step.motion == Motion::Left ? 1.f : -1.f;
        toward[0] = sign * z * scale;
        toward[2] = -sign * x * scale;
    } else {
        if (step.motion == Motion::Retreat) scale = -scale;
        toward[0] = x * scale;
        toward[2] = z * scale;
    }
}
} // namespace dc2::enemy
