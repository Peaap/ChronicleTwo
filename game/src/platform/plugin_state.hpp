#pragma once
#include "georamod_state.h"
#include <vector>

class CSaveData;
class CScene;

namespace dc2::plugins {
// Game-thread value copies. No scene or save pointers survive Capture.
class StateFeed {
    struct Image {
        ct_world_v1 world{};
        ct_player_v1 player{};
        std::vector<ct_slot_v1> rows;
        bool Same(const Image &other) const;
    };
    Image current, scratch;
    uint64_t mode_id = 0, revision = 0;
    uint32_t mode = 0;
public:
    bool Capture(CSaveData &save, uint32_t kind, uint64_t serial, const CScene &scene,
                 bool back_room, bool trial);
    bool Capture(CSaveData &save, uint32_t kind, uint64_t serial, int map, int interior,
                 int day, float hour, bool back_room, bool trial, const CScene *scene = nullptr);
    bool Page(uint32_t index, ct_state_page_v1 &page) const;
    void Clear();
};
} // namespace dc2::plugins
