#pragma once
#include "desktop_ui_state.hpp"
#include "platform/pack_manager.hpp"
namespace desktop_ui::developer {
void Open(HomeFocus &focus, std::vector<std::string> &labels);
bool Step(HomeFocus &focus, std::vector<std::string> &labels, bool back, bool confirm, int horizontal);
std::string Heading();
std::string Detail(int row);
std::string Hint();
bool ViewingPreview();
const std::vector<std::string> &Panel();
const datapacks::manager::Thumbnail &Image(int side);
} // namespace desktop_ui::developer
