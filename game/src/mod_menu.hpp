#pragma once

#include "desktop_ui_state.hpp"
#include <span>
#include "gfx/gfx.hpp"
#include <string>
#include <vector>
namespace datapacks::manager { struct Thumbnail; }

namespace desktop_ui::mods {
void Open(HomeFocus &focus, std::vector<std::string> &labels);
void StopAudioPreview();
bool IsLoader();
void DrawLoader(gfx::TextureHandle logo);
bool Step(HomeFocus &focus, std::vector<std::string> &labels, bool back, bool confirm);
std::string Heading();
std::string Hint();
std::string Detail(int row);
bool ViewingPreview();
bool ViewingReport();
std::span<const std::string> ReportLines();
const datapacks::manager::Thumbnail &Image(int side);
} // namespace desktop_ui::mods
