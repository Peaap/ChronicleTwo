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

// Set while a cursor form draws, which places its pieces by the cursor's shift instead of a panel anchor.
bool drawing_cursor = false;

// Left edge of the area the Item page's panels spread to, in logical pixels: zero at 4:3, negative when wider.
float LayoutLeft() {
    const auto width = static_cast<float>(mgScreenWidth);
    return std::max(mgPortVisibleExtent().left, (width - width * kLayoutAspect / kFrameAspect) * 0.5f);
}

// The menu script keeps this destination while a form slides in or out.
std::optional<float> InwardX(const CMenuPosDataForm &form) {
    constexpr char k_inward_action[] = "\x92\x86\x82\xD6";
    if (form.action == nullptr) {
        return std::nullopt;
    }
    for (int i = 0; i < form.action_num; ++i) {
        const MENU_FORM_ACTION &action = form.action[i];
        if (action.move != nullptr && std::strncmp(action.name, k_inward_action, sizeof(action.name)) == 0) {
            return action.move->x;
        }
    }
    return std::nullopt;
}

// Logical x where the Item page's panels split between the left and right edges: the bag board's left edge.
float LayoutSplit() {
    return ItemPanelSplit(class_menu_item_info.item_board_form);
}

// Side the selection and the command popup move with: -1 the character's panels, 1 the bag.
int SelectionSide() {
    return class_menu_item_info.key_arg_no == ITEM_MENU_PANEL_BAG ? 1 : -1;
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
    if (arg == nullptr || SubGameRunning()) {
        return;
    }
    const bool town = arg->open_type == MENU_OPEN_MAIN_TOWN && PortTownLoopMode == EDIT_LOOP_WALK_MENU;
    const bool dungeon = arg->open_type == MENU_OPEN_MAIN_DUNGEON && DngStatus.mode == DNG_STATUS_MENU;
    field_menu_open = town || dungeon;
}

void MenuClosed() {
    field_menu_open = false;
}

bool ItemPage() {
    return field_menu_open && MenuCommonInfo != nullptr && MenuCommonInfo->now_mode == MENU_MODE_ITEM &&
           class_menu_item_info.sub_menu == MENU_ITEM_SUB_MENU_NONE;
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
    if (&form == class_menu_item_info.item_board_form || &form == class_menu_item_info.money_form) {
        return 1;
    }
    for (const CMenuPosDataForm *view : class_menu_item_info.view_form) {
        if (&form == view) {
            return -1;
        }
    }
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
    if (!ItemPage()) {
        return std::nullopt;
    }
    // The main frame keeps the root menu's placement, its backdrop widened past the frame, while the orb moves it.
    const bool main_chrome = form.dtype == MENUFORM_DTYPE_MAINFRM || form.dtype == MENUFORM_DTYPE_MAINIMG;
    // A screen-wide overlay, such as the dimmer behind Spectrumise's result (SPEFADE), covers both sides at once.
    if (main_chrome || RootChromeUnanchored(form) || ScreenWideForm(form)) {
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
    return frame != nullptr ? CursorShift(frame->x) : 0.0f;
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
