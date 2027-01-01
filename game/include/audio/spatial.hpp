#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include "audio/spatializer.hpp"

namespace game_audio {
struct SpatialMix {
    float volume{};
    float pan{};
    audio::Direction direction{};
    std::array<float, 3> source{};
};

// Camera-relative stereo. Only the game thread reads scene coordinates.
// Compute in double so large authored coordinates don't overflow when squared.
class Listener {
    struct Point {
        double x{}, y{}, z{};
        bool Finite() const { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }
    };
    Point eye{}, right{};
    bool ready{};

    SpatialMix Mix(Point source, float near_distance, float far_distance) const {
        if (!source.Finite() || !std::isfinite(near_distance) || !std::isfinite(far_distance)) return {};
        if (!ready) return {1, 0}; // No camera yet during a scene change.
        const double x = source.x - eye.x, y = source.y - eye.y, z = source.z - eye.z;
        const double distance = std::sqrt(x * x + y * y + z * z);
        const double near = std::max(0.f, near_distance);
        const double far = std::max(near, double(far_distance));
        if (distance > far) return {};
        const double gain = distance <= near ? 1 : (far - distance) / (far - near);
        // Soften the crossing at the listener. Keep some sound in both ears.
        const double side = (x * right.x + z * right.z) / std::max({1., near, distance});
        audio::Direction direction{};
        if (distance > 1.e-5 && (right.x != 0 || right.z != 0)) {
            direction = {float((x * right.x + z * right.z) / distance), float(y / distance),
                         float((z * right.x - x * right.z) / distance), float(distance)};
        }
        return {float(gain), float(.85 * std::clamp(side, -1., 1.)), direction,
                {float(source.x), float(source.y), float(source.z)}};
    }

public:
    void Set(const float *position, const float *direction) {
        if (!position || !direction) {
            *this = {};
            return;
        }
        eye = {position[0], position[1], position[2]};
        ready = eye.Finite();
        const double x = direction[0], z = direction[2];
        const double length = std::hypot(x, z);
        // A vertical view has no yaw. Keep the most recent horizontal basis.
        if (std::isfinite(length) && length > 1e-6) right = {-z / length, 0, x / length};
    }

    SpatialMix At(const float *p, float near_distance, float far_distance) const {
        if (!p) return {1, 0};
        return Mix({p[0], p[1], p[2]}, near_distance, far_distance);
    }

    SpatialMix Along(const float *a, const float *b, float near_distance, float far_distance) const {
        if (!a || !b) return At(a ? a : b, near_distance, far_distance);
        const double x = double(b[0]) - a[0], y = double(b[1]) - a[1], z = double(b[2]) - a[2];
        const double length2 = x * x + y * y + z * z;
        if (length2 == 0) return At(a, near_distance, far_distance);
        const double dot = (eye.x - a[0]) * x + (eye.y - a[1]) * y + (eye.z - a[2]) * z;
        const double t = std::clamp(dot / length2, 0., 1.);
        return Mix({a[0] + x*t, a[1] + y*t, a[2] + z*t}, near_distance, far_distance);
    }
};

// One loop per loaded map bank. Combine matching emitters before selecting
// the four active groups so map traversal order cannot starve nearby sounds.
struct MapSource {
    int id = -1;
    float volume{}, weighted_pan{};
    bool playing{};
    audio::Direction weighted{};

    void Add(float gain, float pan, audio::Direction direction = {}) {
        if (!std::isfinite(gain) || !std::isfinite(pan) || gain <= 0) return;
        gain = std::min(1.f, gain);
        volume += gain;
        weighted_pan += gain * std::clamp(pan, -1.f, 1.f);
        weighted.x += gain * direction.x;
        weighted.y += gain * direction.y;
        weighted.z += gain * direction.z;
        weighted.distance += gain * direction.distance;
        weighted.occlusion += gain * direction.occlusion;
    }
    SpatialMix Mix() const {
        if (volume <= 0) return {};
        return {std::min(1.f, volume), weighted_pan / volume,
                {weighted.x / volume, weighted.y / volume, weighted.z / volume,
                 weighted.distance / volume, weighted.occlusion / volume}};
    }
    float Score() const { return std::min(1.f, volume) * (playing ? 1.05f : 1.f); }
    static bool Stronger(const MapSource &a, const MapSource &b) {
        return a.Score() == b.Score() ? a.id < b.id : a.Score() > b.Score();
    }
};
} // namespace game_audio
