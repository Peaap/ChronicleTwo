#pragma once

#include <cmath>

#include "ui/layout.hpp"

namespace dc2::ui {

// Bounds in HUD coordinates. Children use offsets within their own atlas plate.
struct RidepodHudLayout {
    Rect fuel, arm, experience, fuel_warning, arm_warning;
    int loadout_y;
};

// Place each group in local coordinates first. Its bottom then determines the
// hidden origin, so adding a taller warning automatically extends the slide.
inline int HudSlideTop(int height, float visibility) {
    constexpr int top_margin = 8;
    return std::lround(std::lerp(-float(height), float(top_margin), std::clamp(visibility, 0.0f, 1.0f)));
}

constexpr RidepodHudLayout PlaceRidepod(int top) {
    const Rect fuel = AtViewportAnchor({212, 42}, Anchor::TopLeft, 16, top);
    const Rect arm = Below(fuel, {176, 41}, 3);
    const Rect experience = Beside(arm, {96, 46}, 5);
    const Rect fuel_warning{fuel.x, std::max(arm.Bottom(), experience.Bottom()) + 2, 81, 45};
    const Rect arm_warning = Beside(fuel_warning, {68, 37}, 6);
    return {fuel, arm, experience, fuel_warning, arm_warning, std::max(fuel_warning.Bottom(), arm_warning.Bottom()) + 5};
}

inline RidepodHudLayout RidepodHud(float visibility) {
    constexpr auto local = PlaceRidepod(0);
    constexpr int height = std::max(local.arm_warning.Bottom(), local.fuel_warning.Bottom());
    return PlaceRidepod(HudSlideTop(height, visibility));
}

struct HumanHudLayout {
    Rect health, items, status, primary, secondary, charges;
    Rect warnings[3];
    int loadout_y;
};

constexpr HumanHudLayout PlaceHuman(int left_top, int right_top) {
    constexpr int side_margin = 16;
    constexpr Size weapon_gauge{148, 50};
    const Rect health = AtViewportAnchor({203, 21}, Anchor::TopLeft, side_margin, left_top);
    const Rect items = Offset(Below(health, {149, 47}, 8), 8, 0);
    const Rect status = Offset(Below(items, {180, 24}, 2), -8, 0);
    const Rect primary = AtViewportAnchor(weapon_gauge, Anchor::TopRight, -side_margin, right_top);
    const Rect secondary = Below(primary, weapon_gauge, 3);
    const Rect charges = Offset(Below(secondary, {82, 10}, 2), 64, 0);
    const auto durability = [](Rect gauge) {
        constexpr Size badge{68, 20};
        return Anchored(gauge, badge, Anchor::CenterLeft, -badge.w - 6);
    };
    return {health, items, status, primary, secondary, charges,
            {Beside(items, {81, 45}), durability(primary), durability(secondary)},
            status.Bottom() + 5};
}

inline HumanHudLayout HumanHud(float visibility, bool hide_weapons = false) {
    constexpr auto local = PlaceHuman(0, 0);
    constexpr int left_height = std::max(local.status.Bottom(), local.warnings[0].Bottom());
    constexpr int right_height = std::max({local.charges.Bottom(), local.warnings[1].Bottom(), local.warnings[2].Bottom()});
    return PlaceHuman(HudSlideTop(left_height, visibility), HudSlideTop(right_height, hide_weapons ? 0.0f : visibility));
}

} // namespace dc2::ui
