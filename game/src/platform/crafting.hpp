#pragma once

class CUserDataManager;
struct INVENT_MATERIAL_LIST;

namespace dc2::gameplay {
enum class CraftResult { Made, MissingMaterials, NoSpace };
int CraftLimit(CUserDataManager &user, int output, const INVENT_MATERIAL_LIST &recipe);
CraftResult Craft(CUserDataManager &user, int output, const INVENT_MATERIAL_LIST &recipe,
                  int count, int &firstSlot);
}
