#pragma once

#include <string>

namespace dc2::world {

// Immutable parameters of one activation. Mutable health and rage countdown
// stay in CActiveMonster for scripts, damage processing and floor restoration.
struct MonsterCombat {
    std::string variant;
    int attack = 0;
    int rage_percent = 130;
    int rage_duration = 900;

    int Attack(int tier, bool enraged) const {
        const int base = attack + attack * tier / 4;
        return enraged ? static_cast<int>((rage_percent / 100.0f) * base) : base;
    }
};

} // namespace dc2::world
