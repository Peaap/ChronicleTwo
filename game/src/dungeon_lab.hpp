#pragma once

#include <array>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <vector>

class mgCMemory;

namespace dungeon_lab {
mgCMemory *MonsterEffectMemory();
inline bool active = false;
inline bool progressive = false;
inline bool armory = false;
inline bool sweep = false;
inline bool healingFallback = false;
inline bool advance = false;
inline int stage = 0;
inline int wave = 0;
inline int delay = 0;
inline std::vector<int> roster;
inline size_t cursor = 0;
inline constexpr int waveSize = 5;
inline constexpr std::array floors{3, 1, 1, 1, 1, 1, 1};

inline void Start(int dungeon) {
    const auto *option = std::getenv("DC2_DUNGEON_LAB");
    active = option && std::string_view(option) == "1" && dungeon >= 0 && dungeon < int(floors.size());
    const auto *test = std::getenv("DC2_LAB_SWEEP");
    sweep = active && test && std::string_view(test) == "1";
    const auto *preset = std::getenv("DC2_LAB_LOADOUT");
    progressive = active && (!preset || std::string_view(preset) != "legacy");
    armory = progressive && (!preset || std::string_view(preset) != "progressive-v1");
    if (active) stage = dungeon;
}
bool SpawnWave();
void Report();
} // namespace dungeon_lab
