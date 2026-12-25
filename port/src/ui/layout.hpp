#pragma once

#include <algorithm>

namespace dc2::ui {

struct Size { int w, h; };

// Logical units with half-open edges, shared by drawing and hit testing.
struct Rect {
    int x, y, w, h;
    constexpr int Right() const { return x + w; }
    constexpr int Bottom() const { return y + h; }
    constexpr bool Contains(float px, float py) const {
        return px >= x && py >= y && px < Right() && py < Bottom();
    }
};

enum class Anchor {
    TopLeft, TopCenter, TopRight,
    CenterLeft, Center, CenterRight,
    BottomLeft, BottomCenter, BottomRight
};

struct Alignment { int horizontal, vertical; };

constexpr Alignment Align(Anchor anchor) {
    switch (anchor) {
        case Anchor::TopLeft:      return {-1, -1};
        case Anchor::TopCenter:    return { 0, -1};
        case Anchor::TopRight:     return { 1, -1};
        case Anchor::CenterLeft:   return {-1,  0};
        case Anchor::Center:       return { 0,  0};
        case Anchor::CenterRight:  return { 1,  0};
        case Anchor::BottomLeft:   return {-1,  1};
        case Anchor::BottomCenter: return { 0,  1};
        case Anchor::BottomRight:  return { 1,  1};
    }
    return {0, 0};
}

constexpr int AlignedOffset(int available, int direction) {
    if (direction < 0) return 0;
    if (direction > 0) return available;
    return available / 2;
}

constexpr Rect Anchored(Rect parent, Size size, Anchor anchor, int dx = 0, int dy = 0) {
    const auto axes = Align(anchor);
    return {parent.x + AlignedOffset(parent.w - size.w, axes.horizontal) + dx,
            parent.y + AlignedOffset(parent.h - size.h, axes.vertical) + dy, size.w, size.h};
}

// Local sprite coordinates relative to the selected physical viewport anchor.
constexpr Rect AtViewportAnchor(Size size, Anchor anchor, int dx = 0, int dy = 0) {
    return Anchored({}, size, anchor, dx, dy);
}

constexpr Rect Below(Rect sibling, Size size, int gap = 0) { return {sibling.x, sibling.Bottom() + gap, size.w, size.h}; }
constexpr Rect Beside(Rect sibling, Size size, int gap = 0) { return {sibling.Right() + gap, sibling.y, size.w, size.h}; }
constexpr Rect Before(Rect sibling, Size size, int gap = 0) { return {sibling.x - gap - size.w, sibling.y, size.w, size.h}; }
constexpr Rect Offset(Rect rect, int dx, int dy) { return {rect.x + dx, rect.y + dy, rect.w, rect.h}; }

constexpr Rect Inset(Rect rect, int dx, int dy) {
    dx = std::clamp(dx, 0, rect.w / 2);
    dy = std::clamp(dy, 0, rect.h / 2);
    return {rect.x + dx, rect.y + dy, rect.w - 2 * dx, rect.h - 2 * dy};
}

// Adjacent cells share an edge even when the space does not divide evenly.
constexpr Rect Cell(Rect grid, int column, int row, int columns, int rows) {
    if (column < 0 || row < 0 || column >= columns || row >= rows) return {grid.x, grid.y, 0, 0};
    const int left = grid.w * column / columns;
    const int top = grid.h * row / rows;
    return {grid.x + left, grid.y + top, grid.w * (column + 1) / columns - left, grid.h * (row + 1) / rows - top};
}

} // namespace dc2::ui
