#pragma once
#include <gamedata.hpp>
#include <vector>

class mgCMemory;

// The native item-table tags keep their cursors inside the retail tables through these.
extern CDataCommon   *comdatapt asm("GameData_CommonCursor");
extern int            comdatapt_num asm("GameData_CommonCount");
extern std::vector<CDataCommon> local_com_itemdata asm("GameData_CommonItems");
extern std::vector<CDataWeapon> local_weapondata asm("GameData_Weapons");
extern std::vector<short> local_itemdatano_converttable asm("GameData_ItemIndex");
extern std::vector<CDataItem> local_itemdata asm("GameData_Items");
extern std::vector<CDataAttach> local_attachdata asm("GameData_Attachments");
extern std::vector<CDataRoboPart> local_robodata asm("GameData_RoboParts");
extern std::vector<CDataBreedFish> local_fishdata asm("GameData_Fish");
extern std::vector<short> local_guarddata asm("GameData_Guards");
