#include "ui/item_picker.hpp"
#include "picker_fixture.hpp"
#include "../object/menu/inventory_browser.hpp"
#include <gtest/gtest.h>

#include <array>
#include <fstream>
#include <memory>

#include "../menu_mouse_item.hpp"
#include "../menu_world.hpp"
#include "gamepad.hpp"
#include "mainloop.hpp"
#include "menuaqua.hpp"
#include "menuchr.hpp"
#include "menucls1.hpp"
#include "menudraw.hpp"
#include "menumain.hpp"
#include "menusys.hpp"
#include "mglib.hpp"
#include "platform/clock.hpp"
#include "platform/input.hpp"
#include "platform/gameplay_balance.hpp"
#include <SDL3/SDL.h>
#include "platform_fixture.hpp"
#include "savedata.hpp"
#include "ui/menu_layout.hpp"

extern CSaveData *PortActiveSaveData asm("MainLoop_ActiveSaveData");

using namespace menumouse;

TEST(ItemPicker, RowEdgesMatchDrawingAtOddSizes) {
    for (int count : {picker::rows, picker::popupRows}) {
        dc2::ui::Rect area{17,44,240,263};
        for (int i = 0; i < count; ++i) {
            const auto row = picker::Row(area,i,count);
            EXPECT_EQ(picker::Hit(area,17,row.y,count), i);
            EXPECT_EQ(picker::Hit(area,256.9f,row.Bottom()-0.1f,count), i);
        }
        EXPECT_EQ(picker::Hit(area,257,44,count), -1);
        EXPECT_EQ(picker::Hit(area,17,307,count), -1);
    }
}

TEST(ItemPicker, FilteredFishAndRepairListsDoNotExposeUnusedSlots) {
    static_assert(std::size(menu_limmit_displayflag) >= BagSlots);
    dc::test::PickerItems items(BagSlots);
    for (auto page : {picker::Page::Fish, picker::Page::Repair}) {
        int slot = BagSlots - 1, top = 0;
        picker::Bind(slot,top,BagSlots,page,true);
        EXPECT_EQ(top, BagSlots - picker::rows);
        EXPECT_EQ(picker::board.At(top+9), BagSlots - 1);
        picker::Bind(slot,top,1,page,true);
        EXPECT_EQ(slot,0);
        EXPECT_EQ(top,0);
        picker::Bind(slot,top,0,page,true);
        EXPECT_EQ(picker::board.count,0);
        EXPECT_EQ(slot,0);
    }
}

TEST(ItemPicker, WheelStopsAtBothEnds) {
    EXPECT_EQ(ScrollTop(0,144,10,1),0);
    EXPECT_EQ(ScrollTop(0,144,10,-1),1);
    EXPECT_EQ(ScrollTop(133,144,10,-5),134);
    EXPECT_EQ(ScrollTop(0,9,10,-1),0);
}

namespace {
const Target source{.panel = ITEM_MENU_PANEL_BAG, .cursor = 1}, dest{.panel = ITEM_MENU_PANEL_BAG, .cursor = 8};
const Take   press{.pointing = true, .moved = true, .pressed = 1, .released = 0, .held = 1}, hold{.pointing = true, .moved = true, .pressed = 0, .released = 0, .held = 1}, release{.pointing = true, .moved = false, .pressed = 0, .released = 1, .held = 0};
} // namespace

TEST(MenuMouse, ShortClickOpensCommandOnRelease) {
    Gesture g;
    EXPECT_EQ(g.Update(press, {100, 100}, source, true, false), Action::None);
    EXPECT_EQ(g.Update(hold, {102, 100}, source, true, false), Action::None);
    EXPECT_EQ(g.Update(release, {102, 100}, source, true, false), Action::Click);
    EXPECT_FALSE(g.pending);
}

TEST(MenuMouse, DragPicksUpSourceThenDropsOnRelease) {
    Gesture g;
    g.Update(press, {.x = 100, .y = 100}, source, true, false);
    EXPECT_EQ(g.Update(hold, {120, 150}, dest, true, false), Action::PickUp);
    EXPECT_EQ(g.source, source);
    EXPECT_EQ(g.Update(hold, {120, 150}, dest, true, true), Action::None);
    EXPECT_EQ(g.Update(release, {120, 150}, dest, true, true), Action::Drop);
}

TEST(MenuMouse, FastDragWaitsForRetailPickupBeforeRelease) {
    Gesture g;
    g.Update(press, {.x = 100, .y = 100}, source, true, false);
    EXPECT_EQ(g.Update(release, {120, 150}, dest, true, false), Action::PickUp);
    EXPECT_EQ(g.Update({true}, {120, 150}, dest, true, true), Action::Drop);
}

TEST(MenuMouse, DropOutsideReturnsItemWithoutDiscard) {
    Gesture g;
    g.Update(press, {.x = 100, .y = 100}, source, true, false);
    g.Update(hold, {.x = 120, .y = 150}, {}, false, false);
    EXPECT_EQ(g.Update(release, {120, 150}, {}, false, true), Action::Cancel);
}

TEST(MenuMouse, RightClickCancelsPendingAndActiveDrags) {
    Gesture g;
    g.Update(press, {}, source, true, false);
    EXPECT_EQ(g.Update({true, true, 2, 0, 3}, {}, source, true, false), Action::Cancel);
    EXPECT_FALSE(g.pending);
    EXPECT_EQ(g.Update(release, {}, source, true, false), Action::None);
}

TEST(MenuMouse, PadTakeoverCancelsOnlyTheMouseGesture) {
    Gesture g;
    g.Update(press, {}, source, true, false);
    EXPECT_EQ(g.Update({}, {}, dest, true, false), Action::None);
    EXPECT_FALSE(g.pending);
    EXPECT_FALSE(g.dragging);
}

TEST(MenuMouse, CarriedRetailItemCanBePlacedWithClick) {
    Gesture g;
    EXPECT_EQ(g.Update(press, {}, dest, true, true), Action::Drop);
    EXPECT_EQ(g.Update(press, {}, {}, false, true), Action::None);
}

namespace {
class ItemMouse : public testing::Test {
protected:
    std::unique_ptr<CSaveData> session = std::make_unique<CSaveData>();
    CSaveData *previousSession = PortActiveSaveData;
    int                 original_language = LanguageCode;
    ROBO_DATA           robot{};
    CMenuKeyFunc        keys;
    CMenuPosDataManage  forms{};
    CMenuPosDataForm    board{}, character{}, hand{}, command{};
    MENUFORMPARTS_TYPE  parts[7]{};
    CGameDataUsed       items[MENU_BAG_PLACE_MAX]{};
    CHARA_DATA          chara{};
    CDC2Mes             message;
    CMenuItemInfo       saved_menu = class_menu_item_info;
    CMENU_USERPARAM     saved_user = MenuUserParam;
    CMenuKeyFunc       *saved_keys = MenuCommonInfo;
    CMenuPosDataManage *saved_forms = MenuPosData;
    CMenuMoveItem      *saved_move = MenuMoveItemPtr;
    CDC2Mes            *saved_message = MenuDCMsg[5];
    CMenuPosDataForm   *saved_message_form = MenuMesForm[5];
    CGamePad            saved_pad = GamePad__2;
    int                 saved_width = mgScreenWidth, saved_height = mgScreenHeight;

    void SetUp() override {
        MenuMouseClose();
        MenuMouseEnable(false);
        InputSetScriptedDevices({});
        mgEndFrame(nullptr);
        MenuMouseTake();
        MenuMousePadTick();
        InputResetBindings();
        mgScreenWidth = 512;
        mgScreenHeight = 480;
        MenuPosData = &forms;
        MenuCommonInfo = &keys;
        MenuMoveItemPtr = nullptr;
        MenuDCMsg[5] = &message;
        MenuMesForm[5] = &command;
        GamePad__2.key_lock = 0;
        GamePad__2.pad[0].button = GamePad__2.previous_pad[0].button = 0;
        keys.now_mode = MENU_MODE_ITEM;
        keys.key_enable = true;
        keys.cursor = keys.top_line = 0;
        keys.cursor_form = &hand;
        // Scripted deltas below start at the hand tip (262, 75).
        hand.x = 236;
        hand.y = 61;
        auto &menu = class_menu_item_info;
        menu.mode = MENU_ASK_MODE_NONE;
        menu.step = 0;
        menu.sub_menu = menu.next_sub_menu = MENU_ITEM_SUB_MENU_NONE;
        menu.view_mode = MENU_ITEM_VIEW_MAX;
        menu.sub_view = 0;
        menu.key_arg_no = ITEM_MENU_PANEL_BAG;
        menu.item_board_form = &board;
        menu.view_form[0] = &character;
        board.x = 226;
        board.y = 24;
        character.draw_flag = true;
        character.parts = parts;
        character.parts_num = 7;
        char *names[] = {const_cast<char *>("item0"), const_cast<char *>("item1"), const_cast<char *>("item2"),
                         const_cast<char *>("wep0"), const_cast<char *>("wep1"),
                         const_cast<char *>("c_i0"), const_cast<char *>("c_w0")};
        Point positions[] = {
            {.x = 50,  .y = 58 },
            {.x = 91,  .y = 58 },
            {.x = 133, .y = 58 },
            {.x = 30,  .y = 400},
            {.x = 196, .y = 400},
            {.x = 29,  .y = 50 },
            {.x = 3,   .y = 379}
        };
        for (int i = 0; i < 7; ++i) {
            parts[i].name = names[i];
            parts[i].x = positions[i].x;
            parts[i].y = positions[i].y;
            parts[i].dtype = MENUFORMPARTS_DTYPE_FUNCINFO;
        }
        PortActiveSaveData = session.get();
        LanguageCode = LANG_ENGLISH;
        MenuUserParam.robo = &robot;
        MenuUserParam.used_data = items;
        MenuUserParam.chara[0] = &chara;
        ClockSetUnbounded(true);
        MenuMouseEnable(true);
        MenuMouseUpdate(keys); // Opening consumes held buttons without activating.
    }

