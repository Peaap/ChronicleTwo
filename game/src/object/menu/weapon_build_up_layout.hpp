#pragma once

namespace weapon_build_up::layout {

struct Rect {
    int x, y, w, h;

    constexpr bool Contains(float px, float py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

inline constexpr int menu_step = 6;
inline constexpr Rect open_button{277, 49, 120, 22};
inline constexpr Rect panel{34, 46, 444, 352};
inline constexpr Rect targets{47, 119, 171, 220};
inline constexpr int target_row_height = 22;
inline constexpr int visible_targets = targets.h / target_row_height;
inline constexpr Rect previous_stage_button{232, 151, 27, 21};
inline constexpr Rect next_stage_button{437, 151, 27, 21};
inline constexpr Rect tree_view{47, 116, 417, 226};
inline constexpr Rect tree_left_button{47, 363, 27, 23};
inline constexpr Rect tree_right_button{78, 363, 27, 23};
inline constexpr Rect track_button{47, 363, 143, 23};
inline constexpr Rect route_left{47, 103, 27, 21};
inline constexpr Rect route_right{437, 103, 27, 21};
inline constexpr Rect toggle_view_button{195, 363, 127, 23};
inline constexpr Rect close_button{327, 363, 137, 23};

} // namespace weapon_build_up::layout

void MenuSelectWeaponPlanTargetRow(int visible_row);
bool MenuWeaponPlanShowsTree();
bool MenuWeaponPlanTracking();
void MenuSelectWeaponPlanTreeNode(float x, float y);
