#include "ui/item_picker.hpp"
#include "menu_mouse_item.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "gamepad.hpp"
#include "gfx/gfx.hpp"
#include "mainloop.hpp"
#include "menu_world.hpp"
#include "menuaqua.hpp"
#include "menuchr.hpp"
#include "menucls1.hpp"
#include "menucommon.hpp"
#include "menudraw.hpp"
#include "menumain.hpp"
#include "menusys.hpp"
#include "object/menu/inventory_browser.hpp"
#include "mglib.hpp"
#include "object/menu/weapon_build_up_layout.hpp"
#include "render/renderer.hpp"
#include "snd_mngr.hpp"
#include "userdata.hpp"

namespace menumouse {
bool Rect::Contains(Point p) const {
    return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h;
}

Target PickerHit(Point p, Rect clip, int count) {
    const int row = picker::Hit({int(clip.x),int(clip.y),int(clip.w),int(clip.h)},p.x,p.y);
    return row >= 0 && row < count ? Target{ITEM_MENU_PANEL_BAG,row} : Target{};
}

int ScrollTop(int top, int count, int visible_rows, float wheel) {
    if (!std::isfinite(wheel) || !wheel) return top;
    const int delta = int(std::clamp(std::abs(wheel),1.f,24.f));
    return std::clamp(top + (wheel > 0 ? -delta : delta), 0, std::max(0,count-visible_rows));
}

bool VisibleRow(int cursor, int top, int visible_rows) {
    return cursor >= top && cursor < top + visible_rows;
}

Point FormPoint(CMenuPosDataForm *form, const char *part) {
    Point p;
    form->GetPutPosXY(const_cast<char *>(part), p.x, p.y);
    return p;
}

Rect ItemBoardClip(CMenuPosDataForm *board) {
    const Point p = FormPoint(board);
    const auto r = picker::Bounds(std::lround(p.x), std::lround(p.y));
    return {float(r.x),float(r.y),float(r.w),float(r.h)};
}

Target WheelTarget(Point p, Rect clip, int top, int count, int cursor) {
    const auto hit = PickerHit(p, clip, count - top);
    if (!count) return {};
    return {ITEM_MENU_PANEL_BAG,hit ? top + hit.cursor : std::clamp(cursor,top,std::min(count,top+picker::rows)-1)};
}

int BagHit(Point p, CMenuPosDataForm *form, int count) {
    if (!form || !form->draw_flag) return -1;
    const auto hit = PickerHit(p, ItemBoardClip(form), count - picker::board.top);
    return hit ? picker::board.At(picker::board.top + hit.cursor) : -1;
}

void Gesture::Reset() { *this = {}; }

Action Gesture::Update(const Take &take, Point p, Target hit, bool can_pick_up, bool holding) {
    if (!take.pointing) {
        Reset();
        return Action::None;
    }
    if (take.pressed & 2) {
        Reset();
        return Action::Cancel;
    }
    if (release_pending) {
        Reset();
        return holding ? (hit ? Action::Drop : Action::Cancel) : Action::None;
    }
    if (take.pressed & 1) {
        if (holding) {
            return hit ? Action::Drop : Action::None;
        }
        if (hit && can_pick_up) {
            pending = true;
            source = hit;
            origin = p;
        } else {
            return hit ? Action::Click : Action::None;
        }
    }
    if (pending) {
        const float dx = p.x - origin.x;
        const float dy = p.y - origin.y;
        if (dx * dx + dy * dy >= 16) {
            pending = false;
            dragging = true;
            release_pending = (take.released & 1) != 0;
            return Action::PickUp;
        }
        if (take.released & 1) {
            const bool click = hit == source;
            Reset();
            return click ? Action::Click : Action::None;
        }
    }
    if (dragging && (take.released & 1)) {
        Reset();
        return holding ? (hit ? Action::Drop : Action::Cancel) : Action::None;
    }
    return Action::None;
}
} // namespace menumouse

