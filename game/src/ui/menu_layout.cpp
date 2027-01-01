#include "ui/menu_layout.hpp"

#ifdef KZ_PORT_RASTER_ONLY
#include <SDL3/SDL_filesystem.h>
#include <nlohmann/json.hpp>
#include <yoga/Yoga.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <stdexcept>
#include <vector>

#include "mglib.hpp"

namespace dc2::ui {
namespace {
using Json = nlohmann::json;
using Nodes = std::map<std::string, Rect, std::less<>>;
using Screens = std::map<std::string, Nodes, std::less<>>;

struct LayoutState {
    Json    document;
    Screens bounds, offsets;
    int     width{}, height{};
    bool    loaded{};
};

LayoutState& CurrentLayout() {
    static LayoutState layout;
    return layout;
}

float Number(const Json &value) {
    const float n = value.get<float>();
    if (!std::isfinite(n) || std::abs(n) > 65536) {
        throw std::runtime_error("invalid layout coordinate");
    }
    return n;
}

struct Tree {
    YGNodeRef root = YGNodeNew();

    struct Widget {
        std::string screen, id;
        YGNodeRef   node;
    };

    std::vector<Widget> widgets;

    ~Tree() { YGNodeFreeRecursive(root); }
};

void Configure(Tree &tree, YGNodeRef node, const Json &spec, const std::string &screen, int depth) {
    if (!spec.is_object() || depth > 32) {
        throw std::runtime_error("invalid layout node");
    }
    if (spec.contains("id")) {
        tree.widgets.push_back({spec.value("screen", screen), spec.at("id").get<std::string>(), node});
    }
    if (spec.contains("direction")) {
        auto dir = spec.at("direction").get<std::string>();
        if (dir != "row" && dir != "column") {
            throw std::runtime_error("unknown layout direction");
        }
        YGNodeStyleSetFlexDirection(node, dir == "row" ? YGFlexDirectionRow : YGFlexDirectionColumn);
    }
    if (spec.contains("width")) {
        YGNodeStyleSetWidth(node, Number(spec.at("width")));
    }
    if (spec.contains("height")) {
        YGNodeStyleSetHeight(node, Number(spec.at("height")));
    }
    if (spec.contains("gap")) {
        YGNodeStyleSetGap(node, YGGutterAll, Number(spec.at("gap")));
    }
    if (spec.contains("padding")) {
        YGNodeStyleSetPadding(node, YGEdgeAll, Number(spec.at("padding")));
    }
    if (spec.contains("marginTop")) {
        YGNodeStyleSetMargin(node, YGEdgeTop, Number(spec.at("marginTop")));
    }
    if (spec.contains("grow")) {
        YGNodeStyleSetFlexGrow(node, Number(spec.at("grow")));
    }
    for (auto [key, edge] : {
             std::pair{"left",   YGEdgeLeft  },
             {"top",    YGEdgeTop   },
             {"right",  YGEdgeRight },
             {"bottom", YGEdgeBottom}
    }) {
        if (spec.contains(key)) {
            YGNodeStyleSetPositionType(node, YGPositionTypeAbsolute);
            YGNodeStyleSetPosition(node, edge, Number(spec.at(key)));
        }
    }
    if (!spec.contains("children")) {
        return;
    }
    const auto &children = spec.at("children");
    if (!children.is_array() || children.size() > 256) {
        throw std::runtime_error("invalid children");
    }
    for (const auto &child : children) {
        auto next = YGNodeNew();
        YGNodeInsertChild(node, next, YGNodeGetChildCount(node));
        Configure(tree, next, child, screen, depth + 1);
    }
}

const Json &ScreensOf(const Json &doc) {
    if (doc.at("version") != 1 || !doc.at("screens").is_object()) {
        throw std::runtime_error("expected version 1 menu layout");
    }
    return doc.at("screens");
}

Screens Resolve(const Json &doc, int width, int height) {
    Screens     result;
    const auto &screens = ScreensOf(doc);
    for (const auto &[screen, spec] : screens.items()) {
        Tree tree;
        Configure(tree, tree.root, spec, screen, 0);
        YGNodeCalculateLayout(tree.root, static_cast<float>(width), static_cast<float>(height), YGDirectionLTR);
        for (const auto &[owner, id, node] : tree.widgets) {
            float x = 0, y = 0;
            for (auto n = node; n; n = YGNodeGetParent(n)) {
                x += YGNodeLayoutGetLeft(n);
                y += YGNodeLayoutGetTop(n);
            }
            const Rect pos{static_cast<int>(std::round(x)), static_cast<int>(std::round(y)),
                           static_cast<int>(std::round(YGNodeLayoutGetWidth(node))),
                           static_cast<int>(std::round(YGNodeLayoutGetHeight(node)))};
            if (!result[owner].emplace(id, pos).second) {
                throw std::runtime_error("duplicate widget " + owner + "." + id);
            }
        }
    }
    return result;
}

void Update(const Json &doc, int width, int height) {
    // These are the original origins in the drawing/input code. Shipping a
    // different JSON layout must never redefine this coordinate system.
    using Origins = std::map<std::string, std::map<std::string, MenuTranslation, std::less<>>, std::less<>>;
    static const Origins origins{
        {"item",           {{"bag", {226, 24}}, {"question", {}}, {"questionTitle", {}}, {"questionItem", {}},
                            {"quantity", {}}, {"accept", {}}, {"decline", {}}, {"commands", {}}, {"commandTitle", {}}, {"commandHelp", {}}, {"inventory", {}}, {"summary", {}}, {"sort", {}},
                            {"categories", {}}, {"entries", {}}, {"controls", {}}, {"back", {}}}                                             },
        {"equipment",      {{"panel", {}}, {"preview", {}}, {"quick", {}}, {"weapons", {}}, {"ridepod", {}}}                                 },
        {"title",          {{"buttons", {}}}                                                },
        {"weapon_planner", {{"panel", {34, 46}}}                                            },
        {"shop",           {{"goods", {8, 90}}, {"quantity", {120, 90}}, {"name", {16, 18}}}},
        {"invention",      {{"recipe", {170, 40}}, {"album_button", {260, 280}},
                             {"cards", {}}, {"materials", {}}, {"ideas", {}}}            },
        {"georama",        {{"recipe", {100, 40}}}                                          },
        {"help",           {{"list", {88, 106}}, {"picture_hint", {35, 376}}}               },
        {"options",        {{"list", {86, 116}}}                                            },
        {"character",      {{"portraits", {}}}                                              },
        {"name_entry",     {{"keyboard", {16, 166}}, {"name", {256, 86}}}                   },
        {"picker_list",    {{"entries", {}}, {"popup", {}}, {"make", {}}, {"shop", {}}, {"repair", {}}, {"fish", {}}}},
        {"item_picker",    {{"panel", {120, 150}}}                                          },
        {"save",           {{"files", {20, 164}}}                                           },
        {"aquarium",       {{"title", {10, 6}}, {"fish_stats", {174, 2}}}                   },
        {"world_map",      {{"area_label", {30, 0}}}                                        },
        {"dungeon_map",    {{"rooms", {256, 208}}, {"title", {}}}                           },
        {"quest",          {{"list", {60, 54}}}                                             },
        {"scoop",          {{"list", {60, 54}}}                                             },
        {"pause",          {{"rows", {50, 40}}, {"desktop_rows", {36, 338}}}                },
    };
    auto bounds = Resolve(doc, width, height);
    auto offsets = bounds;
    for (auto &[screen, widgets] : offsets) {
        for (auto &[widget, pos] : widgets) {
            const auto group = origins.find(screen);
            if (group == origins.end() || !group->second.contains(widget)) {
                throw std::runtime_error("unknown widget " + screen + "." + widget);
            }
            const auto origin = group->second.at(widget);
            pos.x -= origin.x;
            pos.y -= origin.y;
        }
    }
    auto& state = CurrentLayout();
    state.bounds = std::move(bounds);
    state.offsets = std::move(offsets);
    state.width = width;
    state.height = height;
}
} // namespace

bool LoadMenuLayout(const std::filesystem::path &path) {
    auto& state = CurrentLayout();
    try {
        std::ifstream stream(path);
        auto          doc = Json::parse(stream);
        Update(doc, std::max(1, mgScreenWidth), std::max(1, mgScreenHeight));
        state.document = std::move(doc);
        state.loaded = true;
        return true;
    } catch (const std::exception &e) {
        std::fprintf(stderr, "menu layout: %s (%s)\n", path.string().c_str(), e.what());
        return false;
    }
}

void ResetMenuLayout() { CurrentLayout() = {}; }

static Rect Lookup(std::string_view screen, std::string_view widget, bool absolute) {
    auto& state = CurrentLayout();
    if (!state.loaded) {
        const char *file = std::getenv("DC2_MENU_LAYOUT");
        const char *base = SDL_GetBasePath();
        const auto  path = file && *file ? std::filesystem::path(file)
                                         : std::filesystem::path(base ? base : ".") / "ui" / "game-menus.json";
        state.loaded = true;
        LoadMenuLayout(path);
    }
    if (state.document.is_null()) {
        return {};
    }
    int width = std::max(1, mgScreenWidth), height = std::max(1, mgScreenHeight);
    if (width != state.width || height != state.height) {
        Update(state.document, width, height);
    }
    const auto &screens = absolute ? state.bounds : state.offsets;
    auto group = screens.find(screen);
    if (group == screens.end()) {
        return {};
    }
    auto location = group->second.find(widget);
    return location == group->second.end() ? Rect{} : location->second;
}

Rect MenuBounds(std::string_view screen, std::string_view widget) {
    return Lookup(screen, widget, true);
}

MenuTranslation MenuOffset(std::string_view screen, std::string_view widget) {
    const auto r = Lookup(screen, widget, false);
    return {r.x, r.y};
}
} // namespace dc2::ui
#else
namespace dc2::ui {
Rect MenuBounds(std::string_view, std::string_view) { return {}; }
MenuTranslation MenuOffset(std::string_view, std::string_view) { return {}; }

bool LoadMenuLayout(const std::filesystem::path &) { return false; }

void ResetMenuLayout() {}
} // namespace dc2::ui
#endif
