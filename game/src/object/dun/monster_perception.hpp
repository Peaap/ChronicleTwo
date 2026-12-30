#pragma once

#include "monster.hpp"

namespace monster_perception {

// Navigation gates activation. A zero sample also means navigation is disabled.
// Keep the distance in world units for targeting, music and priority sorting.
constexpr float TargetDistance(float direct_distance, float navigation_distance) {
    return navigation_distance < 0.0f ? 9999999.0f : direct_distance;
}

struct ViewSample {
    MONSTER_VIEW current;
    float        target_distance;
    float        clip_distance;
    int          priority;
    int          priority_limit;
    bool         always_visible;
};

constexpr MONSTER_VIEW NextView(ViewSample sample) {
    if (sample.always_visible) {
        return MONSTER_VIEW_IN;
    }
    const bool near_target = sample.target_distance < sample.clip_distance;
    // The first sample places the monster immediately, before priority sorting.
    if (sample.current == MONSTER_VIEW_INIT) {
        return near_target ? MONSTER_VIEW_IN : MONSTER_VIEW_OUT;
    }
    const int rank = sample.priority < 0 ? 99 : sample.priority;
    const bool admitted = rank < sample.priority_limit;
    constexpr float exit_margin = 30.0f;
    if (sample.current == MONSTER_VIEW_IN &&
        (!admitted || !(sample.target_distance <= sample.clip_distance + exit_margin))) {
        return MONSTER_VIEW_FADE_OUT;
    }
    if (sample.current == MONSTER_VIEW_OUT && admitted && near_target) {
        return MONSTER_VIEW_FADE_IN;
    }
    // In-progress fades belong to the animation update.
    return sample.current;
}

} // namespace monster_perception
