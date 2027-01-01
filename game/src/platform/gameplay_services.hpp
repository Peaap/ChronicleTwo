#pragma once
#include <map>

class CUserDataManager;
class CGameDataUsed;
struct DNG_BATTLE_AREA;
struct SpecialistAward;

// Game-thread operations. Callers own the session and any pending claim.
namespace dc2::gameplay {
// Main bag only. Equipped, active and overflow items still count toward ownership.
// Includes quick slots and gift contents, excluding worn gear. Ascending order
// preserves the first over-limit ID reported to scripts.
std::map<int, int> CarriedCounts(CUserDataManager &user);
int Capacity(CUserDataManager &user, int item, int requested);
int AddToBag(CUserDataManager &user, int item, int requested);
int Remove(CUserDataManager &user, int item, int requested);
int MainBagSize();
bool AutoRepair(CUserDataManager &user, CGameDataUsed &weapon, int threshold);
bool RemoveFromBagExact(CUserDataManager &user, int item, int quantity);
bool EquipFromBag(CUserDataManager &user, int character, int slot, int expected);

// Claimable inventory rewards never spill into overflow or pay a partial stack.
bool GrantReward(CUserDataManager &user, int item, int quantity);
bool CollectExpedition(CUserDataManager &user, int member, int choice);

bool FitsEquipment(int character, int slot, const CGameDataUsed &item);
bool Equip(CUserDataManager &user, int character, CGameDataUsed &source);

bool CreditFloor(DNG_BATTLE_AREA &area, CUserDataManager *user);
float PickupAbs(const CUserDataManager *user, float amount);
bool SettleWeaponAbs(CGameDataUsed &item, SpecialistAward *award = nullptr);
} // namespace dc2::gameplay