    void TearDown() override {
        MenuMouseClose();
        MenuMouseEnable(false);
        InputSetScriptedDevices({});
        mgEndFrame(nullptr);
        MenuMouseTake();
        MenuMousePadTick();
        InputResetBindings();
        PortActiveSaveData = previousSession;
        LanguageCode = original_language;
        class_menu_item_info = saved_menu;
        MenuUserParam = saved_user;
        MenuCommonInfo = saved_keys;
        MenuPosData = saved_forms;
        MenuMoveItemPtr = saved_move;
        MenuDCMsg[5] = saved_message;
        MenuMesForm[5] = saved_message_form;
        GamePad__2 = saved_pad;
        mgScreenWidth = saved_width;
        mgScreenHeight = saved_height;
    }

    void Tick(float dx = 0, float dy = 0, unsigned buttons = 0, float wheel = 0) {
        InputSetScriptedDevices({.mouse_buttons = buttons, .mouse_dx = dx, .mouse_dy = dy, .mouse_wheel = wheel});
        mgEndFrame(nullptr);
        keys.SelDataInit();
    }

    // Moves the pointer to a logical position, starting it at the retail hand if needed.
    void MoveTo(float x, float y) {
        if (!MenuMouseTake().pointing) {
            Tick(0.5f, 0);
        }
        Tick(x - MenuMouseTake().x, y - MenuMouseTake().y);
    }

    void OpenBag(int place) {
        board.active = board.draw_flag = true;
        inventory_browser::OpenList();
        inventory_browser::FocusPlace(place);
        int pos[2]{};
        ASSERT_TRUE(inventory_browser::RowPosition(pos,place,true));
        MoveTo(pos[0],pos[1]);
    }

    // What hovering a position selects; miss if it is no target.
    const Target miss{.panel = ITEM_MENU_PANEL_BAG, .cursor = 137};

    Target PanelAt(float x, float y) {
        class_menu_item_info.key_arg_no = miss.panel;
        keys.cursor = miss.cursor;
        MoveTo(x, y);
        return {.panel = class_menu_item_info.key_arg_no, .cursor = keys.cursor};
    }
};
} // namespace

TEST_F(ItemMouse, DpadLeavesAListOnlyOnTheEquipmentSideAndRestoresSparseSelection) {
    auto &menu = class_menu_item_info;
    items[17].item_no = 1;
    OpenBag(17);
    inventory_browser::Navigate(menu, MENU_SELECT_KEY_RIGHT);
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_BAG);
    EXPECT_EQ(keys.cursor, 17);
    inventory_browser::Navigate(menu, MENU_SELECT_KEY_LEFT);
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_EQUIPMENT);
    EXPECT_EQ(keys.cursor, 1);
    inventory_browser::Navigate(menu, MENU_SELECT_KEY_RIGHT);
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_BAG);
    EXPECT_EQ(keys.cursor, 17);
}

TEST_F(ItemMouse, LeftFromFirstQuickSlotTraversesBothWeaponsAndKeepsBagSelection) {
    auto &menu = class_menu_item_info;
    items[17].item_no = 1;
    OpenBag(17);
    CMenuMoveItem move{};
    MenuMoveItemPtr = &move;
    keys.key_enable = true;
    const auto step = [&](int key, int panel, int index) {
        menu.KeyStepLocal(key, 0, 1);
        EXPECT_EQ(menu.key_arg_no, panel);
        EXPECT_EQ(keys.cursor, index);
    };
    for (int view : {MENU_ITEM_VIEW_MAX, MENU_ITEM_VIEW_MONICA}) {
        menu.view_mode = menu.sub_view = view;
        menu.key_arg_no = ITEM_MENU_PANEL_ACTIVE_ITEMS;
        keys.cursor = 2;
        step(MENU_SELECT_KEY_LEFT, ITEM_MENU_PANEL_ACTIVE_ITEMS, 1);
        step(MENU_SELECT_KEY_LEFT, ITEM_MENU_PANEL_ACTIVE_ITEMS, 0);
        step(MENU_SELECT_KEY_LEFT, ITEM_MENU_PANEL_EQUIPMENT, 1);
        step(MENU_SELECT_KEY_LEFT, ITEM_MENU_PANEL_EQUIPMENT, 0);
        step(MENU_SELECT_KEY_RIGHT, ITEM_MENU_PANEL_EQUIPMENT, 1);
        step(MENU_SELECT_KEY_RIGHT, ITEM_MENU_PANEL_BAG, 17);
        step(MENU_SELECT_KEY_LEFT, ITEM_MENU_PANEL_EQUIPMENT, 1);
        step(MENU_SELECT_KEY_UP, ITEM_MENU_PANEL_ACTIVE_ITEMS, 2);
    }
    MenuMoveItemPtr = nullptr;
}

TEST_F(ItemMouse, EquipmentRoundTripsRetainCharacterSlotAndExactBagItemAtEveryHeight) {
    auto &menu = class_menu_item_info;
    for (int i = 0; i < 36; ++i) items[2*i].item_no = 1;
    OpenBag(0);
    const auto move = [&](int key, int panel, int index) {
        inventory_browser::Navigate(menu, key);
        EXPECT_EQ(menu.key_arg_no, panel);
        EXPECT_EQ(keys.cursor, index);
    };
    for (auto view : {MENU_ITEM_VIEW_MAX, MENU_ITEM_VIEW_MONICA}) {
        menu.view_mode = view;
        menu.sub_view = view;
        for (int place : {0, 18, 30, 66}) {
            inventory_browser::FocusPlace(place);
            move(MENU_SELECT_KEY_LEFT, ITEM_MENU_PANEL_EQUIPMENT, 1);
            move(MENU_SELECT_KEY_UP, ITEM_MENU_PANEL_ACTIVE_ITEMS, 2);
            move(MENU_SELECT_KEY_RIGHT, ITEM_MENU_PANEL_BAG, place);
            move(MENU_SELECT_KEY_LEFT, ITEM_MENU_PANEL_ACTIVE_ITEMS, 2);
            move(MENU_SELECT_KEY_UP, ITEM_MENU_PANEL_CHARA, 0);
            move(MENU_SELECT_KEY_RIGHT, ITEM_MENU_PANEL_BAG, place);
            move(MENU_SELECT_KEY_LEFT, ITEM_MENU_PANEL_CHARA, 0);
            move(MENU_SELECT_KEY_DOWN, ITEM_MENU_PANEL_ACTIVE_ITEMS, 1);
            move(MENU_SELECT_KEY_DOWN, ITEM_MENU_PANEL_EQUIPMENT, 1);
            move(MENU_SELECT_KEY_RIGHT, ITEM_MENU_PANEL_BAG, place);
        }
        move(MENU_SELECT_KEY_LEFT, ITEM_MENU_PANEL_EQUIPMENT, 1);
        move(MENU_SELECT_KEY_UP, ITEM_MENU_PANEL_ACTIVE_ITEMS, 2);
        move(MENU_SELECT_KEY_RIGHT, ITEM_MENU_PANEL_BAG, 66);
    }
    menu.view_mode = MENU_ITEM_VIEW_ROBO;
    menu.sub_view = USER_CHARA_ROBO;
    const int parts[] = {ROBO_PART_PACK, ROBO_PART_ARM, ROBO_PART_BODY, ROBO_PART_LEG};
    move(MENU_SELECT_KEY_LEFT, ITEM_MENU_PANEL_RIDEPOD_PARTS, 0);
    for (int i = 0; i < 4; ++i) {
        if (i) move(MENU_SELECT_KEY_DOWN, ITEM_MENU_PANEL_RIDEPOD_PARTS, i);
        EXPECT_EQ(menu.SearchNowPosItemExist(), &robot.parts[parts[i]]);
        for (int place : {0, 18, 30, 66}) {
            move(MENU_SELECT_KEY_RIGHT, ITEM_MENU_PANEL_BAG, 66);
            inventory_browser::FocusPlace(place);
            move(MENU_SELECT_KEY_LEFT, ITEM_MENU_PANEL_RIDEPOD_PARTS, i);
            move(MENU_SELECT_KEY_RIGHT, ITEM_MENU_PANEL_BAG, place);
            inventory_browser::FocusPlace(66);
            move(MENU_SELECT_KEY_LEFT, ITEM_MENU_PANEL_RIDEPOD_PARTS, i);
        }
    }
    move(MENU_SELECT_KEY_DOWN, ITEM_MENU_PANEL_RIDEPOD_PARTS, 3);
    move(MENU_SELECT_KEY_RIGHT, ITEM_MENU_PANEL_BAG, 66);
    menu.view_mode = MENU_ITEM_VIEW_MAX;
    menu.sub_view = USER_CHARA_MAX;
    move(MENU_SELECT_KEY_LEFT, ITEM_MENU_PANEL_ACTIVE_ITEMS, 2);
}

TEST_F(ItemMouse, EssentialsFilterRespondsToPhysicalKeysAndClear) {
    auto &rules = const_cast<balance::Rules &>(balance::Get());
    const bool previous = rules.qol_inventory;
    auto &menu = class_menu_item_info;
    items[0].item_no = 1;
    OpenBag(0);
    CMenuMoveItem move{};
    MenuMoveItemPtr = &move;
    keys.key_enable = true;
    rules.qol_inventory = true;
    auto current = GamePad__2.pad[0].button;
    auto old = GamePad__2.previous_pad[0].button;
    GamePad__2.previous_pad[0].button = 0;
    GamePad__2.pad[0].button = PAD_L3;
    menu.KeyStepLocal(0, 0, 1);
    GamePad__2.pad[0].button = 0;
    auto press = [&](SDL_Scancode key) {
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.scancode = key;
        event.key.down = true;
        InputHandleEvent(event);
        event.type = SDL_EVENT_KEY_UP;
        event.key.down = false;
        InputHandleEvent(event);
        menu.KeyStepLocal(0, 0, 1);
    };
    press(SDL_SCANCODE_Z);
    press(SDL_SCANCODE_Z);
    EXPECT_EQ(keys.cursor, -1);
    press(SDL_SCANCODE_DELETE);
    EXPECT_EQ(keys.cursor, 0);
    press(SDL_SCANCODE_RETURN);
    inventory_browser::OpenList();
    GamePad__2.pad[0].button = current;
    GamePad__2.previous_pad[0].button = old;
    rules.qol_inventory = previous;
}