namespace {
using namespace menumouse;
Pointer       pointer;
Gesture       gesture;
bool          menu_open = false, finish_drop = false;
int           synthetic = 0;
CMenuKeyFunc *owner = nullptr;
int           view = -1;

bool ItemPage() {
    return MenuPosData && MenuCommonInfo && MenuCommonInfo->now_mode == MENU_MODE_ITEM &&
           class_menu_item_info.sub_menu == MENU_ITEM_SUB_MENU_NONE &&
           class_menu_item_info.next_sub_menu == MENU_ITEM_SUB_MENU_NONE;
}

bool PadActive() {
    // These are the real pad/keyboard values: synthetic presses are independent.
    return GamePad__2.pad[0].button != 0;
}



// The 3D models are placed in world space rather than by a form part. A model
// target spans from its page's retail cursor part down to the page's lower parts.
// 180 units is the character model's width (see Hit). From the left panel's
// parts it ends at x 188 to 208 in every layout, short of the bag at x 242.
Rect ModelArea(float left, float top, float bottom) { return {.x = left, .y = top, .w = 180, .h = bottom - top}; }

// The ridepod and monster pages: the model stands right of chr_cur, above the name.
Target PartnerHit(CMenuItemInfo &menu, Point p) {
    const bool robo = menu.view_mode == MENU_ITEM_VIEW_ROBO;
    auto      *form = menu.view_form[robo ? 3 : 4];
    if (!form || !form->draw_flag || !MenuMouseFindPart(form, "chr_cur")) {
        return {};
    }
    // The left edge is the Ridepod's first part slot (c_w0, 16 left of the form).
    // The top is 64 above chr_cur, where the rider's head reaches. The bottom is
    // the name row's top (name, 14 to 16 above the form), above the part slots.
    const Point cursor = FormPoint(form, "chr_cur");
    const Point origin = FormPoint(form);
    const auto offset = menuworld::ItemFormOffset(*form);
    const auto model = menuworld::ItemModelOffset();
    if (ModelArea(origin.x - offset.x + model.x - 16, cursor.y - 64, origin.y - offset.y + model.y - 16).Contains(p)) {
        return {.panel = robo ? ITEM_MENU_PANEL_RIDEPOD : ITEM_MENU_PANEL_MONSTER, .cursor = 0};
    }
    return {};
}

// Max's bait slot is drawn, and reachable by the retail cursor, only with a rod equipped.
Target BaitHit(CMenuItemInfo &menu, CMenuPosDataForm *form, Point p) {
    if (menu.view_mode != MENU_ITEM_VIEW_MAX || menu.sub_view != 0) {
        return {};
    }
    // Monica's page has no esa0 part.
    auto *bait = MenuMouseFindPart(form, "esa0");
    auto *user = GetUserDataMan();
    if (!bait || !bait->draw_flag || !user || !user->GetActiveEsa()) {
        return {};
    }
    // The bait icon is drawn at its part's size (24x30), smaller than the 28x35
    // item icons. Include the same 4-unit margin around it.
    const Point q = FormPoint(form, "esa0");
    return Rect{.x = q.x - 4, .y = q.y - 4, .w = bait->w + 8, .h = bait->h + 8}.Contains(p) ? Target{.panel = ITEM_MENU_PANEL_FISHING_BAIT, .cursor = 0} : Target{};
}

Target Hit(CMenuItemInfo &menu, Point p, Point model_point) {
    if (menu.view_mode == MENU_ITEM_VIEW_WEAPON || menu.view_mode == MENU_ITEM_VIEW_FISHING_ROD) {
        auto *form = menu.view_form[menu.view_mode == MENU_ITEM_VIEW_WEAPON ? 2 : 5];
        if (!form || !form->draw_flag) {
            return {};
        }
        const int panel = menu.view_mode == MENU_ITEM_VIEW_WEAPON ? ITEM_MENU_PANEL_WEAPON_STATS : ITEM_MENU_PANEL_FISHING_ROD_STATS;
        const int stats = menu.view_mode == MENU_ITEM_VIEW_WEAPON ? 10 : 5;
        for (int i = 0; i < stats; ++i) {
            const std::string name = "index" + std::to_string(i);
            auto             *part = MenuMouseFindPart(form, name.c_str());
            if (!part || !part->draw_flag) {
                continue;
            }
            constexpr const char *values[] = {"st0", "st1", "el0", "el1", "el2", "el3", "el4", "el5", "el6", "el7"};
            const Point           q = FormPoint(form, part->name);
            float                 width = part->w > 0 ? part->w : 60;
            if (auto *value = MenuMouseFindPart(form, values[i])) {
                const Point v = FormPoint(form, value->name);
                width = std::max(width, v.x + value->w - q.x);
            }
            // Include the label, value and their shared board's small padding.
            if (Rect{.x = q.x - 2, .y = q.y - 2, .w = width + 4, .h = (part->h > 0 ? part->h : 18) + 4}.Contains(p)) {
                return {.panel = panel, .cursor = i};
            }
        }
        // The model turns above the parameter board, right of the retail hand at
        // chrpos. The top is 112 above chrpos: the bag's first row on the weapon
        // page. The bottom stops 20 above the board, at the durability bar (hpbar).
        if (MenuMouseFindPart(form, "chrpos")) {
            const Point cursor = FormPoint(form, "chrpos");
            const Point board = FormPoint(form);
            const float board_y = board.y + menuworld::ItemModelOffset().y - menuworld::ItemFormOffset(*form).y;
            if (ModelArea(cursor.x - 8, cursor.y - 112, board_y - 20).Contains(model_point)) {
                return {.panel = menu.view_mode == MENU_ITEM_VIEW_WEAPON ? ITEM_MENU_PANEL_WEAPON : ITEM_MENU_PANEL_FISHING_ROD, .cursor = 0};
            }
        }
        return {};
    }
    if (menu.view_mode == MENU_ITEM_VIEW_ROBO || menu.view_mode == MENU_ITEM_VIEW_MONSTER) {
        if (const Target target = PartnerHit(menu, model_point)) {
            return target;
        }
    }
    if (menu.view_mode != MENU_ITEM_VIEW_MAX && menu.view_mode != MENU_ITEM_VIEW_MONICA) {
        return {};
    }
    if (menu.sub_view < 0 || menu.sub_view >= 2) return {};
    auto *form = menu.view_form[menu.sub_view];
    if (!form || !form->draw_flag) {
        return {};
    }
    // The model occupies the space between the active items and the weapons.
    Point active = FormPoint(form, "c_i0");
    Point weapon = FormPoint(form, "c_w0");
    const auto offset = menuworld::ItemFormOffset(*form);
    const auto model = menuworld::ItemModelOffset();
    if (Rect{.x = active.x - offset.x + model.x + 20, .y = active.y - offset.y + model.y + 48,
             .w = 180, .h = weapon.y - active.y - 62}.Contains(model_point)) {
        return {.panel = ITEM_MENU_PANEL_CHARA, .cursor = 0};
    }
    return {};
}

void Select(CMenuItemInfo &menu, CMenuKeyFunc &keys, Target target) {
    if (!target || target.panel >= ITEM_MENU_PANEL_NUM) return;
    if (target.panel == ITEM_MENU_PANEL_BAG) {
        if (target.cursor >= MENU_BAG_PLACE_MAX) return;
        inventory_browser::FocusPlace(target.cursor);
    }
    if (menu.key_arg_no == target.panel && keys.cursor == target.cursor) return;
    // KeyStepLocal sounds a cursor that differs from the tick's saved one; the same index on another panel needs its own.
    if (menu.key_arg_no != target.panel && target.cursor == keys.save_cursor) {
        MenuMouseCursorSound();
    }
    menu.key_arg_no = target.panel;
    keys.cursor = target.cursor;
    keys.top_line = 0;
    keys.key_input = true;
}

Point Start(CMenuItemInfo &menu, CMenuKeyFunc &keys) {
    if (menu.mode == MENU_ASK_MODE_ITEM_COMMAND && menu.ask_para.mes_no >= 0 && menu.ask_para.mes_no < 9) {
        auto *message = MenuDCMsg[menu.ask_para.mes_no];
        if (message && message->GetMsgCursor() >= 0) {
            int dx = 0;
            int dy = 0;
            message->CalcCenteringXY(&dx, &dy);
            return {.x = message->text_x + message->draw_off_x + dx + message->text_w * 0.5f,
                    .y = message->text_y + message->draw_off_y + dy + (message->GetMsgCursor() + 0.5f) * message->font_h};
        }
    }
    Point p{.x = 256, .y = 240};
    if (keys.cursor_form) {
        p = FormPoint(keys.cursor_form, "cursor0");
        p.x += 26;
        p.y += 14;
    }
    return p;
}

Take TakePointer() {
    const auto &sample = MenuMouseTake();
    // Hit tests use the retail layout, so the pointer moves back the way its spread panel moved.
    pointer.pos = {.x = menuworld::RetailPointerX(sample.x), .y = sample.y};
    pointer.pointing = sample.pointing;
    return {.pointing = sample.pointing, .moved = sample.moved || sample.clicked != 0 || sample.wheel != 0, .pressed = sample.clicked, .released = sample.released, .held = sample.held, .wheel = sample.wheel};
}

void Commands(CMenuItemInfo &menu, const Take &take) {
    gesture.Reset();
    if (take.pressed & 2) {
        synthetic = PAD_CIRCLE;
        return;
    }
    if (!take.pointing || menu.step != 0 || !menu.ask_para.form ||
        menu.ask_para.mes_no < 0 || menu.ask_para.mes_no >= 9) {
        return;
    }
    auto *message = MenuDCMsg[menu.ask_para.mes_no];
    if (!message || !menu.ask_para.form->draw_flag) {
        return;
    }
    const auto rows = MenuMouseMessageRows(*message, menu.ask_para.cmd_num);
    const int  row = MenuMouseHit(rows, pointer.pos.x, pointer.pos.y);
    if (row >= 0 && take.moved && row != message->GetMsgCursor()) {
        message->SetMsgCursor(row);
        MenuMouseCursorSound();
    }
    if (row >= 0 && (take.pressed & 1)) {
        synthetic = PAD_CROSS;
    }
}

void Question(CMenuItemInfo &menu, CMenuKeyFunc &keys, const Take &take) {
    gesture.Reset();
    if (take.pressed & 2) {
        synthetic = PAD_CIRCLE;
        return;
    }
    if (!take.pointing) {
        return;
    }
    if (menu.mode == MENU_ASK_MODE_EXTEND && menu.ask_para.ask_mode == MENU_ITEM_EXTEND_BUILD_UP) {
        // The planner stays centered while the underlying weapon and item panels spread.
        auto sample = MenuMouseTake();
        namespace plan = weapon_build_up::layout;
        const bool click = (take.pressed & 1) != 0;
        if (menu.step == plan::menu_step) {
            const auto origin = dc2::ui::MenuOffset("weapon_planner", "panel");
            sample.x -= origin.x;
            sample.y -= origin.y;
            const bool tree = MenuWeaponPlanShowsTree();
            const bool tracking = MenuWeaponPlanTracking();
            const auto &previous = tree ? plan::tree_left_button : plan::previous_stage_button;
            const auto &next = tree ? plan::tree_right_button : plan::next_stage_button;
            if (click && plan::close_button.Contains(sample.x, sample.y)) {
                synthetic = LanguageCode > 0 ? PAD_CIRCLE : PAD_CROSS;
            } else if (click && plan::toggle_view_button.Contains(sample.x, sample.y)) {
                synthetic = PAD_TRIANGLE;
            } else if (click && !tree && plan::track_button.Contains(sample.x, sample.y)) {
                synthetic = LanguageCode > 0 ? PAD_CROSS : PAD_CIRCLE;
            } else if (tracking) {
                if (click && plan::route_left.Contains(sample.x, sample.y)) synthetic = PAD_LEFT;
                else if (click && plan::route_right.Contains(sample.x, sample.y)) synthetic = PAD_RIGHT;
                else if (take.wheel != 0) synthetic = take.wheel > 0 ? PAD_LEFT : PAD_RIGHT;
            } else if (click && previous.Contains(sample.x, sample.y)) {
                synthetic = PAD_LEFT;
            } else if (click && next.Contains(sample.x, sample.y)) {
                synthetic = PAD_RIGHT;
            } else if (tree) {
                if (plan::tree_view.Contains(sample.x, sample.y)) {
                    if (take.wheel != 0) {
                        synthetic = take.wheel > 0 ? PAD_UP : PAD_DOWN;
                    } else if (click) {
                        MenuSelectWeaponPlanTreeNode(sample.x, sample.y);
                    }
                }
            } else if (plan::targets.Contains(sample.x, sample.y)) {
                if (take.wheel != 0) {
                    synthetic = take.wheel > 0 ? PAD_UP : PAD_DOWN;
                } else if (click) {
                    const int row = static_cast<int>((sample.y - plan::targets.y) / plan::target_row_height);
                    if (row < plan::visible_targets) {
                        MenuSelectWeaponPlanTargetRow(row);
                    }
                }
            }
            return;
        }
        if (menu.step == 0 && click && plan::open_button.Contains(sample.x, sample.y)) {
            synthetic = PAD_SQUARE;
            return;
        }
    }
    auto *quantity = keys.how_much_form;
    if (quantity && quantity->draw_flag) {
        // The quantity board repositions its parts above or below the hand.
        // Use those parts rather than assuming which side has room.
        Point up = FormPoint(quantity, "up");
        Point down = FormPoint(quantity, "down");
        Rect  area{.x = std::min(up.x, down.x) - 12, .y = std::min(up.y, down.y) - 12, .w = std::abs(up.x - down.x) + 48, .h = std::abs(up.y - down.y) + 48};
        if (area.Contains(pointer.pos)) {
            if (take.wheel != 0) {
                synthetic = take.wheel > 0 ? PAD_UP : PAD_DOWN;
            } else if (take.pressed & 1) {
                if (Rect{.x = up.x - 6, .y = up.y - 6, .w = 32, .h = 24}.Contains(pointer.pos)) {
                    synthetic = PAD_UP;
                } else if (Rect{.x = down.x - 6, .y = down.y - 6, .w = 32, .h = 24}.Contains(pointer.pos)) {
                    synthetic = PAD_DOWN;
                } else {
                    synthetic = PAD_CROSS;
                }
            }
        }
        return;
    }
    if (menu.mode == MENU_ASK_MODE_EXTEND && menu.ask_para.ask_mode == MENU_ITEM_EXTEND_BUILD_UP && menu.step == 0) {
        const int                            count = std::clamp(BuildUpWeaponInfo.select_num, 0, 3);
        const auto                           rows = MenuMouseBuildUpRows(BuildUpNameXY, count, LanguageCode);
        const std::span<const MenuMouseRect> shown{rows.data(), static_cast<std::size_t>(count)};
        // The board is drawn with the spread panels, so its rows are hit in the retail layout's coordinates.
        MenuMouseSample mouse = MenuMouseTake();
        mouse.x = pointer.pos.x;
        mouse.y = pointer.pos.y;
        const int selected = MenuMouseChoose(mouse, shown, BuildUpWeaponInfo.select_no);
        // The retail build-up step reads its cursor after this hook, so it cannot sound this move.
        if (selected != BuildUpWeaponInfo.select_no) {
            BuildUpWeaponInfo.select_no = selected;
            MenuMouseCursorSound();
        }
        // Cross on any row, "???" included: the retail step refuses those with its own sound.
        if ((take.pressed & 1) && MenuMouseHit(shown, pointer.pos.x, pointer.pos.y) >= 0) {
            synthetic = PAD_CROSS;
        }
        return;
    }
    // Scripts often put a follow-up on message 7, rather than ask_para.mes_no.
    for (int id = 8; id >= 0; --id) {
        auto *message = MenuDCMsg[id];
        auto *form = MenuMesForm[id];
        if (!message || !form || !form->draw_flag || message->GetMsgCursor() < 0) {
            continue;
        }
        const auto rows = MenuMouseMessageRows(*message, message->rows);
        if (rows.empty()) {
            continue;
        }
        const int row = MenuMouseHit(rows, pointer.pos.x, pointer.pos.y);
        if (row >= 0 && take.moved && row != message->GetMsgCursor()) {
            message->SetMsgCursor(row);
            MenuMouseCursorSound();
        }
        if (row >= 0 && (take.pressed & 1)) {
            synthetic = PAD_CROSS;
        }
        return;
    }
    // An informational follow-up may replace the original command form.
    for (int id = 8; id >= 0; --id) {
        if (MenuDCMsg[id] && MenuMesForm[id] && MenuMesForm[id]->draw_flag) {
            if (take.pressed & 1) {
                synthetic = PAD_CROSS;
            }
            return;
        }
    }
    const int id = menu.ask_para.mes_no;
    if (id >= 0 && id < 9 && MenuDCMsg[id] && MenuMesForm[id] && !MenuMesForm[id]->draw_flag) {
        return;
    }
    // A popup without selectable rows still accepts its current retail choice.
    if (take.pressed & 1) {
        synthetic = PAD_CROSS;
    }
}
} // namespace

