#pragma once

#include <algorithm>
#include <cmath>
#include <optional>

namespace dc2::script::gameplay {

struct Swing {
    double progress, delta, first, last, fraction;

    // Normalized coverage prevents a split animation field applying a full
    // displacement twice. No impulse and an explicit zero are distinct.
    std::optional<double> Impulse(double speed) const {
        if (fraction < 1 && delta > 0) {
            const double covered = std::min(progress, last) - std::max(progress - delta, first);
            if (covered > 0) return speed * std::min(1.0, covered / delta);
        } else if (progress >= first && progress <= last) {
            return speed;
        }
        return {};
    }
    bool CanChain() const {
        const double grace = fraction > 0 && fraction < 1 ? 2 * delta / fraction : 0;
        return progress >= first && progress <= std::min(1.0, last + grace);
    }
};

enum class Delivery { Cancelled, WrongItem, Accepted };
constexpr Delivery CheckDelivery(int item, int required) {
    if (item <= 0) return Delivery::Cancelled;
    return item == required ? Delivery::Accepted : Delivery::WrongItem;
}

struct CameraXZ { float x, z; };
inline CameraXZ Behind(float x, float z, float wrapped_angle) {
    const float dx = std::sin(wrapped_angle) * 100.0f;
    const float dz = std::cos(wrapped_angle) * 100.0f;
    return {x + dx, z + dz};
}

inline std::optional<float> DialogueSeconds(bool enabled, bool selecting, int characters, bool voiced) {
    if (!enabled || selecting) return {};
    return voiced ? 0.35f : std::clamp(0.75f + characters * 0.045f, 1.5f, 7.0f);
}
} // namespace dc2::script::gameplay
