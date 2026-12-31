#pragma once
#include "platform/pack_manager.hpp"
#include "ui/layout.hpp"
#include "gfx/gfx.hpp"

namespace desktop_ui::loader {
using namespace datapacks::manager;
enum class Action { None, Close, Review, Restart, Import, Uploads, DisableAll, Details };
void Open(const Draft &draft);
void Close();
bool ReadSearch(std::string &text);
std::string Details();
void Reviewed(const Review &review);
Action Run(Draft &draft, Review &review, bool importable, std::string &status);
void Draw(const Draft &draft, const Review &review, bool importable, const std::string &status,
          gfx::TextureHandle logo);
struct Layout {
    dc2::ui::Rect window, banner, tabs[5], search, filter, apply, list, info, config, footer;
    dc2::ui::Rect entries[7], actions[3], fields[5], save, reset, back, utility, scroll;
};
Layout Arrange(dc2::ui::Rect viewport);
}
