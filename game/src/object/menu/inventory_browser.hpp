#pragma once

#include <cstdint>
#include "menu_mouse_item.hpp"

class CUserDataManager;
class CMenuItemInfo;
class CGameDataUsed;
class CBaseMenuClass;

namespace dc2::ui { struct Rect; }
template<class T> class mgRect;

namespace inventory_browser {
void ItemIcon(int id, dc2::ui::Rect box);
void StoredIcon(CGameDataUsed &item, mgRect<float> rect, int alpha = 128);

// Session-scoped acquisition order by item type. Identical copies share their type's last acquisition.
void RecordAcquisition(const CUserDataManager &owner, int item);
void ResetAcquisitions(const CUserDataManager &owner);

// The shared gameplay dispatcher and quick-loadout picker consume this selection.
void OpenList();
int PanelCount(int panel);
void Navigate(CMenuItemInfo &menu, int directions);
bool RowPosition(int *pos, int place, bool center);
bool UseList(const CMenuItemInfo &menu);
menumouse::Target EquipmentTarget(const CMenuItemInfo &menu);
bool CommandsActive(const CBaseMenuClass &menu);
int CommandIndex(const CBaseMenuClass &menu);
void SetCommandIndex(const CBaseMenuClass &menu, int index);
bool CommandMouse(CMenuItemInfo &menu, float x, float y, bool moved, int pressed, float wheel, int &pad);

bool PointerOrigin(const CMenuItemInfo &menu, float &x, float &y);

menumouse::Target HitRow(CMenuItemInfo &menu, float x, float y);
menumouse::Target HitEquipment(CMenuItemInfo &menu, float x, float y);
void FocusPlace(int place);
CGameDataUsed *DragItem(CMenuItemInfo &menu);
bool QuestionMouse(CMenuItemInfo &menu, float x, float y, int pressed, float wheel, int &pad);
int Answer(CBaseMenuClass &menu, int panel);

// Return true when the browser owns the pointer; pad is a synthetic gamepad press, if any.
bool Mouse(CMenuItemInfo &menu, float x, float y, int pressed, float wheel, int &pad);

} // namespace inventory_browser
