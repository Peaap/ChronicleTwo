#pragma once

#include "gfx/gfx.hpp"

namespace dc2::ui {

struct Point { float x, y; };

// Window events can use OS points while a widget draws into a different-sized
// raster. Use the destination draw mapping for its origin, scale and pixel size.
constexpr Point PointerToWidget(Point window, int width, int height, const gfx::LogicalMapping &draw) {
    if (width <= 0 || height <= 0 || draw.scale_x <= 0 || draw.scale_y <= 0) return {-1, -1};
    const auto local = draw.PixelToLocal(window.x * draw.pixel_width / width, window.y * draw.pixel_height / height);
    return {local[0], local[1]};
}

constexpr Point RemapPointer(Point point, const gfx::LogicalMapping &from, const gfx::LogicalMapping &to) {
    return PointerToWidget({point.x * from.scale_x + from.offset_x, point.y * from.scale_y + from.offset_y},
                           from.pixel_width, from.pixel_height, to);
}

} // namespace dc2::ui