TEST_F(ItemMouse, BagPagesAndWheelKeepSparseSlotsAligned) {
    auto &menu = class_menu_item_info;
    for (int i = 0; i < 41; ++i) items[2*i].item_no = 1;
    OpenBag(0);
    CMenuMoveItem move{};
    MenuMoveItemPtr = &move;
    keys.key_enable = true;
    menu.key_arg_no = ITEM_MENU_PANEL_BAG;
    int pos[2]{};
    ASSERT_TRUE(inventory_browser::RowPosition(pos, 0, true));
    menu.KeyStepLocal(MENU_SELECT_KEY_R2, 0, 1);
    EXPECT_EQ(keys.cursor, 36);
    EXPECT_EQ(inventory_browser::HitRow(menu, pos[0], pos[1]).cursor, 36);
    menu.KeyStepLocal(MENU_SELECT_KEY_RIGHT, 0, 1);
    EXPECT_EQ(keys.cursor, 38);
    menu.KeyStepLocal(MENU_SELECT_KEY_DOWN, 0, 1);
    EXPECT_EQ(keys.cursor, 44);
    menu.KeyStepLocal(MENU_SELECT_KEY_UP, 0, 1);
    menu.KeyStepLocal(MENU_SELECT_KEY_LEFT, 0, 1);
    EXPECT_EQ(keys.cursor, 36);
    menu.KeyStepLocal(MENU_SELECT_KEY_R2, 0, 1);
    EXPECT_EQ(keys.cursor, 72);
    menu.KeyStepLocal(MENU_SELECT_KEY_R2, 0, 1);
    EXPECT_EQ(keys.cursor, 80);
    menu.KeyStepLocal(MENU_SELECT_KEY_L2, 0, 1);
    EXPECT_EQ(keys.cursor, 44);
    int pad = 0;
    auto wheel = [&](float amount, int place) {
        EXPECT_TRUE(inventory_browser::Mouse(menu, pos[0], pos[1], 0, amount, pad));
        EXPECT_EQ(keys.cursor, place);
        EXPECT_EQ(inventory_browser::HitRow(menu, pos[0], pos[1]).cursor, place);
        EXPECT_EQ(pad, 0);
    };
    wheel(100, 0);
    wheel(-1, 18);
    wheel(-0.5f, 24);
    wheel(-0.5f, 36);
    wheel(-100, 48);
    // Clicking the name or its left-hand icon must pick the same storage slot.
    EXPECT_EQ(inventory_browser::HitRow(menu, pos[0]+36, pos[1]).cursor, 48);
    const int tab_y = pos[1] - 32;
    int second[2]{};
    ASSERT_TRUE(inventory_browser::RowPosition(second, 50, true));
    EXPECT_TRUE(inventory_browser::Mouse(menu, pos[0]+(second[0]-pos[0])/2, tab_y, 1, 0, pad));
    EXPECT_EQ(keys.cursor, -1); // These fixture items are untyped, not weapons.
    EXPECT_TRUE(inventory_browser::Mouse(menu, pos[0], tab_y, 1, 0, pad));
    EXPECT_EQ(keys.cursor, 0);
    MenuMoveItemPtr = nullptr;
}

TEST_F(ItemMouse, DirectionalCategoryFocusHandlesEmptyTabsScrollAndReturn) {
    auto &menu = class_menu_item_info;
    items[2].item_no = 259;
    items[2].used_type = USED_ITEM_TYPE_COSTUME;
    OpenBag(2);
    CMenuMoveItem move{};
    MenuMoveItemPtr = &move;
    keys.key_enable = true;
    menu.key_arg_no = ITEM_MENU_PANEL_BAG;
    auto direction = [&](int key) { menu.KeyStepLocal(key, 0, 1); };
    float itemX{}, itemY{}, x{}, y{};
    EXPECT_TRUE(inventory_browser::PointerOrigin(menu, itemX, itemY));
    direction(MENU_SELECT_KEY_UP);
    EXPECT_TRUE(inventory_browser::PointerOrigin(menu, x, y));
    EXPECT_LT(y, itemY);
    direction(MENU_SELECT_KEY_RIGHT); // Weapons
    EXPECT_EQ(keys.cursor, -1);
    for (int i = 0; i < 6; ++i) direction(MENU_SELECT_KEY_RIGHT); // Fishing, scroll the strip
    direction(MENU_SELECT_KEY_LEFT);  // Gear
    EXPECT_EQ(keys.cursor, 2);
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_BAG);
    menu.KeyStepLocal(0, MENU_PUSH_BUTTON_DECIDE, 1);
    EXPECT_EQ(menu.mode, MENU_ASK_MODE_NONE);
    EXPECT_TRUE(inventory_browser::PointerOrigin(menu, x, y));
    EXPECT_EQ(y, itemY);
    direction(MENU_SELECT_KEY_UP);
    direction(MENU_SELECT_KEY_RIGHT); // Fishing
    direction(MENU_SELECT_KEY_RIGHT); // Other
    direction(MENU_SELECT_KEY_RIGHT); // All
    EXPECT_EQ(keys.cursor, 2);
    direction(MENU_SELECT_KEY_L1); // Other
    EXPECT_EQ(keys.cursor, -1);
    direction(MENU_SELECT_KEY_R1); // All
    EXPECT_EQ(keys.cursor, 2);
    menu.KeyStepLocal(0, MENU_PUSH_BUTTON_CANCEL, 1);
    EXPECT_EQ(menu.mode, MENU_ASK_MODE_NONE);
    EXPECT_TRUE(inventory_browser::PointerOrigin(menu, x, y));
    EXPECT_EQ(y, itemY);
    direction(MENU_SELECT_KEY_UP);
    direction(MENU_SELECT_KEY_DOWN);
    EXPECT_TRUE(inventory_browser::PointerOrigin(menu, x, y));
    EXPECT_EQ(y, itemY);
    EXPECT_EQ(keys.cursor, 2);
    MenuMoveItemPtr = nullptr;
}

TEST_F(ItemMouse, GearSubgroupsSkipEmptyTypesAndRestoreTheWholeCategory) {
    auto &menu = class_menu_item_info;
    items[2].item_no = 259;
    items[2].used_type = USED_ITEM_TYPE_COSTUME;
    items[17].item_no = 260;
    items[17].used_type = USED_ITEM_TYPE_ROBO_PART;
    OpenBag(2);
    CMenuMoveItem move{};
    MenuMoveItemPtr = &move;
    keys.key_enable = true;
    menu.key_arg_no = ITEM_MENU_PANEL_BAG;
    for (int i = 0; i < 3; ++i) menu.KeyStepLocal(MENU_SELECT_KEY_L1, 0, 1);
    int pos[2]{};
    EXPECT_TRUE(inventory_browser::RowPosition(pos, 2, true));
    EXPECT_TRUE(inventory_browser::RowPosition(pos, 17, true));
    menu.KeyStepLocal(MENU_SELECT_KEY_RIGHT, 0, 1);
    EXPECT_EQ(keys.cursor, 17);
    menu.KeyStepLocal(MENU_SELECT_KEY_RIGHT, 0, 1); // Empty third cell leaves Gear unchanged.
    EXPECT_EQ(keys.cursor, 17);
    EXPECT_TRUE(inventory_browser::RowPosition(pos, 2, true));
    menu.KeyStepLocal(MENU_SELECT_KEY_UP, 0, 1);
    menu.KeyStepLocal(MENU_SELECT_KEY_R2, 0, 1);
    EXPECT_EQ(keys.cursor, 2);
    EXPECT_FALSE(inventory_browser::RowPosition(pos, 17, true));
    menu.KeyStepLocal(MENU_SELECT_KEY_R2, 0, 1);
    EXPECT_EQ(keys.cursor, 17);
    EXPECT_FALSE(inventory_browser::RowPosition(pos, 2, true));
    menu.KeyStepLocal(MENU_SELECT_KEY_R2, 0, 1);
    EXPECT_TRUE(inventory_browser::RowPosition(pos, 2, true));
    EXPECT_TRUE(inventory_browser::RowPosition(pos, 17, true));
    MenuMoveItemPtr = nullptr;
}

TEST_F(ItemMouse, StatFocusCannotWrapIntoAnotherRow) {
    auto &menu = class_menu_item_info;
    menu.key_arg_no = ITEM_MENU_PANEL_WEAPON_STATS;
    keys.cursor = 8;
    inventory_browser::Navigate(menu, MENU_SELECT_KEY_DOWN);
    EXPECT_EQ(keys.cursor, 8);
    inventory_browser::Navigate(menu, MENU_SELECT_KEY_LEFT);
    EXPECT_EQ(keys.cursor, 8);
    inventory_browser::Navigate(menu, MENU_SELECT_KEY_RIGHT);
    EXPECT_EQ(keys.cursor, 9);
    inventory_browser::Navigate(menu, MENU_SELECT_KEY_UP);
    EXPECT_EQ(keys.cursor, 7);
}

TEST_F(ItemMouse, RidepodMovesPreserveStorageSlot) {
    for (int slot : {ROBO_PART_PACK, ROBO_PART_ARM, ROBO_PART_BODY, ROBO_PART_LEG}) {
        MENU_SWAPITEM_INFO source{};
        source.Set(MENU_SWAP_TYPE_ROBO_PART, slot, USER_CHARA_ROBO, 0);
        int rows[2][4]{};
        ASSERT_EQ(ExchangeItemInfoMake(&source, rows, 0, 1), 1);
        EXPECT_EQ(rows[0][3], slot);
        EXPECT_EQ(GetGameDataUsedForSWAPINFO(&source), &robot.parts[slot]);
    }
}

TEST_F(ItemMouse, InvalidInventorySourcesHaveNoTarget) {
    MENU_SWAPITEM_INFO source{};
    for (int slot : {-1, int(MENU_BAG_PLACE_MAX)}) {
        source.Set(MENU_SWAP_TYPE_ITEM_BOARD, slot, -1, 0);
        EXPECT_EQ(GetGameDataUsedForSWAPINFO(&source), nullptr);
        keys.cursor = slot;
        EXPECT_EQ(class_menu_item_info.SearchNowPosItemExist(), nullptr);
    }
    source.Set(MENU_SWAP_TYPE_ACTIVE_ITEM, 3, USER_CHARA_MAX, 0);
    EXPECT_EQ(GetGameDataUsedForSWAPINFO(&source), nullptr);
    source.Set(MENU_SWAP_TYPE_ROBO_PART, -1, USER_CHARA_ROBO, 0);
    EXPECT_EQ(GetGameDataUsedForSWAPINFO(&source), nullptr);
    class_menu_item_info.key_arg_no = ITEM_MENU_PANEL_RIDEPOD_PARTS;
    keys.cursor = 4;
    EXPECT_EQ(class_menu_item_info.SearchNowPosItemExist(), nullptr);
}