void MenuMouseClose() {
    synthetic = 0;
    pointer.pointing = false;
    gesture.Reset();
    finish_drop = false;
    menu_open = false;
    owner = nullptr;
}

void MenuMousePadTick() {
    synthetic = 0;
    if (menu_open && !ItemPage()) {
        MenuMouseClose();
    }
}

bool MenuMouseItemActive() { return ItemPage(); }

bool MenuMouseHeldItemAt(float &x, float &y) {
    if (!ItemPage() || MenuCommonInfo->have_item.item_no <= 0) {
        return false;
    }
    const MenuMouseSample sample = MenuMouseDisplaySample();
    if (!sample.pointing) {
        return false;
    }
    x = sample.x;
    y = sample.y;
    return true;
}

CGameDataUsed *SlotItem(CMenuItemInfo &menu, menumouse::Target target) {
    if (!target) return nullptr;
    if (target.panel == ITEM_MENU_PANEL_BAG && MenuUserParam.used_data && target.cursor < MENU_BAG_PLACE_MAX)
        return &MenuUserParam.used_data[target.cursor];
    if (menu.sub_view < 0 || menu.sub_view >= 2) return nullptr;
    auto *chara = MenuUserParam.chara[menu.sub_view];
    if (!chara) return nullptr;
    if (target.panel == ITEM_MENU_PANEL_ACTIVE_ITEMS && target.cursor < 3) return &chara->active_item[target.cursor];
    if (target.panel == ITEM_MENU_PANEL_EQUIPMENT && target.cursor < 2) return &chara->equip[target.cursor];
    return nullptr;
}

