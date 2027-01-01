#pragma once

#include "ui/menu_layout.hpp"
#include "userdata.hpp"
#include <algorithm>
#include <array>
#include <cmath>

class CGameDataUsed;

namespace picker {
using dc2::ui::Rect;
constexpr int rows = 10;
constexpr int popupRows = 5;

enum class Page { Bag, Shop, Make, Repair, Fish };
inline Page page = Page::Bag;

inline Rect Bounds(int x, int y, bool popup = false) {
    const auto id = popup ? "popup" : page == Page::Make ? "make" : page == Page::Shop ? "shop" :
                    page == Page::Repair ? "repair" : page == Page::Fish ? "fish" : "entries";
    auto r = dc2::ui::MenuBounds("picker_list", id);
    if (r.w < 100 || r.h < (popup ? popupRows : rows) * 18)
        r = popup ? Rect{14, 36, 234, 110} : page == Page::Fish ? Rect{45,67,216,230} :
            page == Page::Make ? Rect{71,52,202,230} : page == Page::Repair ? Rect{38,10,230,260} :
            page == Page::Shop ? Rect{10,24,248,246} : Rect{10,10,248,260};
    return {x + r.x, y + r.y, r.w, r.h};
}

inline Rect Row(Rect area, int line, int total = rows) {
    const int y = line * area.h / total;
    return {area.x, area.y + y, area.w, (line + 1) * area.h / total - y};
}

inline Rect Icon(Rect row) {
    const int height = std::min(24, row.h - 2);
    return {row.x + 9, row.y + (row.h - height) / 2, height * 4 / 5, height};
}

enum class Anchor { Cursor, Icon, Effect };
void Position(int *out, int slot, Anchor anchor);

inline int Hit(Rect area, float x, float y, int total = rows) {
    if (!area.Contains(x, y)) return -1;
    for (int i = 0; i < total; ++i)
        if (Row(area, i, total).Contains(x, y)) return i;
    return -1;
}

// Positions are compact list indices. Only physical slots cross the gameplay boundary.
struct Model {
    std::array<int, BagSlots + 6> slots{};
    int count{}, selected{}, top{};
    bool focused{};
    int sellPrice = -1;
    int Index(int slot) const {
        return int(std::find(slots.begin(), slots.begin() + count, slot) - slots.begin());
    }
    int At(int index) const { return count ? slots[std::clamp(index, 0, count - 1)] : 0; }
    void Reveal(int index, int first) {
        selected = std::clamp(index, 0, std::max(0, count - 1));
        top = std::clamp(first, std::max(0, selected - rows + 1), std::min(selected, std::max(0, count - rows)));
    }
    int Position(int slot) const {
        const int index = Index(slot);
        return index == count ? selected - top : std::clamp(index - top, 0, rows - 1);
    }
};
inline Model board;

// Index movement is always relative to the visible list. Resolve a storage
// slot only after the selection and scroll window agree.
bool Navigate(int keys, int &slot, int &top);
int ListDelta(int keys, int pageSize);
void Bind(int &slot, int &top, int capacity, Page screen, bool focused, int reservedSlot = -1);
void Draw(int x, int y, int alpha);
} // namespace picker