TEST_F(ItemMouse, PopupKeepsSourcePointersThroughLastPageAndRemoval) {
    CItemSelect popup;
    for (int i = 0; i < 13; ++i) items[2*i].item_no = 1;
    items[26].item_no = 1;
    items[26].used_type = USED_ITEM_TYPE_BOILED;
    items[MENU_BAG_PLACE_MAX-1].item_no = 2;
    popup.SetPtrList();
    ASSERT_EQ(popup.item_num,14);
    EXPECT_EQ(popup.GetExistThisPosData(13),&items[MENU_BAG_PLACE_MAX-1]);
    EXPECT_EQ(popup.GetExistThisPosData(14),nullptr);
    items[MENU_BAG_PLACE_MAX-1].item_no = 0;
    popup.SetPtrList();
    ASSERT_EQ(popup.item_num,13);
    EXPECT_EQ(popup.GetExistThisPosData(12),&items[24]);
    EXPECT_EQ(popup.GetExistThisPosData(13),nullptr);
}

TEST_F(ItemMouse, CraftingReservesTheActualEmptyDestinationForEffects) {
    dc::test::PickerItems entries(32);
    MenuDrawItemInfo[4] = nullptr;
    int slot = 4, top = 0;
    picker::Bind(slot,top,32,picker::Page::Make,true,4);
    EXPECT_EQ(slot,4);
    EXPECT_EQ(picker::board.At(picker::board.selected),4);
    EXPECT_EQ(picker::board.count,32);
    picker::Bind(slot,top,32,picker::Page::Make,true);
    EXPECT_EQ(picker::board.count,31);
    EXPECT_NE(slot,4);
}

TEST_F(ItemMouse, HoverUsesPhysicalSlotWithoutPressingAnything) {
    dc::test::PickerItems items(4);
    MenuDrawItemInfo[1] = nullptr;
    board.draw_flag = true;
    int slot = 0, top = 0;
    picker::Bind(slot, top, 4, picker::Page::Shop, true);
    auto clip = ItemBoardClip(&board);
    EXPECT_EQ(BagHit({clip.x+8,clip.y+clip.h/10+1}, &board, 3),2);
    EXPECT_EQ(GamePad__2.GetPadDown(), 0);
}

#ifdef KZ_PORT_RASTER_ONLY
TEST_F(ItemMouse, LayoutMovesBagMouseAndDpadFocusAndEquipmentSlotsTogether) {
    const auto path = std::filesystem::temp_directory_path() /
                      ("dc2_item_layout_" + std::to_string(dc::test::ProcessId()) + ".json");
    struct Restore { ~Restore() { dc2::ui::ResetMenuLayout(); } } restore;
    dc::test::PickerItems entries;
    board.name = const_cast<char *>("itembrd");
    board.draw_flag = board.active = true;
    character.name = const_cast<char *>("max");
    int slot = 0, top = 0;
    picker::Bind(slot, top, 60, picker::Page::Shop, true);
    picker::Navigate(MENU_SELECT_KEY_DOWN, slot, top);
    ASSERT_EQ(slot,1);
    for (int left : {166,0}) {
        std::ofstream(path) << R"({"version":1,"screens":{"item":{"children":[{"id":"bag","left":)"
                            << left << R"(,"top":64}]},"equipment":{"children":[{"id":"panel","left":12,"top":8}]}}})";
        const bool loaded = dc2::ui::LoadMenuLayout(path);
        std::filesystem::remove(path);
        ASSERT_TRUE(loaded);
        const auto clip = ItemBoardClip(&board);
        const auto row = picker::Row(picker::Bounds(left,64),1);
        EXPECT_EQ(clip.x,row.x);
        EXPECT_EQ(BagHit({float(row.x+5),float(row.y+1)},&board,60),slot);
        board.x += 10;
        EXPECT_EQ(ItemBoardClip(&board).x,clip.x+10);
        board.x -= 10;
        EXPECT_EQ(FormPoint(&character, "wep0").x, 42);
        EXPECT_EQ(FormPoint(&character, "wep0").y, 408);
    }
}
#endif

TEST_F(ItemMouse, AllActiveAndEquippedSlotsUseTheirDrawnIconPositions) {
    Tick(-229, 291); // First docked quick item (33,366).
    EXPECT_EQ(class_menu_item_info.key_arg_no, ITEM_MENU_PANEL_ACTIVE_ITEMS);
    EXPECT_EQ(keys.cursor, 0);
    Tick(35, 0);
    EXPECT_EQ(keys.cursor, 1);
    Tick(35, 0);
    EXPECT_EQ(keys.cursor, 2);
    MoveTo(40, 420);
    EXPECT_EQ(class_menu_item_info.key_arg_no, ITEM_MENU_PANEL_EQUIPMENT);
    EXPECT_EQ(keys.cursor, 0);
    Tick(166, 0);
    EXPECT_EQ(keys.cursor, 1);
    EXPECT_EQ(class_menu_item_info.key_arg_no, ITEM_MENU_PANEL_EQUIPMENT);
}

TEST_F(ItemMouse, HoverSoundsOnlyTheMovesTheRetailCursorCheckCannotSee) {
    const int sounds = MenuMouseCursorSounds();
    Tick(-229, 291); // Bag entry 0 to active item 0: the same index on another panel.
    EXPECT_EQ(class_menu_item_info.key_arg_no, ITEM_MENU_PANEL_ACTIVE_ITEMS);
    EXPECT_EQ(keys.cursor, keys.save_cursor);
    EXPECT_EQ(MenuMouseCursorSounds(), sounds + 1);
    Tick(42, 0); // KeyStepLocal sounds a cursor that differs from the saved one.
    EXPECT_EQ(keys.cursor, 1);
    EXPECT_NE(keys.cursor, keys.save_cursor);
    EXPECT_EQ(MenuMouseCursorSounds(), sounds + 1);
    Tick(1, 0);
    EXPECT_EQ(MenuMouseCursorSounds(), sounds + 1);
}

TEST_F(ItemMouse, HoverCharacterSetsTheRetailCharacterTarget) {
    Tick(-116, 150);
    EXPECT_EQ(class_menu_item_info.key_arg_no, ITEM_MENU_PANEL_CHARA);
    EXPECT_EQ(keys.cursor, 0);
}

TEST(ItemPicker, WheelAndCursorRespectBothEnds) {
    EXPECT_EQ(ScrollTop(0, 15, 10, 1), 0);
    EXPECT_EQ(ScrollTop(0, 15, 10, -1), 1);
    EXPECT_EQ(ScrollTop(4, 15, 10, -3), 5);
}

TEST(ItemPicker, WheelTargetsRowImmediatelyWithoutEasing) {
    EXPECT_EQ(WheelTarget({24,48},{10,20,230,260},1,23,0).cursor,2);
}

TEST_F(ItemMouse, ClickAfterWheelSelectsSameSparseSlotAsController) {
    dc::test::PickerItems entries(30);
    for (int i=0; i<30; i+=2) MenuDrawItemInfo[i] = nullptr;
    int slot = 19, top = 0;
    board.draw_flag = true;
    picker::Bind(slot,top,30,picker::Page::Make,true);
    picker::Navigate(MENU_SELECT_KEY_DOWN, slot, top);
    EXPECT_EQ(top,1);
    EXPECT_EQ(slot,21);
    auto clip = ItemBoardClip(&board);
    EXPECT_EQ(BagHit({clip.x+8,clip.y+clip.h-1},&board,15),slot);
}

TEST(ItemPicker, WheelOutsideRowsKeepsCursorVisible) {
    EXPECT_EQ(WheelTarget({10,19},{10,20,230,260},1,15,0).cursor,1);
}

TEST(ItemPicker, VisibleRowsExcludeBothNeighbors) {
    EXPECT_TRUE(VisibleRow(1,1,10));
    EXPECT_FALSE(VisibleRow(0,1,10));
    EXPECT_TRUE(VisibleRow(10,1,10));
    EXPECT_FALSE(VisibleRow(11,1,10));
    EXPECT_FALSE(VisibleRow(-1,0,10));
}

TEST_F(ItemMouse, DragPreviewsSourceAndFollowsDestinationUntilRelease) {
    items[0].item_no = 1;
    items[7].item_no = 2;
    OpenBag(0);
    int target[2]{};
    ASSERT_TRUE(inventory_browser::RowPosition(target,7,true));
    Tick(0,0,1);
    Tick(target[0]-MenuMouseTake().x,target[1]-MenuMouseTake().y,1);
    EXPECT_EQ(keys.cursor,7);
    EXPECT_EQ(inventory_browser::DragItem(class_menu_item_info), &items[0]);
    EXPECT_EQ(GamePad__2.GetPadDown(),0);
    EXPECT_EQ(keys.have_item.item_no,0);
    EXPECT_EQ(items[0].item_no,1);
    EXPECT_EQ(items[7].item_no,2);
}

TEST_F(ItemMouse, ClickAndBackBecomeRetailButtonEdges) {
    items[0].item_no = 1;
    OpenBag(0);
    Tick(0, 0, 1);
    Tick();
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS);
    Tick(0, 0, 2);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CIRCLE);
    GamePad__2.key_lock = 1;
    EXPECT_FALSE(GamePad__2.Down(PAD_CIRCLE));
}

TEST_F(ItemMouse, CommandHoverAndClickUseTheDisplayedMessageRows) {
    auto &menu = class_menu_item_info;
    menu.mode = MENU_ASK_MODE_ITEM_COMMAND;
    menu.ask_para.form = &command;
    menu.ask_para.mes_no = 5;
    menu.ask_para.cmd_num = 3;
    command.draw_flag = true;
    message.text_x = 250;
    message.text_y = 100;
    message.text_w = 100;
    message.font_h = 24;
    message.draw_off_x = message.draw_off_y = 0;
    message.window_mode = MES_WIN_FLOATING;
    message.centering = 0;
    message.cursor = 0;
    Tick(0, 24); // Start at the selected command, then move down one row.
    EXPECT_EQ(message.GetMsgCursor(), 1);
    EXPECT_EQ(keys.cursor, 0);
    Tick(0, 0, 1);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS);
    Tick(150, 0, 0);
    Tick(0, 0, 1);
    EXPECT_EQ(GamePad__2.GetPadDown(), 0);
}

