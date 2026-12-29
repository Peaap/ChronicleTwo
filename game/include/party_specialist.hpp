#pragma once

#include "gamedata.hpp"
#include <string_view>

struct WeaponSpecialist {
    int npc;
    int weapon_type;
    std::string_view name;
    std::string_view weapons;
};

inline constexpr WeaponSpecialist WeaponSpecialists[] = {
    {1, ITEM_DATA_MAX_MELEE, "Cedric", "Wrenches & hammers"},
    {15, ITEM_DATA_MONICA_MELEE, "Milane", "Swords"},
    {16, ITEM_DATA_MAX_GUN, "Gerald", "Guns"},
    {26, ITEM_DATA_MONICA_MAGIC, "Lin", "Armbands"},
};

constexpr const WeaponSpecialist *FindWeaponSpecialist(int npc) {
    for (const auto &role : WeaponSpecialists)
        if (role.npc == npc) return &role;
    return nullptr;
}

// One pickup can level both weapons and cross several thresholds.
struct SpecialistAward {
    int npc;
    int synthesis;
    int attributes;
};
