#pragma once

#include <cstdint>

class CUserDataManager;
class CMenuItemInfo;

namespace inventory_browser {

// Session-scoped acquisition order by item type. Identical copies share their type's last acquisition.
void RecordAcquisition(const CUserDataManager &owner, int item);
void ResetAcquisitions(const CUserDataManager &owner);

// Return true when the browser owns the pointer; pad is a synthetic gamepad press, if any.
bool Mouse(const CMenuItemInfo &menu, float x, float y, int pressed, float wheel, int &pad);

} // namespace inventory_browser