TEST_F(ItemMouse, PadInputAndLockedMenusKeepTheirSelection) {
    GamePad__2.pad[0].button = PAD_RIGHT;
    Tick(80, 0, 1);
    EXPECT_EQ(keys.cursor, 0);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_RIGHT);
    EXPECT_TRUE(GamePad__2.Down(PAD_RIGHT));
    GamePad__2.pad[0].button = 0;
    keys.key_enable = false;
    Tick(80, 0);
    EXPECT_EQ(keys.cursor, 0);
}

TEST_F(ItemMouse, TakingOverAnActiveSlotStartsAtTheRetailHandTip) {
    class_menu_item_info.key_arg_no = ITEM_MENU_PANEL_ACTIVE_ITEMS;
    hand.x = 40;
    hand.y = 60;
    Tick(41, 0);
    EXPECT_EQ(class_menu_item_info.key_arg_no, ITEM_MENU_PANEL_ACTIVE_ITEMS);
    EXPECT_EQ(keys.cursor, 1);
}

TEST_F(ItemMouse, LeavingWhilePressedQuarantinesTheButtonUntilRelease) {
    Tick(1, 0, 1);
    keys.now_mode = MENU_MODE_MAIN_TOWN;
    GamePad__2.MenuModeOff();
    mgEndFrame(nullptr);
    MenuMouseTake();
    MenuMousePadTick();
    InputKeyboardMouse mouse{.mouse_buttons = 1};
    EXPECT_EQ(InputApplyKeyboardMouse({}, mouse).buttons, 0);
    InputSetScriptedDevices({});
    mgEndFrame(nullptr);
    MenuMouseTake();
    MenuMousePadTick();
    EXPECT_NE(InputApplyKeyboardMouse({}, mouse).buttons, 0);
    EXPECT_EQ(GamePad__2.GetPadDown(), 0);
}

TEST_F(ItemMouse, ConfirmationChoicesUseYogaButtons) {
    class_menu_item_info.mode = MENU_ASK_MODE_TRUSH;
    MoveTo(280,236);
    Tick(0,0,1);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS);
    MoveTo(410,236);
    Tick(0,0,1);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CIRCLE);
}

TEST_F(ItemMouse, QuantityBoardWheelAndArrowsUseRetailDirectionKeys) {
    class_menu_item_info.mode = MENU_ASK_MODE_HOW_MUCH;
    MoveTo(450,198);
    Tick(0,0,0,-1);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_DOWN);
    Tick(0,0,1);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_UP);
    MoveTo(265,198);
    Tick(0,0,1);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_DOWN);
}

TEST_F(ItemMouse, ControllerOnlyItemPageDoesNotMoveTheSharedPointerOrigin) {
    Tick();
    EXPECT_FALSE(MenuMouseTake().pointing);
    EXPECT_FLOAT_EQ(MenuMouseTake().x, 256);
    EXPECT_FLOAT_EQ(MenuMouseTake().y, 240);
    keys.now_mode = MENU_MODE_MAIN_TOWN;
    Tick(10, 0);
    EXPECT_FLOAT_EQ(MenuMouseTake().x, 266);
    EXPECT_FLOAT_EQ(MenuMouseTake().y, 240);
}

TEST_F(ItemMouse, CommandRowsFollowDrawnLinePositionsAndWidths) {
    auto &menu = class_menu_item_info;
    menu.mode = MENU_ASK_MODE_ITEM_COMMAND;
    menu.ask_para = {};
    menu.ask_para.form = &command;
    menu.ask_para.mes_no = 5;
    menu.ask_para.cmd_num = 3;
    command.draw_flag = true;
    message.text_x = 250;
    message.text_y = 100;
    message.text_w = 50;
    message.font_h = 24;
    message.cursor = 0;
    message.line_pos_on[2] = 1;
    message.line_pos[2][0] = 300;
    message.line_pos[2][1] = 210;
    message.line_w[2] = 100;
    Tick(65, 100, 1); // (340,212), in the drawn third row, outside text_w.
    EXPECT_EQ(message.GetMsgCursor(), 2);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS);
}

TEST_F(ItemMouse, WeaponAndRodStatsHoverBothColumnsUsingMovedForms) {
    auto              &menu = class_menu_item_info;
    MENUFORMPARTS_TYPE stats[10]{};
    char               names[10][16];
    CMenuPosDataForm   stat_form{};
    stat_form.x = 30;
    stat_form.y = 40;
    stat_form.draw_flag = true;
    stat_form.parts = stats;
    stat_form.parts_num = 10;
    for (int i = 0; i < 10; ++i) {
        std::snprintf(names[i], sizeof(names[i]), "index%d", i);
        stats[i].name = names[i];
        stats[i].x = 70 + (i % 2) * 110;
        stats[i].y = 130 + (i / 2) * 24;
        stats[i].w = 104;
        stats[i].h = 20;
        stats[i].draw_flag = true;
    }
    menu.view_mode = MENU_ITEM_VIEW_WEAPON;
    menu.view_form[2] = &stat_form;
    Tick(-142, 98); // Bag centre (262,75) -> first stat (120,173).
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_WEAPON_STATS);
    EXPECT_EQ(keys.cursor, 0);
    for (int i = 1; i < 10; ++i) {
        Tick(i % 2 ? 110 : -110, i % 2 ? 0 : 24);
        EXPECT_EQ(keys.cursor, i);
        EXPECT_EQ(keys.cursor, i);
        EXPECT_EQ(GamePad__2.GetPadDown(), 0);
    }
    Tick(0, 0, 2);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CIRCLE);
    menu.view_mode = MENU_ITEM_VIEW_FISHING_ROD;
    menu.view_form[5] = &stat_form;
    for (int i = 0; i < 5; ++i) {
        stats[i].x = 70;
        stats[i].y = 130 + i * 24;
    }
    Tick(-110, -96);
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_FISHING_ROD_STATS);
    EXPECT_EQ(keys.cursor, 0);
    Tick(0, 96);
    EXPECT_EQ(keys.cursor, 4);
}

TEST_F(ItemMouse, UnmappedQuestionClickConfirmsCurrentSelection) {
    class_menu_item_info.mode = MENU_ASK_MODE_EXTEND;
    class_menu_item_info.step = 1;
    class_menu_item_info.ask_para.mes_no = -1;
    Tick(10, 10, 1);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS);
    EXPECT_EQ(keys.cursor, 0);
    Tick(0, 0, 2);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CIRCLE);
}

TEST_F(ItemMouse, QuantityRejectsClicksOutsideItsBoard) {
    class_menu_item_info.mode = MENU_ASK_MODE_HOW_MUCH;
    MoveTo(100,100);
    Tick(0,0,1);
    EXPECT_EQ(GamePad__2.GetPadDown(), 0);
    MoveTo(280,236);
    Tick(0,0,1);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS);
}

TEST_F(ItemMouse, FollowupYesNoUsesVisibleMessageInsteadOfStaleAskId) {
    class_menu_item_info.mode = MENU_ASK_MODE_EXTEND;
    class_menu_item_info.ask_para.mes_no = -1;
    CDC2Mes     followup;
    auto *const saved = MenuDCMsg[7];
    auto *const saved_form = MenuMesForm[7];
    MenuDCMsg[7] = &followup;
    MenuMesForm[7] = &command;
    command.draw_flag = true;
    followup.font_h = 24;
    followup.cursor = 0;
    followup.window_mode = MES_WIN_YESNO;
    followup.choice_pos[0][0] = 210;
    followup.choice_pos[0][1] = 150;
    followup.choice_pos[1][0] = 290;
    followup.choice_pos[1][1] = 150;
    Tick(40, 85, 1);
    EXPECT_EQ(followup.cursor, 1);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS);
    MenuDCMsg[7] = saved;
    MenuMesForm[7] = saved_form;
}

TEST_F(ItemMouse, CommandExplanationStillAcceptsConfirmAndCancel) {
    class_menu_item_info.mode = MENU_ASK_MODE_ITEM_COMMAND;
    class_menu_item_info.step = 1;
    class_menu_item_info.ask_para.mes_no = -1;
    Tick(1, 0, 1);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS);
    Tick(0, 0, 2);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CIRCLE);
}

TEST_F(ItemMouse, RidepodSlotsUseYogaRows) {
    class_menu_item_info.view_mode = MENU_ITEM_VIEW_ROBO;
    class_menu_item_info.view_form[3] = &character;
    for (int row = 0; row < 4; ++row) {
        MoveTo(60,165 + 33*row);
        EXPECT_EQ(class_menu_item_info.key_arg_no, ITEM_MENU_PANEL_RIDEPOD_PARTS);
        EXPECT_EQ(keys.cursor, row);
    }
    MoveTo(60,205);
    Tick(0,0,1);
    EXPECT_EQ(keys.cursor, 1);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS);
}

TEST_F(ItemMouse, BuildUpListHoverSelectsBeforeClickConfirms) {
    const auto saved = BuildUpWeaponInfo;
    s16        saved_pos[3][2];
    std::copy(&BuildUpNameXY[0][0], &BuildUpNameXY[0][0] + 6, &saved_pos[0][0]);
    class_menu_item_info.mode = MENU_ASK_MODE_EXTEND;
    class_menu_item_info.ask_para.ask_mode = MENU_ITEM_EXTEND_BUILD_UP;
    BuildUpWeaponInfo.select_num = 3;
    BuildUpWeaponInfo.select_no = 0;
    for (int i = 0; i < 3; ++i) {
        BuildUpNameXY[i][0] = 220;
        BuildUpNameXY[i][1] = 100 + 40 * i;
    }
    const int sounds = MenuMouseCursorSounds();
    Tick(1, 115);
    EXPECT_EQ(BuildUpWeaponInfo.select_no, 2);
    EXPECT_EQ(GamePad__2.GetPadDown(), 0);
    EXPECT_EQ(MenuMouseCursorSounds(), sounds + 1); // The retail step reads the cursor after the mouse.
    Tick(0, 0, 1);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS);
    EXPECT_EQ(MenuMouseCursorSounds(), sounds + 1);
    BuildUpWeaponInfo = saved;
    std::copy(&saved_pos[0][0], &saved_pos[0][0] + 6, &BuildUpNameXY[0][0]);
}

