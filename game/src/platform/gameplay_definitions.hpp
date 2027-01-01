#pragma once
#include "object/dun/enemy_behavior.hpp"

#include <optional>
#include <string>

namespace dc2::content {

// No pointers into the monster table, pack mounts or JSON documents.
struct EnemyDefinition {
    std::string id;
    int base = -1;
    std::optional<std::string> name;
    std::optional<int> hp, attack, defense, abs_reward, gilda, rage_hits;
    int rage_percent = 130;
    int rage_duration = 900;
    enemy::Behavior behavior;
};

// Only ordinary floor placements call this. Return by value across script calls.
std::optional<EnemyDefinition> FloorEnemy(int dungeon, int floor, int base, int occurrence);
bool RegularEnemy(int base);

} // namespace dc2::content
