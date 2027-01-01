#include <unordered_map>
#include <unordered_set>
// clang-format off
#include "platform/content_registry.hpp"
#include "platform/item_definitions.hpp"
#include "platform/weapon_ids.hpp"
#include "platform/gameplay_balance.hpp"
#include "platform/native_config.hpp"
// clang-format on

#include "common.h"
#include "mw_runtime.h"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>

#include "dataread.hpp"
#include "gamedata.hpp"
#include "mainloop.hpp"
#include "menucommon.hpp"
#include "mg_memory.hpp"
#include "savedata.hpp"
#include "text/bounded.hpp"
#include "userdata.hpp"

s8 etcitem_spectol_table[0x1A9][2] = {
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {11, 2},
    {11, 2},
    {11, 2},
    {0,  2},
    {11, 2},
    {11, 2},
    {6,  2},
    {3,  2},
    {2,  2},
    {6,  2},
    {11, 2},
    {5,  2},
    {2,  2},
    {1,  2},
    {5,  2},
    {1,  2},
    {11, 2},
    {11, 2},
    {10, 2},
    {4,  2},
    {3,  2},
    {0,  2},
    {2,  2},
    {4,  2},
    {0,  2},
    {1,  2},
    {1,  2},
    {4,  2},
    {11, 2},
    {10, 2},
    {4,  2},
    {5,  2},
    {1,  1},
    {1,  1},
    {4,  2},
    {0,  2},
    {4,  2},
    {10, 2},
    {10, 2},
    {2,  2},
    {3,  2},
    {5,  2},
    {0,  2},
    {0,  2},
    {4,  2},
    {4,  2},
    {1,  2},
    {4,  2},
    {3,  2},
    {3,  2},
    {6,  2},
    {3,  2},
    {11, 2},
    {1,  1},
    {0,  2},
    {0,  2},
    {0,  2},
    {3,  2},
    {4,  2},
    {4,  2},
    {1,  1},
    {1,  1},
    {1,  1},
    {3,  2},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {4,  2},
    {4,  2},
    {4,  2},
    {3,  2},
    {6,  2},
    {0,  2},
    {1,  2},
    {5,  2},
    {11, 2},
    {5,  2},
    {0,  2},
    {0,  2},
    {2,  2},
    {3,  2},
    {2,  2},
    {2,  2},
    {2,  2},
    {2,  2},
    {5,  2},
    {5,  2},
    {4,  2},
    {1,  2},
    {1,  2},
    {2,  2},
    {3,  2},
    {0,  2},
    {11, 2},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {6,  2},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {11, 2},
    {11, 2},
    {11, 2},
    {11, 2},
    {11, 2},
    {11, 2},
    {11, 2},
    {11, 2},
    {11, 2},
    {11, 2},
    {11, 2},
    {11, 2},
    {11, 2},
    {11, 2},
    {11, 2},
    {0,  2},
    {6,  2},
    {6,  2},
    {1,  2},
    {0,  2},
    {11, 2},
    {10, 1},
    {7,  2},
    {5,  2},
    {1,  2},
    {7,  2},
    {11, 2},
    {0,  2},
    {4,  2},
    {0,  2},
    {1,  2},
    {2,  2},
    {3,  2},
    {5,  2},
    {7,  2},
    {4,  2},
    {6,  2},
    {0,  2},
    {10, 0},
    {11, 2},
    {5,  2},
    {11, 2},
    {10, 1},
    {11, 2},
    {6,  2},
    {11, 2},
    {11, 2},
    {11, 2},
    {3,  2},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {0,  2},
    {1,  1},
    {1,  1},
    {7,  2},
    {1,  1},
    {6,  2},
    {6,  2},
    {7,  2},
    {4,  2},
    {0,  2},
    {6,  2},
    {6,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {2,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {7,  2},
    {0,  2},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  1},
    {0,  2},
    {0,  3},
    {4,  2},
    {4,  2},
    {4,  2},
    {0,  2},
    {0,  2},
    {0,  2},
    {4,  2},
    {4,  2},
    {4,  2},
    {10, 2},
    {10, 2},
    {10, 2},
    {10, 2},
    {10, 2},
    {10, 2},
    {2,  2},
    {2,  2},
    {2,  2},
    {3,  2},
    {3,  2},
    {3,  2},
    {5,  2},
    {5,  2},
    {5,  2},
    {0,  2},
    {0,  2},
    {0,  2},
    {0,  2},
    {0,  2},
    {0,  2},
    {1,  1},
    {1,  1},
    {1,  1},
    {1,  2},
};

/**
 *
 * Common item entry receiving script values.
 *
 */
CDataCommon *comdatapt;

/**
 *
 * Number of common item entries parsed.
 *
 */
int comdatapt_num;

CDataWeapon *SpiWeaponPt;

CDataItem *SpiItemPt;

CDataAttach *SpiAttach;

CDataRoboPart *SpiRoboPart;

CDataBreedFish *SpiFish;

CGameData GameItemDataManage;

/**
 *
 * Common records for the master item catalog.
 *
 */
std::vector<CDataCommon> local_com_itemdata(1);

/**
 *
 * Usable item records loaded from item data scripts.
 *
 */
std::vector<CDataItem> local_itemdata(1);

/**
 *
 * Weapon records loaded from weapon data scripts.
 *
 */
std::vector<CDataWeapon> local_weapondata(1);

/**
 *
 * Attachment records loaded from attachment data scripts.
 *
 */
std::vector<CDataAttach> local_attachdata(1);

/**
 *
 * Ridepod part records loaded from part data scripts.
 *
 */
std::vector<CDataRoboPart> local_robodata(1);

/**
 *
 * Breedable fish records loaded from fish data scripts.
 *
 */
std::vector<CDataBreedFish> local_fishdata(1);

/**
 *
 * Guard values loaded from guard data scripts.
 *
 */
std::vector<short> local_guarddata(1);

/**
 *
 * Lookup from item numbers to common-record indices.
 *
 */
std::vector<short> local_itemdatano_converttable(2, -1);

/**
 *
 * Command-message offsets offered for each item command group.
 *
 */
static signed char ItemCmdMsgTbl[33][8] = {
    {2,  3,  4,  9,  23, 26, 1,  -1},
    {9,  3,  1,  -1, 0,  0,  0,  0 },
    {10, 9,  26, 1,  -1, 0,  0,  0 },
    {15, 16, 5,  9,  1,  -1, 0,  0 },
    {5,  9,  1,  -1, 0,  0,  0,  0 },
    {30, 3,  1,  -1, 0,  0,  0,  0 },
    {2,  3,  9,  1,  -1, 0,  0,  0 },
    {3,  26, 34, -1, 0,  0,  0,  0 },
    {2,  9,  1,  -1, 0,  0,  0,  0 },
    {11, -1, 0,  0,  0,  0,  0,  0 },
    {12, -1, 0,  0,  0,  0,  0,  0 },
    {13, 5,  1,  -1, 0,  0,  0,  0 },
    {14, 45, 42, 9,  26, 1,  -1, 0 },
    {19, 5,  9,  1,  -1, 0,  0,  0 },
    {2,  3,  46, 26, 1,  -1, 0,  0 },
    {25, 9,  1,  -1, -1, 0,  0,  0 },
    {10, 22, 9,  26, 1,  -1, 0,  0 },
    {20, 5,  9,  1,  -1, 0,  0,  0 },
    {15, -1, 0,  0,  0,  0,  0,  0 },
    {16, -1, 0,  0,  0,  0,  0,  0 },
    {15, 16, -1, 0,  0,  0,  0,  0 },
    {29, -1, 0,  0,  0,  0,  0,  0 },
    {10, 3,  4,  9,  26, 1,  -1, 0 },
    {22, 9,  1,  -1, 0,  0,  0,  0 },
    {9,  1,  -1, 0,  0,  0,  0,  0 },
    {37, 9,  1,  -1, 0,  0,  0,  0 },
    {38, -1, 0,  0,  0,  0,  0,  0 },
    {43, 9,  1,  -1, 0,  0,  0,  0 },
    {44, 9,  1,  -1, 0,  0,  0,  0 },
    {15, 16, 1,  -1, 0,  0,  0,  0 },
    {47, -1, 0,  0,  0,  0,  0,  0 },
    {19, 20, 9,  1,  -1, 0,  0,  0 },
    {48, -1, 0,  0,  0,  0,  0,  0 },
};

CGameData *GetGameDataPt() {
    return &GameItemDataManage;
}

CDataItem::CDataItem() {
    use_flags = 0;
    action_flags = 0;
    value[0] = 0;
    value[1] = 0;
    value[2] = 0;
}

CDataAttach::CDataAttach() {
    memset(this, 0, sizeof(*this));
}

CDataWeapon::CDataWeapon() {
    memset(this, 0, sizeof(*this));
    durability = 20;
    levelup_exp = 20;
}

int CDataRoboPart::GetOffsetNo() { return this->offset_no; }

CDataBreedFish::CDataBreedFish() {
    memset(this, 0, sizeof(*this));
}

void CGameData::Initialize() {
    max_item_no = 0;
    if (this == &GameItemDataManage) {
        local_itemdatano_converttable.assign(2, -1);
        comdatapt_num = 0;
        comdatapt = local_com_itemdata.data();
    }
    common_data = local_com_itemdata.data();
    common_num = 0;
    item_data = local_itemdata.data();
    item_num = 0;
    weapon_data = local_weapondata.data();
    weapon_num = 0;
    guard_data = local_guarddata.data();
    guard_num = 0;
    attach_data = local_attachdata.data();
    attach_num = 0;
    robo_data = local_robodata.data();
    robo_num = 0;
    fish_data = local_fishdata.data();
    fish_num = 0;
    InitItemMes(1, 1);
}

/**
 *
 * Loads and interprets a game item data script.
 *
 */
int LoadGameDataAnalyze(char *name);

void CGameData::InitItemMes(int clear, int unused) {
    if (clear) {
        if (common_data == local_com_itemdata.data()) {
            for (auto &item : local_com_itemdata) item.name = nullptr;
        } else {
            for (int i = 0; i < common_num; ++i) common_data[i].name = nullptr;
        }
    }
}

CDataCommon *CGameData::GetCommonData(int item_no) {
    short index = {};

    if (!IsSavedItemId(item_no) || static_cast<size_t>(item_no) >= local_itemdatano_converttable.size()) {
        return nullptr;
    }

    index = local_itemdatano_converttable[item_no];

    if (!common_data || index < 0 || static_cast<size_t>(index) >= (common_data == local_com_itemdata.data() ? local_com_itemdata.size() : common_num)) return nullptr;

    return common_data + index;
}

int CGameData::GetDataType(int item_no) {
    CDataCommon *common = GetCommonData(item_no);

    if (common != nullptr) {
        return common->type;
    }

    return 0U;
}

int CGameData::GetDataTypeStartListNo(int type) {
    if (common_data == nullptr) {
        return 0;
    }
    for (std::size_t index = 0; index < common_num; ++index) {
        if (common_data[index].type == type) {
            return common_data[index].item_no;
        }
    }

    return 0;
}

CDataCommon *GetCommonItemData(int item_no) {
    return GameItemDataManage.GetCommonData(item_no);
}

CDataItem *GetItemInfoData(int item_no) {
    return GameItemDataManage.GetItemData(item_no);
}

CDataWeapon *GetWeaponInfoData(int item_no) {
    return GameItemDataManage.GetWeaponData(item_no);
}

CDataRoboPart *GetRoboPartInfoData(int item_no) {
    return GameItemDataManage.GetRoboData(item_no);
}

CDataBreedFish *GetBreedFishInfoData(int item_no) {
    return GameItemDataManage.GetFishData(item_no);
}

std::optional<std::string> ItemFileName(int item_no, int variant) {
    CDataCommon *record = GetCommonItemData(item_no);
    if (record == nullptr) {
        return std::nullopt;
    }
    std::string name(dc2::text::View(record->file_name));
    CSaveData  *save_data = GetSaveData();
    if ((record->type == ITEM_DATA_MAX_CLOTHES || record->type == ITEM_DATA_MONICA_CLOTHES) &&
        save_data != nullptr && save_data->GetBitFlag(SAVE_FLAG_COSTUME_UNLOCK) != 0) {
        name += 't';
    }
    if (variant == 1) {
        name += ".gltf";
    }
    return name;
}

std::optional<std::string> ItemFilePath(int item_no, int variant) {
    CDataCommon *record = GetCommonItemData(item_no);
    auto         name = ItemFileName(item_no, 0);
    if (record == nullptr || !name) {
        return std::nullopt;
    }
    const int type = ConvertUsedItemType(record->type);
    if (variant == 1 && type == USED_ITEM_TYPE_WEAPON) {
        return "wep_t/" + *name + "_item.gltf";
    }
    if (variant == 1 && (record->type == ITEM_DATA_ROBO_ARM || record->type == ITEM_DATA_ROBO_LEG)) {
        return "wep_t/" + *name + ".gltf";
    }
    const char *directory = type == USED_ITEM_TYPE_WEAPON || type == USED_ITEM_TYPE_COSTUME
                                ? "mainchr/"
                            : type == USED_ITEM_TYPE_ROBO_PART ? "dungeon/robo/"
                                                               : "item/";
    return std::string(directory) + *name + ".gltf";
}

int GetItemDataType(int item_no) {
    return GameItemDataManage.GetDataType(item_no);
}

unsigned int GetItemDataAttribute(int item_no) {
    CDataCommon *record = {};

    record = GameItemDataManage.GetCommonData(item_no);

    if (record != nullptr) {
        return record->attribute;
    }

    return 0;
}

int ConvertUsedItemType(int item_type) {
    int type = {};

    type = USED_ITEM_TYPE_NONE;

    if (item_type > ITEM_DATA_NONE && item_type < ITEM_DATA_MAX_CLOTHES) {
        type = USED_ITEM_TYPE_WEAPON;
    } else if (item_type >= ITEM_DATA_MAX_CLOTHES && item_type < ITEM_DATA_ROBO_CORE) {
        type = USED_ITEM_TYPE_COSTUME;
    } else if (item_type > ITEM_DATA_ROBO_CORE && item_type <= ITEM_DATA_ROBO_ENERGY_PACK) {
        type = USED_ITEM_TYPE_ROBO_PART;
    } else if ((item_type >= ITEM_DATA_CRYSTAL && item_type <= ITEM_DATA_COIN) || item_type == ITEM_DATA_MONSTER_DROP) {
        type = USED_ITEM_TYPE_ATTACH;
    } else if (item_type == ITEM_DATA_ROBO_CORE || item_type >= ITEM_DATA_GEORAMA_MATERIAL) {
        type = USED_ITEM_TYPE_ITEM;
    }

    if (item_type == ITEM_DATA_GIFT_BOX) {
        type = USED_ITEM_TYPE_GIFT_BOX;
    } else if (item_type == ITEM_DATA_FISH) {
        type = USED_ITEM_TYPE_FISH;
    } else if (item_type == ITEM_DATA_BOILED) {
        type = USED_ITEM_TYPE_BOILED;
    }

    return type;
}

int GetItemMessageNo(int item_no, int message_kind) {
    static short msg_offsettbl[3] = {0, 10000, 0};
    CDataCommon *record = {};

    record = GameItemDataManage.GetCommonData(item_no);

    if (record == nullptr) {
        return -1;
    }

    return record->message_no + msg_offsettbl[message_kind];
}

char *GetItemMessage(int item_no) {
    CDataCommon *record = {};

    record = GameItemDataManage.GetCommonData(item_no);

    if (record != nullptr) {
        return record->name;
    }

    return nullptr;
}

int GetItemIconNo(int item_no) {
    CDataCommon *common = GameItemDataManage.GetCommonData(item_no);

    if (common != nullptr) {
        return common->icon_no;
    }

    return -1;
}

void SetItemSpectolPoint(int item_no, ATTACH_USED *used, int multiplier) {
    item_no = dc2::catalog::TemplateId(item_no);
    int index = {};
    int list_no = {};
    int points = {};

    // Only retail items have entries in the miscellaneous synthesis table.
    if (item_no > 0 && item_no <= static_cast<int>(std::size(etcitem_spectol_table)) && used != nullptr) {
        index = item_no - 1;
        list_no = etcitem_spectol_table[index][0];
        points = etcitem_spectol_table[index][1];

        if (list_no >= 0 && list_no < 8) {
            used->attribute[list_no] = points * multiplier;
        }

        if (list_no >= 10 && list_no < 12) {
            used->status[list_no - 10] = points * multiplier;
        }
    }
}

int ItemCmdMsgSet(int group, int *messages) {
    int count = {};
    int i = {};

    count = 0;

    for (i = 0; i < 8; i++) {
        messages[i] = ItemCmdMsgTbl[group][i] + 5000;

        if (messages[i] < 5000) {
            break;
        }

        count++;
    }

    messages[i] = -1;
    return count;
}

int GetMenuCommandMsg(int item_no, int *message_list) {
    int count = {};
    int type = {};

    count = 0;
    type = GetItemDataType(item_no);

    switch (type) {
        case ITEM_DATA_MAX_MELEE:
        case ITEM_DATA_MAX_GUN:
        case ITEM_DATA_MONICA_MELEE:
        case ITEM_DATA_MONICA_MAGIC:
            count = ItemCmdMsgSet(0, message_list);

            if (item_no == ITEM_ID_FISHING_ROD || item_no == ITEM_ID_LURE_ROD) {
                count = ItemCmdMsgSet(14, message_list);
            }

            break;
        case ITEM_DATA_MAX_CLOTHES:
        case ITEM_DATA_MAX_HAT:
        case ITEM_DATA_MAX_SHOES:
        case ITEM_DATA_MONICA_CLOTHES:
        case ITEM_DATA_MONICA_ACCESSORY:
        case ITEM_DATA_MONICA_BOOTS:
            count = ItemCmdMsgSet(8, message_list);
            break;
        case ITEM_DATA_CRYSTAL:
        case ITEM_DATA_GEM:
        case ITEM_DATA_MONSTER_DROP:
            count = ItemCmdMsgSet(1, message_list);
            break;
        case ITEM_DATA_COIN:
            count = ItemCmdMsgSet(24, message_list);
            break;
        case ITEM_DATA_SPECTOL:
            count = ItemCmdMsgSet(5, message_list);
            break;
        case ITEM_DATA_ROBO_CORE:
            count = ItemCmdMsgSet(7, message_list);
            break;
        case ITEM_DATA_ROBO_BODY:
        case ITEM_DATA_ROBO_LEG:
            count = ItemCmdMsgSet(2, message_list);
            break;
        case ITEM_DATA_ROBO_ARM:
            count = ItemCmdMsgSet(22, message_list);
            break;
        case ITEM_DATA_ROBO_ENERGY_PACK:
            count = ItemCmdMsgSet(16, message_list);
            break;
        case ITEM_DATA_RECOVERY:
            count = ItemCmdMsgSet(3, message_list);
            break;
        case ITEM_DATA_GEORAMA_MATERIAL:
        case ITEM_DATA_THROWING:
        case ITEM_DATA_POWDER:
        case ITEM_DATA_AMULET:
        case ITEM_DATA_DUNGEON_KEY:
        case ITEM_DATA_KEY_ITEM:
        case ITEM_DATA_ETC:
            if (item_no == ITEM_ID_MELEE_REPAIR) {
                count = ItemCmdMsgSet(13, message_list);
            } else if (item_no == ITEM_ID_GUN_REPAIR || item_no == ITEM_ID_MAGIC_REPAIR) {
                count = ItemCmdMsgSet(17, message_list);
            } else if (item_no == ITEM_ID_RIDEPOD_FUEL) {
                count = ItemCmdMsgSet(23, message_list);
            } else if (item_no == ITEM_ID_FRUIT_OF_EDEN) {
                count = ItemCmdMsgSet(20, message_list);
            } else if (item_no == ITEM_ID_POTATO_PIE) {
                count = ItemCmdMsgSet(18, message_list);
            } else if (item_no == ITEM_ID_WITCH_PARFAIT) {
                count = ItemCmdMsgSet(19, message_list);
            } else if (item_no == ITEM_ID_NOTEBOOK) {
                count = ItemCmdMsgSet(21, message_list);
            } else if (item_no == ITEM_ID_HEART_THROB_CHERRY || item_no == ITEM_ID_MELLOW_BANANA || item_no == ITEM_ID_RESURRECTION_POWDER) {
                count = ItemCmdMsgSet(3, message_list);
            } else if (item_no == ITEM_ID_INSIDE_SCOOP_MEMO) {
                count = ItemCmdMsgSet(26, message_list);
            } else if (item_no == ITEM_ID_SHIELD_KIT) {
                count = ItemCmdMsgSet(25, message_list);
            } else if (item_no == ITEM_ID_ESCAPE_POWDER) {
                count = ItemCmdMsgSet(27, message_list);
            } else if (item_no == ITEM_ID_SEAL_BREAKING_SCROLL) {
                count = ItemCmdMsgSet(28, message_list);
            } else if (item_no == ITEM_ID_MONSTER_NOTES) {
                count = ItemCmdMsgSet(30, message_list);
            } else if (item_no == ITEM_ID_LEVEL_UP_POWDER) {
                count = ItemCmdMsgSet(31, message_list);
            } else {
                count = ItemCmdMsgSet(4, message_list);
            }

            break;
        case ITEM_DATA_AQUARIUM:
            count = ItemCmdMsgSet(9, message_list);
            break;
        case ITEM_DATA_BADGE_BOX:
            count = ItemCmdMsgSet(10, message_list);
            break;
        case ITEM_DATA_GIFT_BOX:
            count = ItemCmdMsgSet(11, message_list);
            break;
        case ITEM_DATA_FISH:
            count = ItemCmdMsgSet(12, message_list);
            break;
        case ITEM_DATA_LURE:
            count = ItemCmdMsgSet(15, message_list);
            break;
        case ITEM_DATA_BOILED:
            count = ItemCmdMsgSet(29, message_list);
            break;
    }

    return count;
}

int CheckItemEquip(int chara, int item_no) {
    if (GetItemInfoData(item_no) == nullptr) {
        return false;
    }

    if (item_no == ITEM_ID_GUN_REPAIR) {
        if (chara != USER_CHARA_MAX) {
            return false;
        }
    } else if (item_no == ITEM_ID_MAGIC_REPAIR) {
        if (chara != USER_CHARA_MONICA) {
            return false;
        }
    } else if (item_no == ITEM_ID_CAMERA) {
        if (chara != USER_CHARA_MAX) {
            return false;
        }
    }

    return true;
}

int SearchItemByName(char *name) {
    int          item_no = {};
    CDataCommon *record = {};

    for (item_no = 1; static_cast<size_t>(item_no) < local_itemdatano_converttable.size(); item_no++) {
        record = GetCommonItemData(item_no);

        if (record != nullptr) {
            char *item_name = record->name;

            if (item_name != nullptr && strcmp(item_name, name) == 0) {
                return item_no;
            }
        }
    }

    return -1;
}

int GetRidePodCore(int index) {
    static s16 table[8] = {ITEM_ID_CORE, ITEM_ID_IMPROVED_CORE, ITEM_ID_CORE_II, ITEM_ID_CORE_III,
                           ITEM_ID_SUPER_CORE, ITEM_ID_HYPER_CORE, ITEM_ID_MASTER_GRADE_CORE, -1};

    if (index < 0 || index > 6) {
        return 0;
    }

    return table[index];
}

/**
 *
 * Clears item use effect flags and values.
 *
 */
static void Init_USEITEM_EFFECT(USEITEM_EFFECT *effect) {
    effect->target_flags = 0;
    effect->use_flags = 0;
    effect->action_flags = 0;
    effect->value[3] = 0;
    effect->value[2] = 0;
    effect->value[1] = 0;
    effect->value[0] = 0;
}

int GetUsedItemAfterEffect(int item_no, USEITEM_EFFECT *effect) {
    CDataItem *data = {};

    Init_USEITEM_EFFECT(effect);
    data = GetItemInfoData(item_no);

    if (data == nullptr || effect == nullptr) {
        return false;
    }

    effect->action_flags = data->action_flags;
    effect->use_flags = data->use_flags;
    effect->target_flags = data->target_flags;
    effect->value[0] = data->value[0];
    effect->value[1] = data->value[1];
    effect->value[2] = data->value[2];
    return true;
}

void CItemUseTarget::SetPtr(int new_type, void *new_ptr) {
    type = new_type;
    target.data = nullptr;

    if (type == ITEM_USE_TARGET_CHARA) {
        target.data = new_ptr;
    }

    if (type == ITEM_USE_TARGET_ITEM) {
        target.data = new_ptr;
    }

    if (type == ITEM_USE_TARGET_ROBO) {
        target.data = new_ptr;
    }

    if (type == ITEM_USE_TARGET_MONSTER) {
        target.data = new_ptr;
    }
}

// clang-format off
// nlohmann must precede the game headers, whose macros it would otherwise see.
// clang-format on

#include "common.h"
#include "mw_runtime.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#include "arena_root.hpp"
#include "dataread.hpp"
#include "gamedata.hpp"
#include "mainloop.hpp"
#include "menucommon.hpp"
#include "mg_memory.hpp"
#include "platform/arena.hpp"
#include "stubs/gamedata.hpp"

namespace {
// Reuse each name buffer on language changes when the translated text fits.
// A longer translation can grow its own buffer without moving other names.
std::unordered_map<int, std::vector<char>> item_names;

/**
 * Values one COM row gives a common item record.
 */
struct CommonRecord {
    int                        item_no;         /**< Item number the record describes. */
    int                        type;            /**< Item type. */
    int                        list_no;         /**< Entry of the item in its family's table. */
    int                        active_set;      /**< Non-zero when the item can be set as an active item. */
    int                        stack_num;       /**< Count one stack holds. */
    int                        max_num;         /**< Largest count one owned entry holds, before the weapon limit. */
    int                        icon_texture_no; /**< Texture of the item's icon. */
    int                        icon_no;         /**< Menu icon of the item. */
    int                        message_no;      /**< Base number of the item's messages. */
    std::optional<std::string> file_name;       /**< Base name of the item's model files, when given. */
    int                        attribute;       /**< ITEM_ATTRIBUTE bits. */
};

/**
 * Typed contents of an item_common document.
 */
struct CommonTable {
    std::optional<int>        count;   /**< COMINIT count, which also restarts the table when given. */
    std::vector<CommonRecord> records; /**< Records in table order. */
};

/**
 * Values the seven rows of one weapon give its record.
 */
struct WeaponRecord {
    int                               durability;           /**< Starting durability gauge. */
    int                               levelup_exp;          /**< Experience needed to level up. */
    std::array<int, 2>                status;               /**< Starting first two parameters. */
    std::array<int, 2>                status_max;           /**< Limits of the first two parameters. */
    std::array<int, 8>                attribute;            /**< Starting attribute parameters. */
    std::array<int, 8>                attribute_max;        /**< Limits of the attribute parameters. */
    float                             initial_fusion_point; /**< Synthesis points granted at creation. */
    int                               pallet_color;         /**< Colour palette of the model. */
    int                               unk_47;               /**< Value stored in CDataWeapon::unk_47. */
    int                               fusion_point;         /**< Synthesis points gained per level. */
    int                               special;              /**< Special ability bits. */
    std::optional<int>                attack_type;          /**< Attack type, or none for 0. */
    std::optional<int>                model_no;             /**< Model number, or none for 0. */
    std::array<int, 3>                buildup_weapon;       /**< Weapons this weapon builds up into. */
    std::optional<std::array<int, 3>> buildup_monster;      /**< Monsters required to build up, when given. */
};

/**
 * Effect values one ITEM row gives a usable item.
 */
struct UsableItemRecord {
    int                item_no;      /**< Item number. */
    int                use_flags;    /**< Use effects, before the cure-all bit expands. */
    int                action_flags; /**< ITEM_ACTION_FLAG bits. */
    int                target_flags; /**< ITEM_TARGET_FLAG bits. */
    std::array<int, 3> value;        /**< Effect amounts. */
};

/**
 * Values the three rows of one attachment give its record.
 */
struct AttachmentRecord {
    std::array<int, 2> status;    /**< First two parameters added to a weapon. */
    std::array<int, 8> attribute; /**< Attribute parameters added to a weapon. */
    int                special;   /**< Special ability bits. */
};

/**
 * Values one RB_PARTS row gives a ridepod part; which are set depends on the part type.
 */
struct RidepodPartRecord {
    int                item_no;      /**< Item number. */
    int                type;         /**< Part type: 0 body, 1 arm, 2 leg, 3 energy pack. */
    int                use_capacity; /**< Energy capacity used when fitted. */
    int                offset_no;    /**< Joint and sound file number. */
    int                defence;      /**< Defence of a type 0 part. */
    int                durability;   /**< Durability of a type 1 part. */
    int                attack;       /**< Attack of a type 1 part. */
    int                durable;      /**< Durable value of a type 1 part. */
    std::array<int, 8> attribute;    /**< Attribute parameters of a type 1 part. */
    int                attack_type;  /**< Attack type of a type 1 part. */
    int                unk_4;        /**< CDataRoboPart::unk_4 of a type 2 part. */
    int                move_type;    /**< Movement type of a type 2 part. */
    int                energy;       /**< Energy of a type 3 part. */
};

/**
 * Values one FISH row gives a fish record.
 */
struct FishRecord {
    int                item_no;   /**< Item number. */
    float              size;      /**< Standard size. */
    int                unk_4;     /**< CDataBreedFish::unk_4. */
    int                battle;    /**< Base battle ability. */
    int                boost;     /**< Base boost ability. */
    int                endurance; /**< Base endurance. */
    int                tenacity;  /**< Base tenacity. */
    int                stamina;   /**< Base stamina. */
    std::optional<int> unk_10;    /**< CDataBreedFish::unk_10, when given. */
};

/**
 * Guard value one GRD row gives an item.
 */
struct GuardRecord {
    int item_no; /**< Item number. */
    int value;   /**< Guard value. */
};

/**
 * A table whose leading count command sets its loaded count independently of its rows.
 */
template <typename Row>
struct CountedTable {
    int              count; /**< Count the table's count command gives. */
    std::vector<Row> rows;  /**< Rows in script order. */
};

/**
 * Typed contents of any item table document.
 */
using ItemTable = std::variant<CommonTable, CountedTable<WeaponRecord>, CountedTable<UsableItemRecord>, CountedTable<AttachmentRecord>,
                               CountedTable<RidepodPartRecord>, CountedTable<FishRecord>, CountedTable<GuardRecord>>;

/**
 * Display name one MES_SYS row gives an item.
 */
struct ItemMessage {
    int                        item_no; /**< Item number. */
    std::optional<std::string> name;    /**< CP932 name, or none when the operand was not text. */
};

/**
 * Typed contents of an item_messages document.
 */
struct ItemMessages {
    std::vector<ItemMessage> messages; /**< Names in script order. */
};

/**
 * Reads a fixed-length integer array member.
 */
template <std::size_t N>
std::array<int, N> IntArray(const native_config::Json &object, const char *key) {
    return native_config::Ints<N>(object, key);
}

/**
 * Parses an item_common document.
 */
CommonTable ParseCommon(const native_config::Json &document) {
    using namespace native_config;
    CommonTable table{.count = OptionalInt(document, "count"), .records = {}};
    std::unordered_set<int> seen;
    for (const auto &entry : Array(document, "records")) {
        CommonRecord record{.item_no = Int(entry, "item_no"), .type = Int(entry, "type"), .list_no = Int(entry, "list_no"), .active_set = Int(entry, "active_set"), .stack_num = Int(entry, "stack_num"), .max_num = Int(entry, "max_num"), .icon_texture_no = Int(entry, "icon_texture_no"), .icon_no = Int(entry, "icon_no"), .message_no = Int(entry, "message_no"), .file_name = OptionalText(entry, "file_name"), .attribute = Int(entry, "attribute")};
        if (!IsSavedItemId(record.item_no) || !seen.insert(record.item_no).second) {
            throw std::runtime_error("duplicate or out-of-range item ID " + std::to_string(record.item_no));
        }
        if (record.item_no == ITEM_ID_BACK_ROOM_KEY || record.type < 0 || record.type > ITEM_DATA_BOILED ||
            record.type == 31 || record.list_no < 0 || record.list_no > MaxSavedItemId)
            throw std::runtime_error("invalid common record " + std::to_string(record.item_no));
        if (record.file_name && record.file_name->size() >= sizeof(CDataCommon::file_name)) {
            throw std::runtime_error("file_name does not fit the common item record");
        }
        table.records.push_back(std::move(record));
    }
    return table;
}

/**
 * Parses a weapons document.
 */
CountedTable<WeaponRecord> ParseWeapons(const native_config::Json &document) {
    using namespace native_config;
    CountedTable<WeaponRecord> table{.count = Int(document, "count"), .rows = {}};
    const auto &rows = Array(document, "weapons");
    if (table.count < 0 || table.count > MaxSavedItemId + 1 || rows.size() != static_cast<std::size_t>(table.count)) {
        throw std::runtime_error("invalid weapon table count");
    }
    for (const auto &weapon : rows) {
        const auto                       &special = At(weapon, "special");
        std::optional<std::array<int, 3>> monster;
        if (weapon.contains("buildup_monster")) {
            monster = IntArray<3>(weapon, "buildup_monster");
        }
        table.rows.push_back({.durability = Int(weapon, "durability"), .levelup_exp = Int(weapon, "levelup_exp"), .status = IntArray<2>(weapon, "status"), .status_max = IntArray<2>(weapon, "status_max"), .attribute = IntArray<8>(weapon, "attribute"), .attribute_max = IntArray<8>(weapon, "attribute_max"), .initial_fusion_point = Float(special, "initial_fusion_point"), .pallet_color = Int(special, "pallet_color"), .unk_47 = Int(special, "unk_47"), .fusion_point = Int(special, "fusion_point"), .special = Int(special, "special"), .attack_type = OptionalInt(special, "attack_type"), .model_no = OptionalInt(special, "model_no"), .buildup_weapon = IntArray<3>(weapon, "buildup_weapon"), .buildup_monster = monster});
        for (int target : table.rows.back().buildup_weapon) {
            if (target < -1 || target > MaxSavedItemId || target == ITEM_ID_BACK_ROOM_KEY)
                throw std::runtime_error("invalid Build Up target " + std::to_string(target));
        }
    }
    return table;
}

/**
 * Parses an items document.
 */
CountedTable<UsableItemRecord> ParseItems(const native_config::Json &document) {
    using namespace native_config;
    CountedTable<UsableItemRecord> table{.count = Int(document, "count"), .rows = {}};
    for (const auto &item : Array(document, "items")) {
        table.rows.push_back({.item_no = Int(item, "item_no"), .use_flags = Int(item, "use_flags"), .action_flags = Int(item, "action_flags"), .target_flags = Int(item, "target_flags"), .value = IntArray<3>(item, "value")});
    }
    return table;
}

/**
 * Parses an attachments document.
 */
CountedTable<AttachmentRecord> ParseAttachments(const native_config::Json &document) {
    using namespace native_config;
    CountedTable<AttachmentRecord> table{.count = Int(document, "count"), .rows = {}};
    for (const auto &attachment : Array(document, "attachments")) {
        table.rows.push_back({.status = IntArray<2>(attachment, "status"), .attribute = IntArray<8>(attachment, "attribute"), .special = Int(attachment, "special")});
    }
    return table;
}

/**
 * Parses a ridepod_parts document, reading the fields its part type has.
 */
CountedTable<RidepodPartRecord> ParseRidepodParts(const native_config::Json &document) {
    using namespace native_config;
    CountedTable<RidepodPartRecord> table{.count = Int(document, "count"), .rows = {}};
    for (const auto &part : Array(document, "parts")) {
        RidepodPartRecord record{};
        record.item_no = Int(part, "item_no");
        record.type = Int(part, "type");
        record.use_capacity = Int(part, "use_capacity");
        record.offset_no = Int(part, "offset_no");
        switch (record.type) {
            case 0:
                record.defence = Int(part, "defence");
                break;
            case 1:
                record.durability = Int(part, "durability");
                record.attack = Int(part, "attack");
                record.durable = Int(part, "durable");
                record.attribute = IntArray<8>(part, "attribute");
                record.attack_type = Int(part, "attack_type");
                break;
            case 2:
                record.unk_4 = Int(part, "unk_4");
                record.move_type = Int(part, "move_type");
                break;
            case 3:
                record.energy = Int(part, "energy");
                break;
            default:
                break;
        }
        table.rows.push_back(record);
    }
    return table;
}

/**
 * Parses a fish document.
 */
CountedTable<FishRecord> ParseFish(const native_config::Json &document) {
    using namespace native_config;
    CountedTable<FishRecord> table{.count = Int(document, "count"), .rows = {}};
    for (const auto &fish : Array(document, "fish")) {
        table.rows.push_back({.item_no = Int(fish, "item_no"), .size = Float(fish, "size"), .unk_4 = Int(fish, "unk_4"), .battle = Int(fish, "battle"), .boost = Int(fish, "boost"), .endurance = Int(fish, "endurance"), .tenacity = Int(fish, "tenacity"), .stamina = Int(fish, "stamina"), .unk_10 = OptionalInt(fish, "unk_10")});
    }
    return table;
}

/**
 * Parses a guards document.
 */
CountedTable<GuardRecord> ParseGuards(const native_config::Json &document) {
    using namespace native_config;
    CountedTable<GuardRecord> table{.count = Int(document, "count"), .rows = {}};
    for (const auto &guard : Array(document, "guards")) {
        table.rows.push_back({.item_no = Int(guard, "item_no"), .value = Int(guard, "value")});
    }
    return table;
}

/**
 * Parses an item_messages document.
 */
ItemMessages ParseMessages(const native_config::Json &document) {
    using namespace native_config;
    ItemMessages messages;
    for (const auto &message : Array(document, "messages")) {
        messages.messages.push_back({.item_no = Int(message, "item_no"), .name = OptionalText(message, "name")});
    }
    return messages;
}

/**
 * Parser of one item table kind.
 */
struct ItemTableKind {
    const char *kind;                                        /**< Document kind. */
    ItemTable (*parse)(const native_config::Json &document); /**< Parses a document of the kind. */
};

/**
 * Parses a document with one kind's parser into the item table variant.
 */
template <auto Parse>
ItemTable ParseAs(const native_config::Json &document) {
    return Parse(document);
}

/**
 * Every item table kind LoadGameDataAnalyze accepts.
 */
constexpr std::array kItemTableKinds{
    ItemTableKind{.kind = "item_common",   .parse = ParseAs<ParseCommon>      },
    ItemTableKind{.kind = "weapons",       .parse = ParseAs<ParseWeapons>     },
    ItemTableKind{.kind = "items",         .parse = ParseAs<ParseItems>       },
    ItemTableKind{.kind = "attachments",   .parse = ParseAs<ParseAttachments> },
    ItemTableKind{.kind = "ridepod_parts", .parse = ParseAs<ParseRidepodParts>},
    ItemTableKind{.kind = "fish",          .parse = ParseAs<ParseFish>        },
    ItemTableKind{.kind = "guards",        .parse = ParseAs<ParseGuards>      },
};

/**
 * Parses an item table document of whichever item table kind it declares.
 */
ItemTable ParseItemTable(const native_config::Json &document) {
    const auto        found = document.is_object() ? document.find("kind") : document.end();
    const auto        kind = found != document.end() && found->is_string() ? found->get<std::string>() : std::string();
    const auto *const entry = std::ranges::find_if(kItemTableKinds, [&](const ItemTableKind &item) { return kind == item.kind; });
    if (entry == kItemTableKinds.end()) {
        native_config::CheckKind(document, "item table");
        throw std::runtime_error("configuration is not an item table document");
    }
    native_config::CheckKind(document, entry->kind);
    return entry->parse(document);
}

/**
 * Reads the highest-priority valid item table a game path names.
 */
std::optional<ItemTable> ReadItemTable(const std::string &game_name) {
    const auto  path = native_config::GamePath(game_name.c_str());
    std::string relative = path ? *path : game_name;
    if (!relative.ends_with(".json")) {
        relative += ".json";
    }
    std::vector<std::string> names;
    const auto               documents = native_config::Candidates(relative, names);
    for (std::size_t index = 0; index < documents.size(); ++index) {
        try {
            return ParseItemTable(*documents[index]);
        } catch (const std::exception &exception) {
            native_config::Report(names[index], exception.what());
        }
    }
    if (documents.empty()) {
        native_config::Report(relative, "native configuration document missing");
    }
    return std::nullopt;
}

/**
 * Fills common item records through the common cursor, as COMINIT and COM do.
 */
void Apply(const CommonTable &table) {
    CGameData &data = GameItemDataManage;
    if (table.count) {
        data.common_num = 0;
        comdatapt_num = 0;
        comdatapt = data.common_data;
        local_itemdatano_converttable.assign(2, -1);
    }
    for (const auto &source : table.records) {
        if (comdatapt_num >= MaxSavedItemId) throw std::runtime_error("too many item records");
        CDataCommon &record = data.common_data[comdatapt_num];
        record.item_no = static_cast<s16>(source.item_no);
        record.type = static_cast<u8>(source.type);
        record.list_no = static_cast<s16>(source.list_no);
        record.active_set = static_cast<u8>(source.active_set);
        record.stack_num = static_cast<s16>(source.stack_num);
        record.max_num = static_cast<u16>(source.max_num);
        if (ConvertUsedItemType(record.type) == USED_ITEM_TYPE_WEAPON && record.max_num > 0x64) {
            record.max_num = 0x90;
        }
        record.icon_texture_no = static_cast<u8>(source.icon_texture_no);
        record.icon_no = static_cast<s16>(source.icon_no);
        record.message_no = static_cast<s16>(source.message_no);
        if (source.file_name) {
            std::memcpy(record.file_name, source.file_name->c_str(), source.file_name->size() + 1);
        }
        record.attribute = static_cast<u32>(source.attribute);
        record.name = nullptr;
        auto &lookup = local_itemdatano_converttable;
        if (static_cast<size_t>(record.item_no) >= lookup.size()) lookup.resize(record.item_no + 1, -1);
        if (lookup[record.item_no] >= 0) throw std::runtime_error("duplicate item ID");
        lookup[record.item_no] = static_cast<short>(comdatapt_num);
        data.common_num = comdatapt_num + 1;
        comdatapt = &record + 1;
        ++comdatapt_num;
    }
}

/**
 * Stores integers into a short array.
 */
template <std::size_t N>
void CopyValues(s16 (&target)[N], const std::array<int, N> &source) {
    for (std::size_t index = 0; index < N; ++index) {
        target[index] = static_cast<s16>(source[index]);
    }
}

/**
 * Fills weapon records through the weapon cursor, as WEPNUM and the WEP rows do.
 */
void Apply(const CountedTable<WeaponRecord> &table) {
    CGameData &data = GameItemDataManage;
    data.weapon_num = static_cast<u16>(table.count);
    SpiWeaponPt = data.weapon_data;
    for (const auto &source : table.rows) {
        if (SpiWeaponPt == nullptr) {
            break;
        }
        CDataWeapon &weapon = *SpiWeaponPt;
        weapon.durability = static_cast<s16>(source.durability);
        weapon.levelup_exp = static_cast<s16>(source.levelup_exp);
        CopyValues(weapon.status, source.status);
        CopyValues(weapon.status_max, source.status_max);
        CopyValues(weapon.attribute, source.attribute);
        CopyValues(weapon.attribute_max, source.attribute_max);
        weapon.initial_fusion_point = static_cast<u8>(fptoui(source.initial_fusion_point));
        weapon.pallet_color = static_cast<u8>(source.pallet_color);
        weapon.unk_47 = static_cast<u8>(source.unk_47);
        weapon.fusion_point = static_cast<u8>(source.fusion_point);
        weapon.special = static_cast<u32>(source.special);
        weapon.attack_type = static_cast<u8>(source.attack_type.value_or(0));
        weapon.model_no = static_cast<u8>(source.model_no.value_or(0));
        CopyValues(weapon.buildup_weapon, source.buildup_weapon);
        if (source.buildup_monster) {
            CopyValues(weapon.buildup_monster, *source.buildup_monster);
        }
        if (++SpiWeaponPt == data.weapon_data + data.weapon_num) {
            SpiWeaponPt = nullptr;
        }
    }
}

/**
 * Fills usable item records by item number, as ITEMINIT and ITEM do.
 */
void Apply(const CountedTable<UsableItemRecord> &table) {
    CGameData &data = GameItemDataManage;
    data.item_num = static_cast<u16>(table.count);
    SpiItemPt = data.item_data;
    for (const auto &source : table.rows) {
        SpiItemPt = GetItemInfoData(source.item_no);
        if (SpiItemPt == nullptr) {
            continue;
        }
        auto flags = static_cast<u32>(source.use_flags);
        if ((flags & ITEM_USE_FLAG_CURE_ALL) != 0) {
            flags = (flags & ~ITEM_USE_FLAG_CURE_ALL) | ITEM_USE_FLAG_CURE_STOP | ITEM_USE_FLAG_CURE_POISON | ITEM_USE_FLAG_CURE_CURSE |
                    ITEM_USE_FLAG_CURE_SLOW | ITEM_USE_FLAG_CURE_STONE | ITEM_USE_FLAG_CURE_DRY;
        }
        SpiItemPt->use_flags = flags;
        SpiItemPt->action_flags = static_cast<u32>(source.action_flags);
        SpiItemPt->target_flags = static_cast<u16>(source.target_flags);
        CopyValues(SpiItemPt->value, source.value);
    }
}

/**
 * Fills attachment records through the attachment cursor, as AT_INIT and the AT rows do.
 */
void Apply(const CountedTable<AttachmentRecord> &table) {
    CGameData &data = GameItemDataManage;
    data.attach_num = static_cast<u16>(table.count);
    SpiAttach = data.attach_data;
    for (const auto &source : table.rows) {
        if (SpiAttach == nullptr) {
            break;
        }
        CopyValues(SpiAttach->status, source.status);
        CopyValues(SpiAttach->attribute, source.attribute);
        SpiAttach->special = static_cast<u32>(source.special);
        // Retail advances the cursor past the 38-entry table; it becomes null at the table's end.
        if (++SpiAttach == data.attach_data + data.attach_num) {
            SpiAttach = nullptr;
        }
    }
}

/**
 * Fills ridepod part records by item number, as ROBOINIT and RB_PARTS do.
 */
void Apply(const CountedTable<RidepodPartRecord> &table) {
    CGameData &data = GameItemDataManage;
    data.robo_num = static_cast<u16>(table.count);
    SpiRoboPart = data.robo_data;
    for (const auto &source : table.rows) {
        SpiRoboPart = data.GetRoboData(source.item_no);
        if (SpiRoboPart == nullptr) {
            continue;
        }
        CDataRoboPart &part = *SpiRoboPart;
        part.use_capacity = static_cast<s16>(source.use_capacity);
        part.offset_no = static_cast<u8>(source.offset_no);
        switch (source.type) {
            case 0:
                part.defence = static_cast<s16>(source.defence);
                break;
            case 1:
                part.durability = static_cast<s16>(source.durability);
                part.attack = static_cast<s16>(source.attack);
                part.durable = static_cast<s16>(source.durable);
                CopyValues(part.attribute, source.attribute);
                part.attack_type = static_cast<s16>(source.attack_type);
                break;
            case 2:
                part.unk_4 = static_cast<s16>(source.unk_4);
                part.move_type = static_cast<s16>(source.move_type);
                break;
            case 3:
                part.energy = static_cast<s16>(source.energy);
                break;
            default:
                break;
        }
        ++SpiRoboPart;
    }
}

/**
 * Fills fish records by item number, as FISHINIT and FISH do.
 */
void Apply(const CountedTable<FishRecord> &table) {
    CGameData &data = GameItemDataManage;
    data.fish_num = static_cast<u16>(table.count);
    SpiFish = data.fish_data;
    for (const auto &source : table.rows) {
        SpiFish = data.GetFishData(source.item_no);
        if (SpiFish == nullptr) {
            continue;
        }
        SpiFish->size = source.size;
        SpiFish->unk_4 = static_cast<s16>(source.unk_4);
        SpiFish->battle = static_cast<u16>(source.battle);
        SpiFish->boost = static_cast<u16>(source.boost);
        SpiFish->endurance = static_cast<u16>(source.endurance);
        SpiFish->tenacity = static_cast<u16>(source.tenacity);
        SpiFish->stamina = static_cast<u16>(source.stamina);
        if (source.unk_10) {
            SpiFish->unk_10 = static_cast<s16>(*source.unk_10);
        }
    }
}

/**
 * Fills guard values by item number, as GRDNUM and GRD do.
 */
void Apply(const CountedTable<GuardRecord> &table) {
    CGameData &data = GameItemDataManage;
    data.guard_num = static_cast<u16>(table.count);
    for (const auto &source : table.rows) {
        if (s16 *guard = data.GetGuardData(source.item_no)) {
            *guard = static_cast<s16>(source.value);
        }
    }
}

/**
 * Stores an item name, converting font codes for the languages that use them.
 */
char *CopyItemName(int id, std::optional<std::string> name) {
    const bool convert = LanguageCode >= 2 && LanguageCode < 6;
    if (!name && !convert) return nullptr;
    auto &bytes = item_names[id];
    const size_t required = name ? name->size() + 1 : 1;
    if (bytes.size() < required) bytes.resize(required);
    std::fill(bytes.begin(), bytes.end(), '\0');
    if (name) {
        if (convert) ConvertFontCode(name->data(), bytes.data());
        else std::copy(name->begin(), name->end(), bytes.begin());
    }
    return bytes.data();
}

// Existing imports keep their original cfg7 tables in data.zip. Recover the
// missing sword from the same archive's cfg6 without renumbering any weapons.
void RestoreMachoSword(CountedTable<WeaponRecord> &weapons) {
    constexpr int sword = dc2::weapon_id::MachoSword;
    auto &data = GameItemDataManage;
    if (data.GetCommonData(sword) ||
        !data.GetCommonData(86) || comdatapt_num >= MaxSavedItemId ||
        weapons.rows.size() != static_cast<size_t>(weapons.count) || weapons.rows.size() > MaxSavedItemId) return;

    const auto items = ReadItemTable("menu/cfg6/comdat.cfg.json");
    const auto stats = ReadItemTable("menu/cfg6/wepdat.cfg.json");
    const auto *common = items ? std::get_if<CommonTable>(&*items) : nullptr;
    const auto *older = stats ? std::get_if<CountedTable<WeaponRecord>>(&*stats) : nullptr;
    if (!common || !older) return;
    for (auto item : common->records) {
        if (item.item_no != sword || item.file_name != "ws013" || item.list_no < 0 ||
            static_cast<size_t>(item.list_no) >= older->rows.size()) continue;
        weapons.rows.push_back(older->rows[item.list_no]);
        item.list_no = weapons.count++;
        Apply(CommonTable{std::nullopt, {item}});
        return;
    }
}

// Older imports end at Macho Sword after restoration. Never replace a modded slot.
void AddAgaSwordToLegacyTable(CountedTable<WeaponRecord> &weapons) {
    constexpr int id = dc2::weapon_id::AgaSword;
    auto &data = GameItemDataManage;
    const auto *branch = data.GetCommonData(75 /* legacy template, independent of mod routes */);
    if (data.GetCommonData(id) || !branch || branch->list_no != 73 || weapons.count != 113 ||
        weapons.rows.size() != 113 || comdatapt_num >= MaxSavedItemId) return;
    for (int target : {78, 83, 57})
        if (!data.GetCommonData(target)) return;
    auto sword = weapons.rows[73];

    sword.status = {110, 80};
    sword.status_max = {180, 99};
    sword.attribute = {95, 95, 0, 0, 90, 90, 90, 90};
    sword.buildup_weapon = {78, 83, 57};
    weapons.rows.push_back(sword);
    CommonRecord item{id, 3, weapons.count++, 0, 1, 300, 0, 75, id, "ws035", 3};
    Apply(CommonTable{std::nullopt, {item}});
}

// Register links separately from the saved weapon identities. A package may
// pick a different parent without changing the template used by older saves.
void AddSwordRoutes(CountedTable<WeaponRecord> &weapons) {
    auto &data = GameItemDataManage;
    for (int target : {dc2::weapon_id::MachoSword,dc2::weapon_id::AgaSword}) {
        const auto *dest = data.GetCommonData(target);
        if (!dest || dest->list_no < 0 || size_t(dest->list_no) >= weapons.rows.size()) continue;
        const auto &sources = balance::RouteSources(target);
        for (int source : sources) {
            const auto *parent = data.GetCommonData(source);
            if (!parent || parent->type != dest->type || parent->list_no < 0 ||
                size_t(parent->list_no) >= weapons.rows.size() || parent->list_no == dest->list_no) continue;
            auto &targets = weapons.rows[parent->list_no].buildup_weapon;
            if (std::ranges::find(targets,target) != targets.end()) continue;
            if (auto hole = std::ranges::find(targets,0); hole != targets.end()) *hole = target;
        }
    }
}

} // namespace

void native_config::ValidateItemTable(const Json &document) {
    // Parse the same schema as startup, without publishing any catalog state.
    (void)ParseItemTable(document);
}

namespace {
// The owner thread builds a replacement using the existing config adapters.
// Readers see only completed catalogs. Legacy scratch arrays remain available
// for single-table imports and tools that call Initialize directly.
struct Catalog {
    bool campaign = false;
    std::vector<CDataCommon> common;
    dc2::content::Items registered;
    std::vector<CDataWeapon> weapons;
    std::vector<CDataItem> items;
    std::vector<CDataAttach> attachments;
    std::vector<CDataRoboPart> parts;
    std::vector<CDataBreedFish> fish;
    std::vector<s16> guards;
    std::vector<int> ids;
};

Catalog &Published() {
    static Catalog catalog;
    return catalog;
}

void Require(bool condition, const char *reason, int id) {
    if (!condition) throw std::runtime_error(std::string(reason) + " (" + std::to_string(id) + ")");
}

// Stable ID -> item type from tools/weapons/item_ids.csv, plus runtime key 429.
// Never infer identity from a row offset or reuse a historic hole.
constexpr unsigned char published_types[] = {
    0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
    3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
    3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 1, 4, 4, 4, 4, 4, 4, 4, 4, 4,
    4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 3, 6, 6, 6, 6, 6, 6, 7, 7, 7,
    7, 7, 7, 9, 9, 9, 9, 9, 9, 10, 10, 10, 10, 10, 10, 12, 12, 12, 12, 12,
    12, 12, 12, 0, 0, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 14, 14, 14, 14, 14,
    14, 14, 14, 14, 0, 15, 15, 15, 15, 15, 15, 0, 27, 27, 33, 16, 16, 16, 16, 16,
    16, 16, 16, 16, 16, 17, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18,
    19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20,
    20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20,
    20, 20, 20, 20, 20, 20, 11, 11, 11, 11, 11, 11, 11, 25, 25, 25, 25, 25, 5, 5,
    5, 5, 5, 8, 8, 8, 8, 8, 22, 22, 22, 22, 22, 24, 22, 22, 22, 22, 22, 22,
    23, 23, 23, 23, 23, 23, 23, 23, 23, 23, 23, 23, 23, 24, 24, 24, 33, 27, 24, 22,
    27, 22, 1, 1, 28, 33, 33, 23, 21, 29, 30, 33, 33, 33, 33, 33, 33, 33, 33, 33,
    30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 26, 26, 26,
    26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 24, 27, 27, 27, 27, 27, 27, 27,
    27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 33, 32, 32, 32,
    32, 24, 27, 34, 33, 27, 27, 1, 33, 33, 23, 23, 13, 13, 13, 13, 13, 13, 13, 13,
    13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13,
    13, 13, 33, 33, 27, 22, 35, 27, 27, 26, 3,
};

void CheckLinks(CGameData &data, Catalog &next, bool campaign) {
    std::array<std::unordered_set<int>, USED_ITEM_TYPE_BOILED + 1> slots;
    for (int id = 1; static_cast<size_t>(id) < std::max(local_itemdatano_converttable.size(), std::size(published_types)); ++id) {
        auto *row = data.GetCommonData(id);
        if (campaign && id < static_cast<int>(std::size(published_types))) {
            Require((row ? row->type : 0) == published_types[id], "missing or reassigned published item", id);
        }
        if (!row) continue;
        next.ids.push_back(id);
        const int type = ConvertUsedItemType(row->type);
        bool linked = false;
        switch (type) {
        case USED_ITEM_TYPE_WEAPON:
            if (auto *weapon = data.GetWeaponData(id)) {
                linked = true;
                for (int target : weapon->buildup_weapon) {
                    if (target <= 0) continue;
                    auto *dest = data.GetCommonData(target);
                    // Standalone test/tool catalogs may reference external branches.
                    if (!campaign && !dest) continue;
                    Require(target != id && dest && dest->type == row->type && data.GetWeaponData(target),
                            "missing or incompatible Build Up target from item", id);
                }
            }
            break;
        case USED_ITEM_TYPE_ITEM:
        case USED_ITEM_TYPE_GIFT_BOX:
        case USED_ITEM_TYPE_BOILED: linked = data.GetItemData(id); break;
        case USED_ITEM_TYPE_ATTACH: linked = data.GetAttachData(id); break;
        case USED_ITEM_TYPE_ROBO_PART: linked = data.GetRoboData(id); break;
        case USED_ITEM_TYPE_FISH: linked = data.GetFishData(id); break;
        case USED_ITEM_TYPE_COSTUME: linked = data.GetGuardData(id); break;
        }
        Require(linked, "invalid item family slot", id);
        if (id != ITEM_ID_BACK_ROOM_KEY) {
            const auto family = type == USED_ITEM_TYPE_GIFT_BOX || type == USED_ITEM_TYPE_BOILED ? USED_ITEM_TYPE_ITEM : type;
            Require(slots[family].insert(row->list_no).second, "shared family slot", id);
        }
    }
    Require(!next.ids.empty(), "empty item catalog", 0);
    data.max_item_no = next.ids.back();
}

template<class Row, class Record>
void Populate(const CountedTable<Row> &table, std::vector<Record> &storage, Record *&view) {
    Require(table.count >= 0 && table.count <= MaxSavedItemId + 1 &&
            table.rows.size() == static_cast<size_t>(table.count), "invalid family count", table.count);
    if constexpr (requires(Row row) { row.item_no; }) {
        std::vector<bool> filled(table.rows.size());
        for (const auto &row : table.rows) {
            auto *entry = GameItemDataManage.GetCommonData(row.item_no);
            Require(entry && entry->list_no >= 0 && entry->list_no < table.count &&
                    !filled[entry->list_no], "missing or duplicate family slot", row.item_no);
            filled[entry->list_no] = true;
            const int family = ConvertUsedItemType(entry->type);
            if constexpr (std::is_same_v<Row, UsableItemRecord>)
                Require(family == USED_ITEM_TYPE_ITEM || family == USED_ITEM_TYPE_GIFT_BOX ||
                        family == USED_ITEM_TYPE_BOILED, "wrong usable item family", row.item_no);
            if constexpr (std::is_same_v<Row, RidepodPartRecord>)
                Require(family == USED_ITEM_TYPE_ROBO_PART, "wrong Ridepod family", row.item_no);
            if constexpr (std::is_same_v<Row, FishRecord>)
                Require(family == USED_ITEM_TYPE_FISH, "wrong fish family", row.item_no);
        }
    }
    storage.resize(table.rows.size());
    view = storage.data();
    Apply(table);
}

// Family tables have independent, dense indices. Only item numbers enter saves.
// Copy the template before growing its vector and rebind each view after growth.
void RegisterItems(Catalog &next, CGameData &data) {
    std::map<std::string, int> numbers;
    for (const auto &[id, def] : dc2::content::MountedItems()) {
        const auto *source = data.GetCommonData(def.base);
        if (data.GetCommonData(id) || !source || comdatapt_num >= MaxSavedItemId ||
            source->type != dc2::catalog::TemplateType(def.base)) {
            native_config::Report("GeoraMod", "unavailable template or occupied item ID " + std::to_string(id));
            continue;
        }
        auto &row = next.common[comdatapt_num];
        row = *source;
        row.item_no = id;
        row.name = nullptr;
        auto append = [&](auto &table, auto *&view, auto &count) -> auto & {
            Require(source->list_no >= 0 && size_t(source->list_no) < table.size() &&
                    table.size() <= MaxSavedItemId, "invalid template slot", id);
            auto copy = table[source->list_no];
            row.list_no = table.size();
            table.push_back(copy);
            view = table.data();
            count = table.size();
            return table.back();
        };
        switch (ConvertUsedItemType(row.type)) {
        case USED_ITEM_TYPE_WEAPON: {
            auto &w = append(next.weapons, data.weapon_data, data.weapon_num);
            if (def.attack) {
                w.status[0] = *def.attack;
                w.status_max[0] = std::max(w.status_max[0], w.status[0]);
            }
            if (def.whp) w.durability = *def.whp;
            if (def.abs) w.levelup_exp = *def.abs;
            std::fill_n(w.buildup_weapon, 3, -1);
            std::fill_n(w.buildup_monster, 3, -1);
            break;
        }
        case USED_ITEM_TYPE_ITEM: {
            auto &item = append(next.items, data.item_data, data.item_num);
            if (def.value) item.value[0] = *def.value;
            break;
        }
        case USED_ITEM_TYPE_COSTUME: {
            auto &guard = append(next.guards, data.guard_data, data.guard_num);
            if (def.defense) guard = *def.defense;
            break;
        }
        case USED_ITEM_TYPE_ROBO_PART: {
            auto &part = append(next.parts, data.robo_data, data.robo_num);
            if (def.attack) part.attack = *def.attack;
            if (def.whp) part.durability = *def.whp;
            if (def.defense) part.defence = *def.defense;
            if (def.energy) part.energy = *def.energy;
            break;
        }
        default: throw std::runtime_error("unsupported registered item family");
        }
        if (local_itemdatano_converttable.size() <= size_t(id))
            local_itemdatano_converttable.resize(id + 1, -1);
        local_itemdatano_converttable[id] = comdatapt_num++;
        data.common_num = comdatapt_num;
        comdatapt = &row + 1;
        next.registered.emplace(id, def);
        numbers.emplace(def.key, id);
    }
    // Resolve across packs only after all identities exist. Compact missing
    // targets away because the Build Up picker iterates the first N options.
    for (const auto &[id, def] : next.registered) {
        int slot = 0;
        for (const auto &key : def.routes) {
            auto it = numbers.find(key);
            if (it == numbers.end() || data.GetDataType(id) != data.GetDataType(it->second)) {
                native_config::Report("GeoraMod", "skipping unavailable Build Up route " + def.key + " -> " + key);
                continue;
            }
            data.GetWeaponData(id)->buildup_weapon[slot++] = it->second;
        }
    }
}

bool Reload(bool campaign) {
    SetCurrentDir(nullptr);
    auto &data = GameItemDataManage;
    const auto old = data;
    auto index = std::move(local_itemdatano_converttable);
    const auto old_count = comdatapt_num;
    auto *old_cursor = comdatapt;
    Catalog next;
    next.campaign = campaign;
    try {
        auto read = [](const char *name) {
            auto table = ReadItemTable(std::string("menu/cfg7/") + name + ".cfg.json");
            if (!table) throw std::runtime_error(std::string("cannot read ") + name);
            return std::move(*table);
        };
        auto common = std::get<CommonTable>(read("comdat"));
        auto weapons = std::get<CountedTable<WeaponRecord>>(read("wepdat"));
        next.common.resize(common.records.size() + 3 + dc2::content::MountedItems().size());
        data.common_data = comdatapt = next.common.data();
        comdatapt_num = 0;
        local_itemdatano_converttable.assign(2, -1);
        Apply(common);
        if (auto *source = data.GetCommonData(338)) {
            auto &key = next.common[comdatapt_num];
            key = *source;
            key.item_no = ITEM_ID_BACK_ROOM_KEY;
            key.stack_num = key.max_num = 1;
            if (local_itemdatano_converttable.size() <= ITEM_ID_BACK_ROOM_KEY)
                local_itemdatano_converttable.resize(ITEM_ID_BACK_ROOM_KEY + 1, -1);
            local_itemdatano_converttable[key.item_no] = static_cast<short>(comdatapt_num++);
            comdatapt = &key + 1;
        }
        RestoreMachoSword(weapons);
        AddAgaSwordToLegacyTable(weapons);
        AddSwordRoutes(weapons);
        data.common_num = comdatapt_num;
        Populate(weapons, next.weapons, data.weapon_data);
        Populate(std::get<CountedTable<UsableItemRecord>>(read("itemdat")), next.items, data.item_data);
        Populate(std::get<CountedTable<AttachmentRecord>>(read("atdat")), next.attachments, data.attach_data);
        Populate(std::get<CountedTable<RidepodPartRecord>>(read("robodat")), next.parts, data.robo_data);
        Populate(std::get<CountedTable<FishRecord>>(read("fishdat")), next.fish, data.fish_data);
        Populate(std::get<CountedTable<GuardRecord>>(read("grddat")), next.guards, data.guard_data);
        RegisterItems(next, data);
        CheckLinks(data, next, campaign);
        Published() = std::move(next);
        return true;
    } catch (const std::exception &error) {
        data = old;
        local_itemdatano_converttable = std::move(index);
        comdatapt_num = old_count;
        comdatapt = old_cursor;
        SpiWeaponPt = nullptr;
        SpiAttach = nullptr;
        SpiRoboPart = nullptr;
        SpiFish = nullptr;
        SpiItemPt = nullptr;
        native_config::Report("menu/cfg7", error.what());
        return false;
    }
}
} // namespace

int CGameData::LoadData() {
    if (this != &GameItemDataManage || !Reload(dc2::catalog::Ready() && Published().campaign)) return -1;
    return unk_0;
}

bool dc2::catalog::LoadCampaign() { return Reload(true); }

int dc2::catalog::TemplateType(int id) {
    return id > 0 && size_t(id) < std::size(published_types) ? published_types[id] : 0;
}

const dc2::content::Items &dc2::catalog::RegisteredItems() {
    static const content::Items empty;
    return Ready() ? Published().registered : empty;
}

int dc2::catalog::TemplateId(int id) {
    const auto &items = RegisteredItems();
    auto it = items.find(id);
    return it == items.end() ? id : it->second.base;
}

bool dc2::catalog::Ready() {
    const auto &registry = Published();
    return !registry.ids.empty() && GameItemDataManage.common_data == registry.common.data();
}

std::span<const int> dc2::catalog::ItemIds() {
    if (!Ready()) return {};
    return Published().ids;
}

bool dc2::catalog::ValidItem(const CGameDataUsed &item) {
    if (item.used_type == USED_ITEM_TYPE_NONE) return item.item_no == 0 || item.item_no == -1;
    if (!IsSavedItemId(item.item_no) ||
        item.used_type != ConvertUsedItemType(item.item_type)) return false;
    if (!Ready()) return true; // Header and format tools can run before game startup.
    const auto *row = GameItemDataManage.GetCommonData(item.item_no);
    if (!row || item.item_type != row->type) return false;
    auto known = [](int id) { return id == 0 || id == -1 || GameItemDataManage.GetCommonData(id); };
    if (item.used_type == USED_ITEM_TYPE_GIFT_BOX) {
        for (int id : item.data.giftbox.item_no)
            if (!known(id)) return false;
    } else if (item.item_type == ITEM_DATA_SPECTOL) {
        return known(item.data.attach.spectol_item_no);
    } else if (item.used_type == USED_ITEM_TYPE_BOILED) {
        const int id = item.data.boiled.base_item_no;
        return id == 0 || GameItemDataManage.GetFishData(id);
    }
    return true;
}


int LoadGameDataAnalyze(char *name) {
    if (dc2::catalog::Ready()) return 0;
    if (name == nullptr) {
        return 0;
    }
    SetCurrentDir(nullptr);
    auto table = ReadItemTable("menu/cfg7/" + std::string(name));
    if (!table) {
        return 0;
    }
    if (auto *weapons = std::get_if<CountedTable<WeaponRecord>>(&*table)) {
        RestoreMachoSword(*weapons);
        AddAgaSwordToLegacyTable(*weapons);
        AddSwordRoutes(*weapons);
    }
    // Single-table tools use owned scratch storage, independent of the published campaign.
    auto &data = GameItemDataManage;
    const bool valid = std::visit([&](const auto &contents) {
        using Table = std::decay_t<decltype(contents)>;
        if constexpr (std::is_same_v<Table, CommonTable>) {
            const size_t start = contents.count ? 0 : comdatapt_num;
            if (start + contents.records.size() > MaxSavedItemId) return false;
            if (start) for (const auto &row : contents.records)
                if (data.GetCommonData(row.item_no)) return false;
            local_com_itemdata.resize(start + contents.records.size() + 3);
            data.common_data = local_com_itemdata.data();
        } else {
            if (contents.count < 0 || contents.count > MaxSavedItemId + 1 ||
                contents.rows.size() != static_cast<size_t>(contents.count)) return false;
            auto bind = [&](auto &storage, auto &view) {
                storage.clear();
                storage.resize(contents.rows.size());
                view = storage.data();
            };
            if constexpr (std::is_same_v<Table, CountedTable<WeaponRecord>>) bind(local_weapondata, data.weapon_data);
            if constexpr (std::is_same_v<Table, CountedTable<UsableItemRecord>>) bind(local_itemdata, data.item_data);
            if constexpr (std::is_same_v<Table, CountedTable<AttachmentRecord>>) bind(local_attachdata, data.attach_data);
            if constexpr (std::is_same_v<Table, CountedTable<RidepodPartRecord>>) bind(local_robodata, data.robo_data);
            if constexpr (std::is_same_v<Table, CountedTable<FishRecord>>) bind(local_fishdata, data.fish_data);
            if constexpr (std::is_same_v<Table, CountedTable<GuardRecord>>) bind(local_guarddata, data.guard_data);
        }
        Apply(contents);
        return true;
    }, *table);
    if (!valid) return 0;
    return 1;
}

int CGameData::LoadItemSystemMes(int language) {
    GameItemDataManage.InitItemMes(1, 1);
    std::erase_if(item_names, [this](const auto &entry) { return !GetCommonData(entry.first); });
    if (auto *key = GameItemDataManage.GetCommonData(ITEM_ID_BACK_ROOM_KEY))
        key->name = CopyItemName(ITEM_ID_BACK_ROOM_KEY, "Back Room Key");
    if (auto *aga = GameItemDataManage.GetCommonData(dc2::weapon_id::AgaSword))
        aga->name = CopyItemName(dc2::weapon_id::AgaSword, "Aga's Sword");
    const auto path = "menu/cfg7/comdatmes" + std::to_string(language) + ".cfg.json";
    if (auto messages = native_config::ReadGame<ItemMessages>(path.c_str(), "item_messages", ParseMessages)) {
        for (auto &message : messages->messages) {
            if (CDataCommon *record = GameItemDataManage.GetCommonData(message.item_no)) {
                record->name = CopyItemName(message.item_no, std::move(message.name));
            }
        }
    }
    for (const auto &[id, def] : dc2::catalog::RegisteredItems())
        GetCommonData(id)->name = CopyItemName(id, def.name);
    return 1;
}
