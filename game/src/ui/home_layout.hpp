#pragma once

#include "ui/layout.hpp"
#include <array>

namespace dc2::ui {
enum class HomePanel { Main, Information, Saves, List, Extras, Document, Dialog };

struct HomeLayout {
    static constexpr int capacity = 8;
    std::array<Rect, capacity> rows{};
    Rect heading{}, footer{}, body{};
};

// Coordinates are in the Menu layer, including the extra space either side
// of the original title atlas. Both the pointer and renderer use this result.
HomeLayout LayoutHome(Rect viewport, HomePanel panel, int count, int dx = 0, int dy = 0);
} // namespace dc2::ui