// MenuWeaponBuildUpDraw puts a name board 20 right of and 5 above each recorded name position:
// 0xBE by 0x20 outside Japanese, 0xAC wide in Japanese.
TEST(MenuMouse, BuildUpRowsCoverEachDrawnNameBoard) {
    const short names[3][2] = {
        {262, 80 },
        {262, 158},
        {7,   7  }
    };
    const auto rows = MenuMouseBuildUpRows(names, 2, LANG_ENGLISH);
    EXPECT_TRUE(rows[0].Contains(262, 75));
    EXPECT_TRUE(rows[0].Contains(471.9f, 106.9f));
    EXPECT_FALSE(rows[0].Contains(472, 90));
    EXPECT_FALSE(rows[0].Contains(261.9f, 90));
    EXPECT_FALSE(rows[0].Contains(300, 107));
    EXPECT_TRUE(rows[1].Contains(300, 153));
    EXPECT_EQ(MenuMouseHit(rows, 300, 130), -1); // Between the boards.
    EXPECT_EQ(MenuMouseHit(rows, 10, 10), -1);   // Past count, the third row is empty.
    EXPECT_FLOAT_EQ(MenuMouseBuildUpRows(names, 2, LANG_JAPANESE)[0].w, 0xAC + 20);
    EXPECT_FLOAT_EQ(MenuMouseBuildUpRows(names, 9, LANG_ENGLISH)[2].w, 0xBE + 20);
    EXPECT_FLOAT_EQ(MenuMouseBuildUpRows(names, -1, LANG_ENGLISH)[0].w, 0);
}

TEST_F(ItemMouse, BuildUpClicksConfirmOnlyOnRowsAndRightClickBacksOut) {
    const auto saved = BuildUpWeaponInfo;
    const int  saved_language = LanguageCode;
    s16        saved_pos[3][2];
    std::copy(&BuildUpNameXY[0][0], &BuildUpNameXY[0][0] + 6, &saved_pos[0][0]);
    LanguageCode = LANG_ENGLISH;
    class_menu_item_info.mode = MENU_ASK_MODE_EXTEND;
    class_menu_item_info.ask_para.ask_mode = MENU_ITEM_EXTEND_BUILD_UP;
    BuildUpWeaponInfo.select_num = 2;
    BuildUpWeaponInfo.select_no = 1;
    BuildUpWeaponInfo.enable[0] = BuildUpWeaponInfo.enable[1] = false; // Both "???": retail refuses them.
    const s16 names[2][2] = {
        {262, 80 },
        {262, 158}
    };
    std::copy(&names[0][0], &names[0][0] + 4, &BuildUpNameXY[0][0]);

    MoveTo(460, 100); // The right end of the first board.
    EXPECT_EQ(BuildUpWeaponInfo.select_no, 0);
    MoveTo(240, 170); // Left of the second board, past its gap: no target.
    EXPECT_EQ(BuildUpWeaponInfo.select_no, 0);
    Tick(0, 0, 1);
    EXPECT_EQ(GamePad__2.GetPadDown(), 0);
    EXPECT_EQ(BuildUpWeaponInfo.select_no, 0);
    Tick();
    MoveTo(300, 180);
    EXPECT_EQ(BuildUpWeaponInfo.select_no, 1);
    Tick(0, 0, 1); // Retail Cross handles the refusal and its sound.
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS);
    Tick();
    Tick(0, 0, 2);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CIRCLE);
    EXPECT_EQ(BuildUpWeaponInfo.select_no, 1);

    BuildUpWeaponInfo = saved;
    LanguageCode = saved_language;
    std::copy(&saved_pos[0][0], &saved_pos[0][0] + 6, &BuildUpNameXY[0][0]);
}

TEST_F(ItemMouse, CommandMessageIdIsCheckedBeforeIndexingTheMessageTable) {
    class_menu_item_info.mode = MENU_ASK_MODE_ITEM_COMMAND;
    class_menu_item_info.ask_para.form = &command;
    command.draw_flag = true;
    for (int id : {-1, 9}) {
        class_menu_item_info.ask_para.mes_no = id;
        Tick(1, 0, 1);
        EXPECT_EQ(GamePad__2.GetPadDown(), 0);
        Tick(0, 0);
    }
}

TEST_F(ItemMouse, UnselectableFollowupAcceptsClickEvenWhenOriginalCommandIsHidden) {
    class_menu_item_info.mode = MENU_ASK_MODE_ITEM_COMMAND;
    class_menu_item_info.step = 1;
    class_menu_item_info.ask_para.mes_no = 5;
    command.draw_flag = false;
    CDC2Mes          followup;
    CMenuPosDataForm followup_form{};
    auto *const      saved = MenuDCMsg[7];
    auto *const      saved_form = MenuMesForm[7];
    MenuDCMsg[7] = &followup;
    MenuMesForm[7] = &followup_form;
    followup_form.draw_flag = true;
    followup.cursor = -1;
    Tick(1, 0, 1);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS);
    MenuDCMsg[7] = saved;
    MenuMesForm[7] = saved_form;
}

TEST_F(ItemMouse, RodPointsRejectBackgroundAndAcceptStatHit) {
    auto &menu = class_menu_item_info;
    menu.mode = MENU_ASK_MODE_ROD_POINTS;
    menu.view_mode = MENU_ITEM_VIEW_FISHING_ROD;
    CMenuPosDataForm   form{};
    MENUFORMPARTS_TYPE stat{};
    form.draw_flag = stat.draw_flag = true;
    form.parts = &stat;
    form.parts_num = 1;
    stat.name = const_cast<char *>("index0");
    stat.x = 100;
    stat.y = 100;
    stat.w = 100;
    stat.h = 24;
    menu.view_form[5] = &form;
    Tick(0, 0, 1);
    EXPECT_EQ(GamePad__2.GetPadDown(), 0);
    Tick(0, 0);
    Tick(-140, 35, 1);
    EXPECT_EQ(keys.cursor, 0);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS);
    menu.view_form[5] = nullptr;
}

TEST_F(ItemMouse, RodPointHoverLeavesTheSoundToTheRetailCursorCheck) {
    auto &menu = class_menu_item_info;
    menu.mode = MENU_ASK_MODE_ROD_POINTS;
    menu.view_mode = MENU_ITEM_VIEW_FISHING_ROD;
    CMenuPosDataForm   form{};
    MENUFORMPARTS_TYPE stat{};
    form.draw_flag = stat.draw_flag = true;
    form.parts = &stat;
    form.parts_num = 1;
    stat.name = const_cast<char *>("index0");
    stat.x = stat.y = 100;
    stat.w = 100;
    stat.h = 24;
    menu.view_form[5] = &form;
    Tick(-140, 35);
    keys.cursor = 2; // Move the stat cursor with the keyboard.
    const int sounds = MenuMouseCursorSounds();
    Tick(1, 0);
    EXPECT_EQ(keys.cursor, 0);
    EXPECT_NE(keys.cursor, keys.save_cursor);   // KeyStepLocal sounds this move...
    EXPECT_EQ(MenuMouseCursorSounds(), sounds); // ...so the mouse does not.
    menu.view_form[5] = nullptr;
}

TEST_F(ItemMouse, RodWheelSpendsRefundsAndKeepsRetailPointLimits) {
    auto         &menu = class_menu_item_info;
    const auto    saved_spectol = SpectolInfoStay;
    CGameDataUsed rod{};
    rod.data.weapon.attribute[0] = 98;
    rod.data.weapon.fusion_point = 250;
    SpectolInfoStay = rod;
    menu.view_weapon = &rod;
    menu.mode = MENU_ASK_MODE_ROD_POINTS;
    menu.view_mode = MENU_ITEM_VIEW_FISHING_ROD;
    keys.key_enable = true;
    keys.cursor = 0;
    CMenuPosDataForm   form{};
    MENUFORMPARTS_TYPE stat{};
    form.draw_flag = stat.draw_flag = true;
    form.parts = &stat;
    form.parts_num = 1;
    stat.name = const_cast<char *>("index0");
    stat.x = stat.y = 100;
    stat.w = 100;
    stat.h = 24;
    menu.view_form[5] = &form;
    Tick(-140, 35);
    auto wheel = [&](float amount) {
        Tick(0, 0, 0, amount);
        keys.CheckSelectKey();
        const int key = keys.CheckLRKey();
        EXPECT_EQ(key, amount > 0 ? MENU_SELECT_KEY_RIGHT : MENU_SELECT_KEY_LEFT);
        menu.PushKey(key, 0);
        Tick();
    };
    wheel(1);
    EXPECT_EQ(rod.data.weapon.attribute[0], 99);
    EXPECT_EQ(rod.data.weapon.fusion_point, 150);
    wheel(100); // A large wheel sample is still one bounded retail action.
    EXPECT_EQ(rod.data.weapon.attribute[0], 100);
    EXPECT_EQ(rod.data.weapon.fusion_point, 50);
    wheel(1);
    EXPECT_EQ(rod.data.weapon.attribute[0], 100);
    EXPECT_EQ(rod.data.weapon.fusion_point, 50);
    wheel(-1);
    EXPECT_EQ(rod.data.weapon.attribute[0], 99);
    EXPECT_EQ(rod.data.weapon.fusion_point, 150);
    wheel(-1);
    wheel(-1); // Cannot refund points already present on entry.
    EXPECT_EQ(rod.data.weapon.attribute[0], 98);
    EXPECT_EQ(rod.data.weapon.fusion_point, 250);
    rod.data.weapon.fusion_point = 99;
    wheel(1);
    EXPECT_EQ(rod.data.weapon.attribute[0], 98);
    EXPECT_EQ(rod.data.weapon.fusion_point, 99);
    Tick(300, 0, 0, 1);
    EXPECT_EQ(GamePad__2.GetPadDown(), 0);
    SpectolInfoStay = saved_spectol;
    menu.view_form[5] = nullptr;
}

namespace {
// A page form whose parts sit relative to its origin, as the item menu's layout places them.
struct PagePart {
    const char *name = nullptr;
    float       x = 0, y = 0, w = 0, h = 0;
};

struct PageForm {
    CMenuPosDataForm                  form{};
    std::array<MENUFORMPARTS_TYPE, 3> parts{};

