#pragma once

#include <filesystem>
#include <string_view>

namespace dc2::ui {
struct MenuTranslation {
    int x{}, y{};
};

MenuTranslation MenuOffset(std::string_view screen, std::string_view widget);
bool            LoadMenuLayout(const std::filesystem::path &path);
void            ResetMenuLayout();
} // namespace dc2::ui
