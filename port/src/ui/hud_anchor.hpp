#pragma once

#include "gfx/gfx.hpp"
#include "ui/layout.hpp"

namespace dc2::ui {

// Widget-local offsets are relative to a point on the full output viewport.
constexpr gfx::UiAnchor HudAnchor(Anchor anchor, bool follow_scissor = true) {
    const auto axes = Align(anchor);
    return gfx::UiAnchor::ViewportHud(axes.horizontal, axes.vertical, follow_scissor);
}

} // namespace dc2::ui
