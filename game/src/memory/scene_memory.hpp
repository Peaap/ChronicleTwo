#pragma once

#include <cstddef>

namespace dc2::memory {
// Only set before running an explicit headless replay.
inline bool cycle_test = false;

struct Textures {
    std::size_t records, images;
};

Textures SceneTextures();
void BeginSceneTracking();
void LogSceneMemory(int visit, int loop, int map, int floor, const char *phase);
} // namespace dc2::memory