    PageForm(const PageForm &) = delete; // form.parts points into this object.

    PageForm(float x, float y, std::initializer_list<PagePart> named) {
        form.x = x;
        form.y = y;
        form.draw_flag = true;
        form.parts = parts.data();
        for (const auto &named_part : named) {
            auto &part = parts.at(form.parts_num++);
            part.name = const_cast<char *>(named_part.name);
            part.x = named_part.x;
            part.y = named_part.y;
            part.w = named_part.w;
            part.h = named_part.h;
            part.draw_flag = true;
        }
    }
};

// The English item layout, menu/1/itemmn0.pac/item.cfg.json: each page's settled
// position (its FORM_ACTDEF into the menu) and the parts the hit areas use.
// The other PAL languages match; Japanese places the pages higher.
PageForm WeaponPage() { return {-10, 258, {{.name = "chrpos", .x = 46, .y = -96}}}; } // form_view1

PageForm RodPage() { return {-10, 258, {{.name = "chrpos", .x = 46, .y = -66}}}; } // form_view4

PageForm MonsterPage() { return {24, 352, {{.name = "chr_cur", .x = 4, .y = -178}}}; } // form_view3

PageForm RidepodPage() { // form_view2
    return {
        24, 352, {{.name = "chr_cur", .x = 18, .y = -178}, {.name = "c_w0", .x = -16, .y = 0}, {.name = "c_w1", .x = 134, .y = 45}}
    };
}

PageForm MaxPage() { // form_view00
    return {
        24, 352, {{.name = "c_i0", .x = 5, .y = -302}, {.name = "c_w0", .x = -21, .y = 27}, {.name = "esa0", .x = 31, .y = 84, .w = 24, .h = 30}}
    };
}
} // namespace

TEST_F(ItemMouse, WeaponPageModelIsTheRetailWeaponTarget) {
    auto    &menu = class_menu_item_info;
    PageForm weapon = WeaponPage();
    menu.view_mode = MENU_ITEM_VIEW_WEAPON;
    menu.view_form[2] = &weapon.form;
    items[0].item_no = 1;
    OpenBag(0);
    Tick(0, 0, 1);
    Tick(110 - MenuMouseTake().x, 160 - MenuMouseTake().y, 1);
    EXPECT_EQ(GamePad__2.GetPadDown(),0);
    EXPECT_EQ(inventory_browser::DragItem(class_menu_item_info), &items[0]);
    keys.have_item.item_no = 1;
    Tick(0, 0, 1);
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_WEAPON);
    EXPECT_EQ(class_menu_item_info.key_arg_no, ITEM_MENU_PANEL_WEAPON);
    EXPECT_EQ(keys.cursor, 0);
    Tick();
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS); // Retail's use-on-weapon, with its fusion question.
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_WEAPON);
}

TEST_F(ItemMouse, WeaponModelStopsAboveTheBoardAndRodUsesItsOwnPage) {
    auto    &menu = class_menu_item_info;
    PageForm weapon = WeaponPage();
    menu.view_mode = MENU_ITEM_VIEW_WEAPON;
    menu.view_form[2] = &weapon.form;
    Tick(-152, 165); // (110,240): the durability bar, under the model's area.
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_BAG);
    Tick(0, -4);
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_WEAPON);
    weapon.form.draw_flag = false;
    Tick(0, 0, 1);
    EXPECT_EQ(GamePad__2.GetPadDown(), 0); // A hidden page has no target to confirm.
    PageForm rod = RodPage();
    menu.view_mode = MENU_ITEM_VIEW_FISHING_ROD;
    menu.view_form[5] = &rod.form;
    Tick(0, 1);
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_FISHING_ROD);
    EXPECT_EQ(class_menu_item_info.key_arg_no, ITEM_MENU_PANEL_FISHING_ROD);
}

TEST_F(ItemMouse, DropOnCharacterSendsTheRetailUseOnCharacterKeys) {
    items[0].item_no = 1;
    OpenBag(0);
    Tick(0, 0, 1);
    Tick(140 - MenuMouseTake().x, 230 - MenuMouseTake().y, 1);
    EXPECT_EQ(GamePad__2.GetPadDown(),0);
    EXPECT_EQ(inventory_browser::DragItem(class_menu_item_info), &items[0]);
    keys.have_item.item_no = 1;
    Tick(0, 0, 1);
    EXPECT_EQ(class_menu_item_info.key_arg_no, ITEM_MENU_PANEL_CHARA);
    Tick();
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS);
    EXPECT_EQ(class_menu_item_info.key_arg_no, ITEM_MENU_PANEL_CHARA);
}

TEST_F(ItemMouse, RidepodAndMonsterModelsAreTheirPagesUseTargets) {
    auto    &menu = class_menu_item_info;
    PageForm robo = RidepodPage();
    menu.view_mode = MENU_ITEM_VIEW_ROBO;
    menu.view_form[3] = &robo.form;
    Tick(-102, 155); // (160,230), beside the four part rows.
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_RIDEPOD);
    EXPECT_EQ(keys.cursor, 0);
    MoveTo(40,165);
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_RIDEPOD_PARTS);
    MoveTo(40,340); // The name row is outside the model.
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_RIDEPOD_PARTS);
    Tick(0, -7); // (40,333), just above the name, is the ridepod again.
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_RIDEPOD);
    EXPECT_EQ(class_menu_item_info.key_arg_no, ITEM_MENU_PANEL_RIDEPOD);
    PageForm monster = MonsterPage();
    menu.view_mode = MENU_ITEM_VIEW_MONSTER;
    menu.view_form[4] = &monster.form;
    Tick(60, -100); // (100,233).
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_MONSTER);
    EXPECT_EQ(class_menu_item_info.key_arg_no, ITEM_MENU_PANEL_MONSTER);
}

TEST_F(ItemMouse, BaitSlotNeedsMaxsRodAndItsDrawnPart) {
    auto    &menu = class_menu_item_info;
    PageForm max = MaxPage();
    menu.view_form[0] = &max.form;
    auto  save = std::make_unique<CSaveData>();
    auto *saved = PortActiveSaveData;
    PortActiveSaveData = save.get();
    Tick(-195, 375); // (67,450), the bait icon, but no rod is equipped.
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_BAG);
    save->user_data.chara_data[USER_CHARA_MAX].equip[CHARA_EQUIP_MELEE].item_no = ITEM_ID_FISHING_ROD;
    max.parts[2].draw_flag = false;
    Tick(0, 1);
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_BAG);
    max.parts[2].draw_flag = true;
    Tick(0, 1);
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_FISHING_BAIT);
    EXPECT_EQ(class_menu_item_info.key_arg_no, ITEM_MENU_PANEL_FISHING_BAIT);
    menu.view_mode = MENU_ITEM_VIEW_MONICA; // Monica's page has no bait.
    menu.sub_view = 1;
    menu.view_form[1] = &max.form;
    menu.key_arg_no = ITEM_MENU_PANEL_BAG;
    Tick(0, 1);
    EXPECT_EQ(menu.key_arg_no, ITEM_MENU_PANEL_BAG);
    PortActiveSaveData = saved;
}

TEST_F(ItemMouse, ModelAreasEndAtTheExtractedLayoutsNeighbours) {
    auto        &menu = class_menu_item_info;
    const Target weapon{.panel = ITEM_MENU_PANEL_WEAPON, .cursor = 0};
    const Target rod{.panel = ITEM_MENU_PANEL_FISHING_ROD, .cursor = 0};
    PageForm     weapon_page = WeaponPage();
    PageForm     rod_page = RodPage();
    menu.view_mode = MENU_ITEM_VIEW_WEAPON;
    menu.view_form[2] = &weapon_page.form;
    // chrpos is at (36,162): the area is x 28-208, from the bag's first row (y 50)
    // to the durability bar 20 above the board (y 238).
    EXPECT_EQ(PanelAt(28, 50), weapon);
    EXPECT_EQ(PanelAt(207.5f, 237.5f), weapon);
    EXPECT_EQ(PanelAt(27.5f, 100), miss);
    EXPECT_EQ(PanelAt(208, 100), miss);
    EXPECT_EQ(PanelAt(110, 49.5f), miss);
    EXPECT_EQ(PanelAt(110, 238), miss);
    EXPECT_EQ(PanelAt(242, 100), miss); // The bag's left edge.
    menu.view_mode = MENU_ITEM_VIEW_FISHING_ROD;
    menu.view_form[5] = &rod_page.form;
    EXPECT_EQ(PanelAt(110, 80), rod); // The rod's chrpos is 30 lower.
    EXPECT_EQ(PanelAt(110, 79.5f), miss);
    EXPECT_EQ(PanelAt(207.5f, 237.5f), rod);
    EXPECT_EQ(PanelAt(208, 200), miss);

    // chr_cur is at y 174: the area is x 8-188 (c_w0's left edge) and y 110-336,
    // stopping at the name row above the part slots at y 352.
    PageForm robo_page = RidepodPage();
    PageForm monster_page = MonsterPage();
    menu.view_mode = MENU_ITEM_VIEW_ROBO;
    menu.view_form[3] = &robo_page.form;
    const Target ridepod{.panel = ITEM_MENU_PANEL_RIDEPOD, .cursor = 0};
    const Target monster{.panel = ITEM_MENU_PANEL_MONSTER, .cursor = 0};
    EXPECT_EQ(PanelAt(8, 110), ridepod);
    EXPECT_EQ(PanelAt(187.5f, 335.5f), ridepod);
    EXPECT_EQ(PanelAt(7.5f, 200), miss);
    EXPECT_EQ(PanelAt(188, 200), miss);
    EXPECT_EQ(PanelAt(100, 109.5f), miss);
    EXPECT_EQ(PanelAt(40, 336), miss);
    EXPECT_EQ(PanelAt(40, 165), (Target{ITEM_MENU_PANEL_RIDEPOD_PARTS, 0}));
    menu.view_mode = MENU_ITEM_VIEW_MONSTER;
    menu.view_form[4] = &monster_page.form;
    EXPECT_EQ(PanelAt(8, 110), monster);
    EXPECT_EQ(PanelAt(187.5f, 335.5f), monster);
    EXPECT_EQ(PanelAt(188, 200), miss);
    EXPECT_EQ(PanelAt(100, 336), miss);

    // esa0 is a 24x30 icon at (55,436), with a 4-unit margin.
    PageForm max_page = MaxPage();
    menu.view_mode = MENU_ITEM_VIEW_MAX;
    menu.view_form[0] = &max_page.form;
    auto  save = std::make_unique<CSaveData>();
    auto *saved = PortActiveSaveData;
    PortActiveSaveData = save.get();
    save->user_data.chara_data[USER_CHARA_MAX].equip[CHARA_EQUIP_MELEE].item_no = ITEM_ID_FISHING_ROD;
    const Target bait{.panel = ITEM_MENU_PANEL_FISHING_BAIT, .cursor = 0};
    EXPECT_EQ(PanelAt(51, 432), bait);
    EXPECT_EQ(PanelAt(82.5f, 469.5f), bait);
    EXPECT_EQ(PanelAt(83, 450), miss);
    // The staggered PAL gauges cross the centre of the weapon pair.
    EXPECT_EQ(PanelAt(145, 402), (Target{ITEM_MENU_PANEL_EQUIPMENT, 0}));
    EXPECT_EQ(PanelAt(105, 445), (Target{ITEM_MENU_PANEL_EQUIPMENT, 1}));
    EXPECT_EQ(PanelAt(67, 470), miss);
    PortActiveSaveData = saved;
}

