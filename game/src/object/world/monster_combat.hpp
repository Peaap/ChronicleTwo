#pragma once
#include "object/dun/enemy_behavior.hpp"

#include <string>

namespace dc2::world {

// Parameters and steering cursor of one activation. Health and rage countdown
// stay in CActiveMonster for scripts, damage processing and floor restoration.
struct MonsterCombat {
    std::string variant;
    int attack = 0;
    int rage_percent = 130;
    int rage_duration = 900;
    enemy::Behavior behavior;
    enemy::Cursor cursor;

    int Attack(int tier, bool enraged) const {
        const int base = attack + attack * tier / 4;
        return enraged ? static_cast<int>((rage_percent / 100.0f) * base) : base;
    }
};

} // namespace dc2::world
