#include "ui/home_layout.hpp"
#include "title.hpp"
#include <yoga/Yoga.h>
#include <cmath>

namespace dc2::ui {
HomeLayout LayoutHome(Rect viewport, HomePanel panel, int count, int dx, int dy) {
    HomeLayout result;
    count = std::clamp(count, 1, HomeLayout::capacity);
    const bool main = panel == HomePanel::Main;
    const bool info = panel == HomePanel::Information;
    const bool saves = panel == HomePanel::Saves;
    const bool document = panel == HomePanel::Document;
    const bool dialog = panel == HomePanel::Dialog;
    const bool extras = panel == HomePanel::Extras;
    // Yoga works in 1080p design units. Convert back only at the menu layer
    // boundary. The renderer maps a 16:9 window to 682 2/3 x 480 menu units.
    constexpr float xUnit = 1920.f / (2048.f / 3), yUnit = 1080.f / 480.f;
    const int width = main ? TitleMenuLayout::Width : info ? 148 : saves || document ? 400 : extras ? 270 : dialog ? 320 : 332;
    const int height = main ? 42 : saves ? 52 : extras ? 46 : 40;
    const int gap = main ? 3 : 2;
    const int margin = std::clamp(viewport.w / 18 - dx, 10, std::max(10, viewport.w - width - 40));
    auto root = YGNodeNew();
    YGNodeStyleSetAlignItems(root, main ? YGAlignFlexEnd : YGAlignCenter);
    YGNodeStyleSetJustifyContent(root, YGJustifyCenter);
    if (info) {
        YGNodeStyleSetAlignItems(root, YGAlignFlexStart);
        YGNodeStyleSetJustifyContent(root, YGJustifyFlexEnd);
        YGNodeStyleSetPadding(root, YGEdgeLeft, std::max(42, viewport.w / 18) * xUnit);
        YGNodeStyleSetPadding(root, YGEdgeBottom, 30 * yUnit);
    } else if (main) {
        YGNodeStyleSetPadding(root, YGEdgeRight, margin * xUnit);
        const int limit = std::max(0, (viewport.h - count * (height + gap) + gap) / 2 - 8);
        const int shift = std::clamp(dy - 10, -limit, std::max(-limit, limit - 54));
        YGNodeStyleSetPadding(root, shift > 0 ? YGEdgeTop : YGEdgeBottom, std::abs(shift) * 2 * yUnit);
    }
    auto child = [](YGNodeRef parent, int w, int h) {
        auto node = YGNodeNew();
        YGNodeInsertChild(parent, node, YGNodeGetChildCount(parent));
        YGNodeStyleSetWidth(node, w * xUnit);
        if (h) YGNodeStyleSetHeight(node, h * yUnit);
        return node;
    };
    auto bounds = [&](YGNodeRef node) {
        float x = 0, y = 0;
        for (auto p = node; p != root; p = YGNodeGetParent(p)) {
            x += YGNodeLayoutGetLeft(p);
            y += YGNodeLayoutGetTop(p);
        }
        return Rect{viewport.x + int(std::round(x / xUnit)), viewport.y + int(std::round(y / yUnit)),
                    int(std::round(YGNodeLayoutGetWidth(node) / xUnit)), int(std::round(YGNodeLayoutGetHeight(node) / yUnit))};
    };
    auto heading = main || info ? nullptr : child(root, width, dialog ? 54 : 34);
    auto body = child(root, width, document ? 282 : 0);
    YGNodeStyleSetGap(body, YGGutterAll, gap * yUnit);
    auto footer = main || info ? nullptr : child(root, width, dialog ? 48 : document ? 52 : saves ? 8 : 46);
    std::array<YGNodeRef, HomeLayout::capacity> rows{};
    if (document || dialog) {
        YGNodeStyleSetFlexDirection(footer, YGFlexDirectionRow);
        YGNodeStyleSetJustifyContent(footer, YGJustifySpaceEvenly);
        YGNodeStyleSetAlignItems(footer, YGAlignFlexEnd);
    }
    for (int i = 0; i < count; ++i)
        rows[i] = document || dialog ? child(footer, dialog ? 124 : 114, dialog ? 30 : 38) : child(body, width, height);
    YGNodeCalculateLayout(root, viewport.w * xUnit, viewport.h * yUnit, YGDirectionLTR);
    for (int i = 0; i < count; ++i) result.rows[i] = bounds(rows[i]);
    if (heading) result.heading = bounds(heading);
    if (footer) result.footer = bounds(footer);
    result.body = bounds(body);
    YGNodeFreeRecursive(root);
    return result;
}
} // namespace dc2::ui
