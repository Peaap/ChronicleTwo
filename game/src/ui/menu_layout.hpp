#pragma once

#include "ui/layout.hpp"
#include <filesystem>
#include <string_view>

namespace dc2::ui {
struct MenuTranslation {
    int x{}, y{};
};

// Full Yoga bounds in logical page coordinates, before animation and viewport anchoring.
Rect MenuBounds(std::string_view screen, std::string_view widget);
MenuTranslation MenuOffset(std::string_view screen, std::string_view widget);
bool            LoadMenuLayout(const std::filesystem::path &path);
void            ResetMenuLayout();
} // namespace dc2::ui
