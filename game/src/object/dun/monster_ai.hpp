#pragma once

namespace dc2::ai {

enum class Intent { Hold, Pursue, Engage, Roam, Enraged };

constexpr Intent Pursuit(bool has_target, float distance, float stop) {
    return has_target && distance >= stop ? Intent::Pursue : Intent::Hold;
}

constexpr Intent ArmorIntent(int rage_hits, float distance) {
    if (rage_hits <= 0) return Intent::Enraged;
    if (distance < 0) return Intent::Hold;
    return distance < 225.0f ? Intent::Engage : Intent::Roam;
}

enum class Flight { TooHighOrLow = -2, Blocked = -1, Clear = 0 };
constexpr Flight CheckFlight(float height, float limit, float free_distance, float required) {
    if (!(height >= 0 && height <= limit)) return Flight::TooHighOrLow;
    return free_distance >= required ? Flight::Clear : Flight::Blocked;
}

struct Threat {
    int attack;
    int roll;
    int first_rate;
    int second_rate;
    bool masked;
};

constexpr bool Dodge(Threat t) {
    const int chance = t.masked ? 100 : t.roll;
    return (t.attack == 0 && chance < t.first_rate) || (t.attack == 1 && chance < t.second_rate);
}

// Called only while the monster script context is bound. No actor survives a yield.
bool Chase(float speed, float turn, float stop);
} // namespace dc2::ai
