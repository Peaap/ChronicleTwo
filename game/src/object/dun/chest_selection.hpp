#pragma once

#include "dng_event.hpp"

namespace dc2::dungeon {
// Keep the authored script index and the runtime binding in sync. A
// restored chest has contents but may not yet have a runtime identity.
inline int SelectChest(CTreasureBoxManager &manager, int slot) {
    manager.near_box = -1;
    manager.interaction = {};
    if (slot < 0 || slot >= TREASURE_BOX_MAX || manager.box[slot].state == TREASURE_BOX_STATE_NONE)
        return -1;
    auto &id = manager.identities[slot];
    if (!id) id = world::NewHandle(slot);
    manager.interaction = id;
    manager.near_box = slot;
    return slot;
}
} // namespace dc2::dungeon
