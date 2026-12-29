#include "menu_world.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <unordered_set>

#include "actionchara.hpp"
#include "dng_main.hpp"
#include "editloop.hpp"
#include "gfx/displaylist.hpp"
#include "mainloop.hpp"
#include "menuchr.hpp"
#include "menucommon.hpp"
#include "menudraw.hpp"
#include "menumain.hpp"
#include "menusys.hpp"
#include "mglib.hpp"
#include "object/world/town_control.hpp"
#include "render/renderer.hpp"
#include "stubs/editloop.hpp"
#include "subgame.hpp"

namespace menuworld {
namespace {

constexpr float kFrameAspect = 4.0f / 3.0f;
constexpr float kLayoutAspect = 16.0f / 9.0f;
constexpr float kOffLayout = -1000000.0f;
constexpr float kDefaultPanelSplit = 240.0f;
constexpr float kPanelFlipWidth = 40.0f;
constexpr float kHeldPointerOffset = 30.0f;

bool field_menu_open = false;
bool game_menu_open = false;

// Set while a cursor form draws, which places its pieces by the cursor's shift instead of a panel anchor.
bool drawing_cursor = false;

// Left edge of the area the Item page's panels spread to, in logical pixels: zero at 4:3, negative when wider.
float LayoutLeft() {
    const auto width = static_cast<float>(mgScreenWidth);
    const float edge = std::max(mgPortVisibleExtent().left, (width - width * kLayoutAspect / kFrameAspect) * 0.5f);
    if (!mgPortRendererReady()) {
        return edge;
    }
    // Invert the same pixel shift that the renderer applies to this panel.
    const gfx::UiAnchorScope page({.layer = gfx::UiLayer::Menu});
    const auto scene = gfx::GetLogicalMapping(gfx::kMainTarget);
    const auto ui = gfx::GetUiMapping(gfx::kMainTarget);
    if (!(ui.scale_x > 0.0f && scene.scale_x > 0.0f)) {
        return edge;
    }
    return std::round(edge * scene.scale_x + scene.offset_x - ui.offset_x) / ui.scale_x;
}

// The menu script keeps this destination while a form slides in or out.
std::optional<float> ActionX(const CMenuPosDataForm &form, const char *name) {
    if (form.action == nullptr) {
        return std::nullopt;
    }
    for (int i = 0; i < form.action_num; ++i) {
        const MENU_FORM_ACTION &action = form.action[i];
        if (action.move != nullptr && std::strncmp(action.name, name, sizeof(action.name)) == 0) {
            return action.move->x;
        }
    }
    return std::nullopt;
}

std::optional<float> InwardX(const CMenuPosDataForm &form) {
    return ActionX(form, "\x92\x86\x82\xD6");
}

// Logical x where the Item page's panels split between the left and right edges: the bag board's left edge.
float LayoutSplit() {
    return ItemPanelSplit(class_menu_item_info.item_board_form);
}

ItemRegion SelectedRegion() {
    switch (class_menu_item_info.key_arg_no) {
        case ITEM_MENU_PANEL_BAG: return ItemRegion::Bag;
        case ITEM_MENU_PANEL_CHARA:
        case ITEM_MENU_PANEL_WEAPON:
        case ITEM_MENU_PANEL_RIDEPOD:
        case ITEM_MENU_PANEL_MONSTER:
        case ITEM_MENU_PANEL_FISHING_ROD: return ItemRegion::Preview;
        default: return ItemRegion::Equipment;
    }
}

dc2::ui::MenuTranslation RegionOffset(ItemRegion region) {
    if (region == ItemRegion::Preview) return ItemModelOffset();
    if (region == ItemRegion::Bag) return dc2::ui::MenuOffset("item", "bag");
    return dc2::ui::MenuOffset("equipment", "panel");
}

int RegionSide(ItemRegion region) {
    const int offset = RegionOffset(region).x;
    if (!offset) return region == ItemRegion::Bag ? 1 : -1;
    const auto bounds = region == ItemRegion::Bag ? dc2::ui::MenuBounds("item", "bag")
                                                   : dc2::ui::MenuBounds("equipment", "panel");
    if (bounds.w > 0) return bounds.x + bounds.w / 2 >= mgScreenWidth / 2 ? 1 : -1;
    // Older layout mods may supply an offset without a width.
    const float board = LayoutSplit() + 2;
    const float centre = region == ItemRegion::Bag ? board + 16 + 120 : board * 0.5f;
    return centre + offset >= mgScreenWidth * 0.5f ? 1 : -1;
}

int SelectionSide() {
    return RegionSide(SelectedRegion());
}

// Entries of the last contiguous run of meshes keyed by keys, where the run ignores the entries between its meshes.
std::unordered_set<std::size_t> LastTrailingRun(const gfx::DisplayList                   &source,
                                                const std::unordered_set<gfx::InterpKey> &keys) {
    std::unordered_set<std::size_t> run;
    bool                            in_run = false;
    for (std::size_t index = source.entries.size(); index-- > 0;) {
        const auto *mesh = std::get_if<gfx::detail::MeshEntry>(&source.entries[index]);
        if (mesh == nullptr) {
            continue;
        }
        const bool trailing = mesh->record < source.records.size() && keys.contains(source.records[mesh->record].key);
        if (!trailing) {
            if (in_run) {
                break;
            }
            continue;
        }
        in_run = true;
        run.insert(index);
    }
    return run;
}

bool NamedForm(const CMenuPosDataForm &form, const char *name) {
    return form.name != nullptr && std::strcmp(form.name, name) == 0;
}

} // namespace

void BuildPlayerlessReplay(const gfx::DisplayList &source, const PlayerlessFilter &filter, gfx::TextureHandle clean,
                           gfx::DisplayList &replay) {
    replay.instance = source.instance;
    replay.serial = source.serial;
    replay.cameras = source.cameras;
    replay.scenes = source.scenes;
    replay.prog0_blocks = source.prog0_blocks;
    replay.palettes = source.palettes;
    replay.main_cleared = source.main_cleared;
    replay.needs_base = source.needs_base;
    replay.cut_generation = source.cut_generation;

    const std::unordered_set<std::size_t> trailing_run = LastTrailingRun(source, filter.trailing_run_keys);
    const bool                            has_outline = filter.outline_target != gfx::kNullTexture;
    // Whether the outline target holds draws since its last clear. The composites sample it, and sample nothing
    // once the player's meshes are the only draws it had.
    bool               outline_drawn = false;
    gfx::TextureHandle target = gfx::kMainTarget;
    replay.entries.reserve(source.entries.size() * 2 + 1);
    replay.records.reserve(source.records.size() * 2);
    const auto append = [&](const gfx::detail::Entry &entry) {
        // Both pictures belong to one menu capture. Their draws must not enter gameplay scene history.
        if (std::holds_alternative<gfx::detail::SceneBoundaryEntry>(entry)) {
            return;
        }
        auto &copy = replay.entries.emplace_back(entry);
        if (auto *mesh = std::get_if<gfx::detail::MeshEntry>(&copy)) {
            auto &record = replay.records.emplace_back(source.records[mesh->record]);
            mesh->record = static_cast<uint32_t>(replay.records.size() - 1);
            record.entry = static_cast<uint32_t>(replay.entries.size() - 1);
        }
    };
    for (std::size_t index = 0; index < source.entries.size(); ++index) {
        const gfx::detail::Entry &entry = source.entries[index];
        if (const auto *mesh = std::get_if<gfx::detail::MeshEntry>(&entry)) {
            const bool player = mesh->record < source.records.size() &&
                                filter.keys.contains(source.records[mesh->record].key);
            if (player || trailing_run.contains(index)) {
                continue;
            }
            if (has_outline && target == filter.outline_target) {
                outline_drawn = true;
            }
        } else if (const auto *draw = std::get_if<gfx::detail::Draw2DEntry>(&entry)) {
            if (draw->interpolation.key == kPlayerEffectKey) {
                continue;
            }
            if (has_outline && draw->binding.texture == filter.outline_target && !outline_drawn) {
                continue;
            }
            if (has_outline && draw->target == filter.outline_target) {
                outline_drawn = true;
            }
        } else if (const auto *target_entry = std::get_if<gfx::detail::TargetEntry>(&entry)) {
            target = target_entry->target;
        } else if (std::holds_alternative<gfx::detail::ClearEntry>(entry)) {
            if (has_outline && target == filter.outline_target) {
                outline_drawn = false;
            }
        } else if (std::holds_alternative<gfx::detail::ReadDepthEntry>(entry)) {
            continue;
        }
        append(entry);
    }
    const gfx::Rect frame{.x = 0, .y = 0, .w = mgScreenWidth, .h = mgScreenHeight};
    replay.entries.emplace_back(gfx::detail::CopyEntry{.kind = gfx::detail::CopyEntry::Blit,
                                                       .src = gfx::kMainTarget,
                                                       .src_rect = frame,
                                                       .dst = clean,
                                                       .dst_rect = frame,
                                                       .filter = gfx::Filter::Linear});
    for (const auto &entry : source.entries) {
        append(entry);
    }
}

void MenuOpening(const MENU_INIT_ARG *arg) {
    game_menu_open = arg != nullptr;
    if (arg == nullptr || SubGameRunning()) {
        return;
    }
    const bool town = arg->open_type == MENU_OPEN_MAIN_TOWN && PortTownLoopMode == EDIT_LOOP_WALK_MENU;
    const bool dungeon = arg->open_type == MENU_OPEN_MAIN_DUNGEON && DngStatus.mode == DNG_STATUS_MENU;
    field_menu_open = town || dungeon;
}

void MenuClosed() {
    game_menu_open = false;
    field_menu_open = false;
}

gfx::UiLayer PointerLayer() {
    return game_menu_open || GetNowLoopNo() == LOOP_TITLE ? gfx::UiLayer::Menu : gfx::UiLayer::Automatic;
}

bool ItemPage() {
    return field_menu_open && MenuCommonInfo != nullptr && MenuCommonInfo->now_mode == MENU_MODE_ITEM &&
           class_menu_item_info.sub_menu == MENU_ITEM_SUB_MENU_NONE;
}

namespace {
bool ItemLayoutVisible() {
    if (!MenuCommonInfo || class_menu_item_info.sub_menu != MENU_ITEM_SUB_MENU_NONE) return false;
    if (MenuCommonInfo->now_mode == MENU_MODE_ITEM) return true;
#ifdef KZ_PORT_RASTER_ONLY
    // The root also draws the first entrance sample and the last exit samples.
    const int frame_mode = GetMenuMainFrameBackdropMode();
    return (MenuCommonInfo->now_mode == MENU_MODE_MAIN_TOWN || MenuCommonInfo->now_mode == MENU_MODE_MAIN_DUNGEON) &&
           (frame_mode == MENU_MAIN_FRAME_SLIDE_LEFT || frame_mode == MENU_MAIN_FRAME_SLIDE_BACK);
#else
    return false;
#endif
}

bool BagForm(const CMenuPosDataForm &form) {
    return &form == class_menu_item_info.item_board_form || &form == class_menu_item_info.money_form ||
           &form == MenuMesForm[0];
}

struct BagTravel {
    float aspect = kLayoutAspect;
    float local_adjustment = 0;
    float anchor_shift = 0;
};

// The resting spread stops at 16:9. Carry the panel's clipping frame through
// any wider margin as it moves, then let it leave through the physical edge.
BagTravel WideBagTravel(const CMenuPosDataForm &form) {
    BagTravel travel;
    const auto extent = mgPortVisibleExtent();
    const float margin = (extent.right - extent.left - mgScreenWidth * kLayoutAspect / kFrameAspect) * 0.5f;
    if (margin <= 0 || !mgPortRendererReady()) return travel;
    const auto rest = InwardX(form);
    const auto parked = ActionX(form, "\x8A\x4F\x82\xD6");
    if (!rest || !parked || *parked <= *rest || form.x <= *rest) return travel;
    const gfx::UiAnchorScope layer({.layer = gfx::UiLayer::Menu});
    const auto scene = gfx::GetLogicalMapping(gfx::kMainTarget);
    const auto ui = gfx::GetUiMapping(gfx::kMainTarget);
    if (ui.scale_x <= 0 || scene.scale_x <= 0) return travel;
    const float scene_per_ui = ui.scale_x / scene.scale_x;
    const float margin_ui = margin / scene_per_ui;
    const float displacement = form.x - *rest;
    const float fraction = std::clamp(displacement / (*parked - *rest), 0.0f, 1.0f);
    const float extra = fraction * margin_ui;
    const float carried = std::min(displacement + extra, margin_ui);
    travel.aspect += 2.0f * carried * scene_per_ui * kFrameAspect / mgScreenWidth;
    travel.local_adjustment = carried - extra;
    travel.anchor_shift = -carried;
    return travel;
}

dc2::ui::MenuTranslation PanelOffset(const CMenuPosDataForm &form, ItemRegion region) {
    auto offset = RegionOffset(region);
    if (offset.x && RegionSide(region) != (region == ItemRegion::Bag ? 1 : -1)) {
        // The script moves the stock bag off the right edge. A bag on the
        // left must enter and leave through the left edge with the same timing.
        if (const auto rest = InwardX(form)) {
            const auto travel = region == ItemRegion::Bag ? WideBagTravel(form) : BagTravel{};
            offset.x += static_cast<int>(std::round(2.0f * (*rest - form.x) + travel.local_adjustment));
        }
    }
    return offset;
}
} // namespace

dc2::ui::MenuTranslation ItemFormOffset(const CMenuPosDataForm &form) {
    if (!ItemLayoutVisible()) return {};
    if (BagForm(form)) return PanelOffset(form, ItemRegion::Bag);
    for (const auto *page : class_menu_item_info.view_form) {
        if (page == &form) {
            return PanelOffset(form, ItemRegion::Equipment);
        }
    }
    return {};
}

dc2::ui::MenuTranslation ItemModelOffset() {
    if (!MenuCommonInfo || MenuCommonInfo->now_mode != MENU_MODE_ITEM ||
        class_menu_item_info.sub_menu != MENU_ITEM_SUB_MENU_NONE) return {};
    auto panel = dc2::ui::MenuOffset("equipment", "panel");
    const auto preview = dc2::ui::MenuOffset("equipment", "preview");
    return {panel.x + preview.x, panel.y + preview.y};
}

ItemDrawScope::ItemDrawScope() {
    if (ItemPage() && menu_debug_flag == 0) {
        const float split = LayoutSplit();
        anchor.emplace(gfx::UiAnchor{.left_until = split, .right_from = split, .scissor = true, .max_aspect = kLayoutAspect});
    }
}

float ItemPanelSplit(const CMenuPosDataForm *board) {
    if (board != nullptr) {
        if (const auto inward_x = InwardX(*board); inward_x && *inward_x > 0.0f && *inward_x < mgScreenWidth) {
            return *inward_x - 2.0f;
        }
    }
    return kDefaultPanelSplit;
}

int ItemPanelSide(const CMenuPosDataForm &form, float split) {
    if (&form == class_menu_item_info.item_board_form || &form == class_menu_item_info.money_form ||
        &form == MenuMesForm[0]) {
        return RegionSide(ItemRegion::Bag);
    }
    for (const CMenuPosDataForm *view : class_menu_item_info.view_form) {
        if (&form == view) {
            return RegionSide(ItemRegion::Equipment);
        }
    }
    if (form.dtype == MENUFORM_DTYPE_INFOCUR || &form == MenuMesForm[3]) return RegionSide(ItemRegion::Equipment);
    const float x = InwardX(form).value_or(form.x);
    return x >= split - kPanelFlipWidth ? 1 : -1;
}

bool ScreenWideForm(const CMenuPosDataForm &form) {
    for (int i = 0; i < form.parts_num; ++i) {
        const MENUFORMPARTS_TYPE &part = form.parts[i];
        if (part.active && part.draw_flag && part.w >= mgScreenWidth) {
            return true;
        }
    }
    return false;
}

bool RootChromeUnanchored(const CMenuPosDataForm &form) {
    if (form.name == nullptr) {
        return false;
    }
    if (std::strcmp(form.name, "areaboard") == 0 || std::strcmp(form.name, "timeboard") == 0 ||
        std::strcmp(form.name, "msg1") == 0 || std::strcmp(form.name, "mi00") == 0) {
        return true;
    }
    return form.name[0] == 'm' && form.name[1] == 'i' && form.name[2] >= '0' && form.name[2] <= '9' &&
           form.name[3] == '\0';
}

std::optional<gfx::UiAnchor> FormAnchor(const CMenuPosDataForm &form) {
    // The frame and its lens track the world capture. Spectrumise's dimmer shades the entire page.
    if (form.dtype == MENUFORM_DTYPE_MAINFRM || form.dtype == MENUFORM_DTYPE_MAINIMG || NamedForm(form, "SPEFADE")) {
        return gfx::UiAnchor{.layer = gfx::UiLayer::Backdrop};
    }
    if (field_menu_open && ItemLayoutVisible() && BagForm(form)) {
        const int side = RegionSide(ItemRegion::Bag);
        const float aspect = side < 0 ? WideBagTravel(form).aspect : kLayoutAspect;
        return gfx::UiAnchor::Side(side, 0, true, aspect);
    }
    if (!ItemPage()) return std::nullopt;
    if (RootChromeUnanchored(form) || ScreenWideForm(form)) {
        return gfx::UiAnchor{};
    }
    // The command popup moves with the panel of the item it is for.
    if (class_menu_item_info.mode != MENU_ASK_MODE_NONE && &form == class_menu_item_info.ask_para.form) {
        return gfx::UiAnchor::Side(SelectionSide(), 0, true, kLayoutAspect);
    }
    return gfx::UiAnchor::Side(ItemPanelSide(form, LayoutSplit()), 0, true, kLayoutAspect);
}

std::optional<gfx::UiAnchor> SelectionAnchor() {
    if (!ItemPage() || drawing_cursor) {
        return std::nullopt;
    }
    return gfx::UiAnchor::Side(SelectionSide(), 0, true, kLayoutAspect);
}

bool CursorDrawing() {
    return drawing_cursor;
}

CursorDrawScope::CursorDrawScope() {
    drawing_cursor = true;
}

CursorDrawScope::~CursorDrawScope() {
    drawing_cursor = false;
}

bool CursorForm(const CMenuPosDataForm &form) {
    if (!ItemPage()) {
        return false;
    }
    return &form == MenuCommonInfo->cursor_form || NamedForm(form, "cursor0") || NamedForm(form, "cur_waku0");
}

bool CursorShown() {
    if (!ItemPage()) {
        return true;
    }
    if (!GetMenuMainFrameEndFlag()) {
        return false;
    }
    // A panel still sliding in runs its action; the character pages keep theirs running, so they are not waited on.
    for (int i = 0; i < MenuPosData->form_num; ++i) {
        const CMenuPosDataForm *form = MenuPosData->GetFormInfo(i);
        if (form == nullptr || !form->active || !form->draw_flag || CursorForm(*form)) {
            continue;
        }
        const bool view_page =
            std::find(std::begin(class_menu_item_info.view_form), std::end(class_menu_item_info.view_form), form) !=
            std::end(class_menu_item_info.view_form);
        if (!view_page && form->action_state == MENUFORM_ACTION_STATE_RUN) {
            return false;
        }
    }
    return true;
}

float CursorFrameShift() {
    // The build-up list is drawn with the left panels, and its hand sits near the split, where the eased shift
    // would carry it far right of its row. It takes the selection's side, as the pointer does (RetailPointerX).
    if (class_menu_item_info.mode == MENU_ASK_MODE_EXTEND && class_menu_item_info.ask_para.ask_mode == MENU_ITEM_EXTEND_BUILD_UP) {
        return SelectionSide() > 0 ? -LayoutLeft() : LayoutLeft();
    }
    // The selection frame's x tweens with the selection, so one shift keeps the hand and the frame together.
    const CMenuPosDataForm *frame = MenuPosData->GetFormInfo(const_cast<char *>("cur_waku0"));
    if (frame == nullptr) {
        frame = MenuCommonInfo->cursor_form;
    }
    if (!frame) return 0.0f;
    const auto region = SelectedRegion();
    const int authored_side = region == ItemRegion::Bag ? 1 : -1;
    return CursorShift(frame->x - RegionOffset(region).x) * RegionSide(region) * authored_side;
}

float CursorShift(float x) {
    // Matches the sides ItemPanelSide gives the panels: the left panels' shift up to the flip, the right's from the split.
    const float shift = LayoutLeft();
    const float split = LayoutSplit();
    const float flip = split - kPanelFlipWidth;
    if (x <= flip) {
        return shift;
    }
    if (x >= split) {
        return -shift;
    }
    return std::lerp(shift, -shift, (x - flip) / kPanelFlipWidth);
}

float RetailPointerX(float x) {
    if (!ItemPage()) {
        return x;
    }
    const float shift = LayoutLeft();
    if (class_menu_item_info.mode != MENU_ASK_MODE_NONE) {
        return SelectionSide() > 0 ? x + shift : x - shift;
    }
    const bool holding = MenuCommonInfo != nullptr && MenuCommonInfo->have_item.item_no > 0;
    return SpreadPointerX(x, shift, LayoutSplit(), holding);
}

float ItemRegionShift(ItemRegion region) {
    if (!ItemPage()) return 0.0f;
    const int side = RegionSide(region);
    float shift = -side * LayoutLeft();
    if (region == ItemRegion::Bag && side < 0 && class_menu_item_info.item_board_form) {
        shift += WideBagTravel(*class_menu_item_info.item_board_form).anchor_shift;
    }
    return shift;
}

bool ItemLensOnRight() {
    return MenuCommonInfo && MenuCommonInfo->now_mode == MENU_MODE_ITEM &&
           class_menu_item_info.sub_menu == MENU_ITEM_SUB_MENU_NONE &&
           RegionSide(ItemRegion::Equipment) > 0;
}

float SpreadPointerX(float x, float shift, float split, bool holding) {
    // The view pages move whole with the left spread right up to the split, so a part in the band where the
    // retail cursor eases across (Max's second weapon) is hit where it is drawn. The bag moves with the right.
    if (x < split + shift) {
        return x - shift;
    }
    if (x >= split - shift) {
        return x + shift;
    }
    // The gap the spread opens beside the bag: its first column while an item is held, so it stays by the
    // pointer, and nothing otherwise.
    return holding ? split + kHeldPointerOffset : kOffLayout;
}

float SpreadX(float retail_x) {
    if (!ItemPage()) {
        return retail_x;
    }
    if (class_menu_item_info.mode != MENU_ASK_MODE_NONE) {
        return SelectionSide() > 0 ? retail_x - LayoutLeft() : retail_x + LayoutLeft();
    }
    return retail_x + CursorFrameShift();
}

} // namespace menuworld
