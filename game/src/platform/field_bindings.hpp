#pragma once

#include <string_view>
#include "mainloop.hpp"

namespace field_input {
enum Context { Menu = 0, Dungeon = 1, Town = 2, Both = Dungeon | Town };
struct Action {
    std::string_view id, label, button;
    Context context;

    std::string_view target() const {
        if (LanguageCode == LANG_JAPANESE) {
            if (button == "cross") return "circle";
            if (button == "circle") return "cross";
        }
        return button;
    }
};

inline constexpr Action actions[] = {
    {"field_attack", "Attack", "cross", Dungeon},
    {"field_charge", "Charged attack", "", Dungeon},
    {"field_aim", "Ranged attack", "l1", Dungeon},
    {"field_guard", "Guard", "r1", Dungeon},
    {"field_lock", "Lock on", "circle", Dungeon},
    {"field_map", "Dungeon map", "select", Dungeon},
    {"field_interact", "Town interact", "cross", Town},
    {"field_item", "Use item / key", "square", Both},
    {"field_switch", "Swap character", "l3", Both},
    {"field_ride", "Ridepod", "r3", Dungeon},
    {"field_view", "First person", "r2", Both},
    {"field_menu", "Open menu", "triangle", Both},
};

inline const Action *find(std::string_view id) {
    for (const auto &action : actions) {
        if (action.id == id) return &action;
    }
    return nullptr;
}
} // namespace field_input
