#pragma once

#include "gfx/gfx.hpp"

namespace dc2::ui {
enum class BackdropPage {
    Main,
    Character,
    Invention,
    Options,
    Help
};

struct BackdropCrop {
    float x, y, w, h;
};

inline constexpr int BackdropWidth = 1512;
inline constexpr int BackdropHeight = 1500;
gfx::TextureHandle   InventionTexture();
void                 LoadMenuBackdrop();
void                 ReleaseMenuBackdrop();
gfx::TextureHandle   MenuBackdropTexture(BackdropPage page = BackdropPage::Main);
BackdropCrop         MenuBackdropCrop(BackdropPage page);
} // namespace dc2::ui
