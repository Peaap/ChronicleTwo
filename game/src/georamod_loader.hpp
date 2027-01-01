#pragma once
#include "platform/pack_manager.hpp"
#include "ui/layout.hpp"
#include "gfx/gfx.hpp"

namespace desktop_ui::loader {
using namespace datapacks::manager;
enum Tab { Mods, Plugins, Assets, Browser, Count };
enum class Action { None, Close, Review, Restart, Import, Uploads, DisableAll, Details };
void Open(const Draft &draft);
void Close();
void ReleaseCovers();
bool ReadSearch(std::string &text);
std::string Details();
void Reviewed(const Review &review);
Action Run(Draft &draft, Review &review, bool importable, std::string &status);
void Draw(const Draft &draft, const Review &review, bool importable, const std::string &status,
          gfx::TextureHandle logo);
struct Layout {
    static constexpr int columns = 4, pageSize = columns*2;
    dc2::ui::Rect sorts[4], period, cards[pageSize], prev, next, preset;
    dc2::ui::Rect available, refresh, dialog, install, cancel;
    dc2::ui::Rect window, banner, credit, tabs[Count], search, filter, apply, list, info, config, footer;
    dc2::ui::Rect entries[7], actions[3], fields[5], save, reset, back, utility, scroll;
};
Layout Arrange(dc2::ui::Rect viewport);
dc2::ui::Rect CreditBounds();
}