namespace {
// Retail's own pickup, refusal and return run around the mouse. Its synthesis
// question needs the game's message data, so the tests open it, and answer it,
// with the state CheckSpectolFusion and its Yes, No and Circle leave.
class ItemMouseReturn : public ItemMouse {
protected:
    static constexpr int       kSphere = 1, kWeapon = 8; // Bag cells.
    std::unique_ptr<CSaveData> save = std::make_unique<CSaveData>();
    CSaveData                 *saved_save = PortActiveSaveData;
    CUserDataManager          *saved_user = MenuUserDataManPtr;
    int                        saved_language = LanguageCode;
    CMenuMoveItem              move;
    CMenuPosDataForm           move_forms[2]{};
    MENUFORMPARTS_TYPE         move_parts[2][2]{}, held_parts[3]{};

    void SetUp() override {
        ItemMouse::SetUp();
        PortActiveSaveData = save.get();
        MenuUserDataManPtr = &save->user_data;
        LanguageCode = 1; // PAL English, where Cross confirms.
        for (int i = 0; i < 2; ++i) {
            move_parts[i][0].name = const_cast<char *>("item");
            move_parts[i][1].name = const_cast<char *>("num");
            move_forms[i].parts = move_parts[i];
            move_forms[i].parts_num = 2;
            move.form[i] = &move_forms[i];
        }
        MenuMoveItemPtr = &move;
        keys.key_enable = true;
        keys.have_icon = &held_parts[0];
        keys.have_shadow = &held_parts[1];
        keys.have_num = &held_parts[2];
        keys.InitHaveData();
        auto &sphere = items[kSphere];
        sphere.item_no = ITEM_ID_SPECTOL;
        sphere.used_type = USED_ITEM_TYPE_ATTACH;
        sphere.item_type = ITEM_DATA_SPECTOL;
        items[kWeapon].item_no = 2;
        items[kWeapon].used_type = USED_ITEM_TYPE_WEAPON;
        OpenBag(kSphere);
    }

    void TearDown() override {
        PortActiveSaveData = saved_save;
        MenuUserDataManPtr = saved_user;
        LanguageCode = saved_language;
        ItemMouse::TearDown();
    }

    // Retail's item key step for this frame's buttons. A return's move lands at once.
    void Retail() {
        if (move.move_on) {
            for (auto &form : move_forms) {
                form.x = form.next_x;
                form.y = form.next_y;
            }
            move.CheckMove();
            return;
        }
        keys.CheckSelectKey();
        if (const int push = keys.CheckPushButton()) {
            class_menu_item_info.PushKey(keys.select_key, push);
        }
    }

    void Frame(float dx = 0, float dy = 0, unsigned buttons = 0) {
        Tick(dx, dy, buttons);
        Retail();
    }

    // Pickup is deferred until a valid release.
    void DragSphereTo(float x, float y) {
        Tick(0,0,1);
        Tick(0,6,1);
        ASSERT_EQ(keys.have_item.item_no,0);
        ASSERT_EQ(items[kSphere].item_no,ITEM_ID_SPECTOL);
        Tick(x - MenuMouseTake().x,y - MenuMouseTake().y,1);
        Tick();
        ASSERT_EQ(GamePad__2.GetPadDown(),PAD_CROSS);
    }

    void AskToSynthesise() {
        int pos[2]{};
        ASSERT_TRUE(inventory_browser::RowPosition(pos,kWeapon,true));
        DragSphereTo(pos[0],pos[1]);
        class_menu_item_info.mode = MENU_ASK_MODE_FUSION;
        class_menu_item_info.ask_para.mes_no = -1; // Its rows aren't modelled: a click answers.
        for (int i = 0; i < 4; ++i) {
            Frame(1, 0);
        }
        EXPECT_EQ(keys.have_item.item_no, ITEM_ID_SPECTOL); // No return while the question is open.
        EXPECT_EQ(items[kSphere].item_no, 0);
        EXPECT_FALSE(move.move_on);
    }

    // Spheres wherever they are: in the bag, on the cursor or moving.
    int Spheres() {
        int count = keys.have_item.item_no == ITEM_ID_SPECTOL;
        for (const auto &item : items) {
            count += item.item_no == ITEM_ID_SPECTOL;
        }
        for (const auto &info : move.info) {
            count += info.active && info.item.item_no == ITEM_ID_SPECTOL;
        }
        return count;
    }

    void ExpectSphereBackInItsCell() {
        for (int i = 0; i < 3; ++i) {
            Frame(1, 0); // The return, then its move landing.
        }
        EXPECT_EQ(items[kSphere].item_no, ITEM_ID_SPECTOL);
        EXPECT_EQ(keys.have_item.item_no, 0);
        EXPECT_EQ(items[kWeapon].item_no, 2);
        EXPECT_FALSE(move.move_on);
        EXPECT_EQ(Spheres(), 1);
    }


};
} // namespace

TEST_F(ItemMouseReturn, ConsumedHeldItemIsNotReturned) {
    AskToSynthesise();
    MoveTo(280,236);
    Tick(0, 0, 1);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CROSS);
    keys.InitHaveData(); // Retail's Yes attaches the sphere to the weapon.
    class_menu_item_info.mode = MENU_ASK_MODE_NONE;
    for (int i = 0; i < 3; ++i) {
        Frame(1, 0);
    }
    EXPECT_EQ(items[kSphere].item_no, 0);
    EXPECT_EQ(keys.have_item.item_no, 0);
    EXPECT_EQ(items[kWeapon].item_no, 2);
    EXPECT_FALSE(move.move_on);
    EXPECT_EQ(Spheres(), 0);
}

TEST_F(ItemMouseReturn, NoReturnsTheSphereToItsCell) {
    AskToSynthesise();
    MoveTo(410,236);
    Tick(0, 0, 1);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CIRCLE);
    class_menu_item_info.mode = MENU_ASK_MODE_NONE; // Retail's No keeps the sphere carried.
    ExpectSphereBackInItsCell();
}

TEST_F(ItemMouseReturn, CircleReturnsTheSphereToItsCell) {
    AskToSynthesise();
    Tick(0, 0, 2);
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CIRCLE);
    class_menu_item_info.mode = MENU_ASK_MODE_NONE;
    ExpectSphereBackInItsCell();
}

TEST_F(ItemMouseReturn, RetailRefusalReturnsTheItemToItsCell) {
    DragSphereTo(140, 230); // Max, who cannot use a sphere.
    Retail();
    EXPECT_EQ(class_menu_item_info.key_arg_no, ITEM_MENU_PANEL_CHARA);
    EXPECT_EQ(class_menu_item_info.mode, MENU_ASK_MODE_NONE);
    EXPECT_EQ(keys.have_item.item_no, ITEM_ID_SPECTOL); // Refused, still carried.
    ExpectSphereBackInItsCell();
}

TEST_F(ItemMouseReturn, PadCancelDuringQuestionReturnsSphereExactlyOnce) {
    AskToSynthesise();
    GamePad__2.pad[0].button = PAD_CIRCLE;
    Tick(); // The pad answers instead.
    EXPECT_EQ(GamePad__2.GetPadDown(), PAD_CIRCLE);
    class_menu_item_info.mode = MENU_ASK_MODE_NONE;
    GamePad__2.previous_pad[0].button = PAD_CIRCLE;
    Tick();
    GamePad__2.pad[0].button = GamePad__2.previous_pad[0].button = 0;
    ExpectSphereBackInItsCell();
}

TEST_F(ItemMouseReturn, PadDuringTheDragKeepsTheSphereInTheBag) {
    Tick(0,0,1);
    Tick(0,6,1);
    EXPECT_EQ(inventory_browser::DragItem(class_menu_item_info), &items[kSphere]);
    GamePad__2.pad[0].button = PAD_RIGHT;
    Tick(40,40,1);
    GamePad__2.pad[0].button = 0;
    Tick();
    EXPECT_EQ(GamePad__2.GetPadDown(),0);
    EXPECT_EQ(keys.have_item.item_no,0);
    EXPECT_EQ(items[kSphere].item_no,ITEM_ID_SPECTOL);
    EXPECT_EQ(Spheres(),1);
}

TEST_F(ItemMouse, ItemCommandMarksStayWithinTheirDeclaredTable) {
    auto &menu = class_menu_item_info;
    menu.mode = MENU_ASK_MODE_ITEM_COMMAND;
    menu.step = 0;
    menu.ask_para.mes_no = 5;
    menu.ask_para.cmd_num = static_cast<s16>(std::size(menu.ask_para.cmd_mark));
    for (auto &mark : menu.ask_para.cmd_mark) {
        mark = 1;
    }
    message.SetMsgCursor(0);
    message.item_mes[0] = ITEM_MENU_COMMAND_MSG_BASE;
    message.item_mes[1] = -1;
    EXPECT_EQ(menu.MenuItemCommandSelectCore(0, 0), 0);
    for (std::size_t index = 0; index < std::size(menu.ask_para.cmd_mark); ++index) {
        EXPECT_TRUE(message.line_color[index] == 0x80DC4848 || message.line_color[index] == 0x80686A6B);
    }
}