CGameDataUsed *inventory_browser::DragItem(CMenuItemInfo &menu) {
    if (gesture.dragging) return SlotItem(menu, gesture.source);
    return MenuCommonInfo->have_item.item_no > 0 ? &MenuCommonInfo->have_item : nullptr;
}

void MenuMouseItemOrigin(float &x, float &y) {
    if (!ItemPage()) {
        return;
    }
    if (inventory_browser::PointerOrigin(class_menu_item_info, x, y)) return;
    const Point start = Start(class_menu_item_info, *MenuCommonInfo);
    x = menuworld::SpreadX(start.x);
    y = start.y;
}

void MenuMouseUpdate(CMenuKeyFunc &keys) {
    synthetic = 0;

    // Commit even an empty result: an inventory press may be a pending drag.
    struct CommitButtons {
        ~CommitButtons() { MenuMouseSetButtons(synthetic); }
    } commit;

    if (!ItemPage() || &keys != MenuCommonInfo) {
        MenuMouseClose();
        return;
    }
    auto &menu = class_menu_item_info;
    if (!menu_open || owner != &keys) {
        pointer = {};
        gesture.Reset();
        menu_open = true;
        owner = &keys;
        view = menu.view_mode;
        return;
    }
    Take       take = TakePointer();
    const bool pad = PadActive();
    if (view != menu.view_mode || pad) {
        gesture.Reset();
        view = menu.view_mode;
    }
    // Resolve a completed drop even if the controller takes over during a question.
    if (!keys.key_enable || GamePad__2.key_lock || menu_debug_flag ||
        menu.mode == MENU_ASK_MODE_OPEN || menu.mode == MENU_ASK_MODE_CLOSE ||
        (MenuMoveItemPtr && MenuMoveItemPtr->move_on) || MenuLoadFileCheck(MenuCharaBuild2)) {
        gesture.Reset();
        return;
    }
    if (finish_drop && menu.mode == MENU_ASK_MODE_NONE) {
        finish_drop = false;
        if (keys.have_item.item_no > 0) keys.ReturnItemMenu(1);
    }
    if (!take.pointing || pad) {
        gesture.Reset();
        return;
    }
    if (menu.mode == MENU_ASK_MODE_ITEM_COMMAND && menu.step == 0) {
        const auto &sample = MenuMouseTake();
        if (!inventory_browser::CommandMouse(menu, sample.x, sample.y, take.moved, take.pressed, take.wheel, synthetic))
            Commands(menu, take);
        return;
    }
    if (menu.mode == MENU_ASK_MODE_ROD_POINTS && menu.step == 0) {
        const Target hit = Hit(menu, pointer.pos, pointer.pos);
        if (hit.panel == ITEM_MENU_PANEL_FISHING_ROD_STATS && take.moved) {
            // KeyStepLocal already sounds changes to the keyboard cursor.
            keys.cursor = hit.cursor;
            keys.key_input = true;
        }
        if (take.pressed & 2) {
            synthetic = PAD_CIRCLE;
        } else if (take.wheel != 0 && hit.panel == ITEM_MENU_PANEL_FISHING_ROD_STATS) {
            synthetic = take.wheel > 0 ? PAD_RIGHT : PAD_LEFT;
        } else if ((take.pressed & 1) && hit.panel == ITEM_MENU_PANEL_FISHING_ROD_STATS) {
            synthetic = PAD_CROSS;
        }
        return;
    }
    if (menu.mode != MENU_ASK_MODE_NONE) {
        const auto &screen = MenuMouseTake();
        if (inventory_browser::QuestionMouse(menu, screen.x, screen.y, take.pressed, take.wheel, synthetic)) return;
        Question(menu, keys, take);
        return;
    }
    const auto &browser_pointer = MenuMouseTake();
    if (inventory_browser::Mouse(menu, browser_pointer.x, browser_pointer.y, take.pressed, take.wheel, synthetic)) {
        gesture.Reset();
        return;
    }
    if (menu.key_arg_no < 0 || menu.key_arg_no >= ITEM_MENU_PANEL_NUM || !menu.item_board_form) {
        return;
    }
    const auto &screen = MenuMouseTake();
    Point model_point{screen.x - menuworld::ItemRegionShift(menuworld::ItemRegion::Preview), screen.y};
    Point equipment_point{screen.x - menuworld::ItemRegionShift(menuworld::ItemRegion::Equipment), screen.y};
    Target hit = inventory_browser::HitRow(menu, screen.x, screen.y);
    // The bait icon can overlap the lower edge of the melee slot.
    if (!hit && menu.view_mode == MENU_ITEM_VIEW_MAX && menu.view_form[0] && menu.view_form[0]->draw_flag)
        hit = BaitHit(menu, menu.view_form[0], equipment_point);
    if (!hit) hit = inventory_browser::HitEquipment(menu, screen.x, screen.y);
    if (!hit) hit = Hit(menu, equipment_point, model_point);
    if (hit && (take.moved || gesture.dragging)) {
        Select(menu, keys, hit);
    }
    auto *item = SlotItem(menu, hit);
    const auto source = gesture.source;
    const bool dragging = gesture.dragging;
    const bool held = keys.have_item.item_no > 0;
    const Action action = gesture.Update(take, {screen.x, screen.y}, hit, item && item->item_no > 0, held || dragging);
    switch (action) {
        case Action::PickUp:
            // A pointer drag is visual until release. Losing focus cannot strand an item.
            break;
        case Action::Drop: {
            auto from = source;
            if (!held) {
                if (!dragging || !from || from == hit) break;
                // Weapons stay equipped until a legal replacement is supplied.
                if (from.panel == ITEM_MENU_PANEL_EQUIPMENT) {
                    if (hit.panel != ITEM_MENU_PANEL_BAG || !item || item->item_no <= 0) break;
                    if (GetItemDataType(item->item_no) != SearchEquipType(menu.sub_view, from.cursor)) break;
                    std::swap(from, hit);
                }
                auto *picked = SlotItem(menu, from);
                if (!picked || picked->item_no <= 0) break;
                Select(menu, keys, from);
                menu.PushKey(0, MENU_PUSH_BUTTON_SQUARE);
                if (keys.have_item.item_no <= 0) break;
            }
            Select(menu, keys, hit);
            synthetic = LanguageCode > 0 ? PAD_CROSS : PAD_CIRCLE;
            finish_drop = true;
            break;
        }
        case Action::Click:
            // Confirm the clicked cell even if a wheel scroll moved the cursor meanwhile.
            Select(menu, keys, hit);
            synthetic = LanguageCode > 0 ? PAD_CROSS : PAD_CIRCLE;
            break;
        case Action::Cancel:
            if (!dragging) synthetic = LanguageCode > 0 ? PAD_CIRCLE : PAD_CROSS;
            break;
        case Action::None:
            break;
    }
}

void CMenuKeyFunc::SelDataInit() {
    select_key = 0;
    push_button = 0;
    save_cursor = cursor;
    save_top_line = top_line;
    key_input = false;
    if (MenuMouseItemActive()) {
        MenuMouseUpdate(*this);
    }
}
