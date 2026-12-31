#pragma once

#include "desktop_ui_state.hpp"
#include <string>
#include <vector>

namespace desktop_ui::mods {
void Open(HomeFocus &focus, std::vector<std::string> &labels);
bool Step(HomeFocus &focus, std::vector<std::string> &labels, bool back, bool confirm, int horizontal);
std::string Heading();
std::string Hint();
std::string Detail(int row);
} // namespace desktop_ui::mods
