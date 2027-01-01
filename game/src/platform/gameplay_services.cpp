#include "platform/gameplay_services.hpp"
#include "platform/crafting.hpp"
#include "inventmn.hpp"

#include <algorithm>
#include <vector>

#include "gamedata.hpp"
#include "mainloop.hpp"
#include "platform/content_registry.hpp"
#include "platform/gameplay_events.hpp"
#include "platform/party_affinity.hpp"
#include "object/menu/inventory_browser.hpp"
#include "scenesnd.hpp"
#include "userdata.hpp"

// Same consumption rules and slot order as the script inventory command.
int DeleteItem_Local(CGameDataUsed *item, int item_no, int count);

namespace dc2::gameplay {
namespace {
struct Change {
    int slot;
    CGameDataUsed value;
};

// Fill partial stacks first, then empty slots in manual bag order. A capacity
// query must never construct a fish or weapon or consume gameplay RNG.
template<class Visit>
int Plan(CUserDataManager &user, int id, int requested, Visit visit) {
    const auto *common = GetCommonItemData(id);
    if (!common || requested <= 0) return 0;
    const int limit = common->max_num - user.GetNumSameItem(id);
    const int wanted = std::min(requested, std::max(0, limit));
    const int slots = user.GetItemBoardMaxNum(ITEM_BOARD_MAIN);
    CGameDataUsed prototype;
    prototype.item_no = id;
    prototype.used_type = ConvertUsedItemType(common->type);
    const bool stackable = prototype.CheckTypeEnableStack();
    const int stack = stackable ? std::max(1, int(common->stack_num)) : 1;
    int remaining = wanted;
    for (int pass = stackable ? 0 : 1; pass <= 1 && remaining; ++pass) {
        for (int i = 0; i < slots && remaining; ++i) {
            auto &entry = user.used_data[i];
            if (pass == 0 ? entry.item_no != id : entry.item_no > 0) continue;
            const int amount = std::min(remaining, pass == 0 ? entry.CheckStackRemain() : stack);
            if (amount <= 0) continue;
            visit(i, amount);
            remaining -= amount;
        }
    }
    return wanted - remaining;
}

int Insert(CUserDataManager &user, int id, int requested, bool exact, int *firstSlot = nullptr) {
    struct Allocation { int slot, count; };
    std::vector<Allocation> plan;
    const int total = Plan(user, id, requested, [&](int slot, int count) {
        plan.push_back({slot, count});
    });
    if (!total || (exact && total != requested)) return 0;
    std::vector<Change> changes;
    changes.reserve(plan.size());
    for (const auto &[slot, count] : plan) {
        auto &next = changes.emplace_back().value;
        changes.back().slot = slot;
        const bool occupied = user.used_data[slot].item_no > 0;
        if (occupied) next = user.used_data[slot];
        const int before = next.GetNum();
        if (!occupied && !user.CopyGameData(&next, id)) return 0;
        const int extra = count - (occupied ? 0 : 1);
        if (extra > 0) next.AddNum(extra, 1);
        if (next.item_no != id || next.GetNum() != before + count || !catalog::ValidItem(next)) return 0;
    }
    for (const auto &change : changes) user.used_data[change.slot] = change.value;
    if (firstSlot) *firstSlot = plan.front().slot;
    inventory_browser::RecordAcquisition(user, id);
    return total;
}
} // namespace

std::map<int, int> CarriedCounts(CUserDataManager &user) {
    std::map<int, int> counts;
    auto add = [&](CGameDataUsed &entry) {
        if (entry.item_no <= 0) return;
        counts[entry.item_no] += entry.GetNum();
        if (entry.GetGiftBoxItemNum() > 0) {
            for (int i = 0; i < 3; ++i) {
                const int gift = entry.GetGiftBoxItemNo(i);
                if (gift > 0) ++counts[gift];
            }
        }
    };
    for (auto &item : user.used_data) add(item);
    for (auto &character : user.chara_data)
        for (auto &item : character.active_item) add(item);
    return counts;
}

int Capacity(CUserDataManager &user, int item, int requested) {
    return Plan(user, item, requested, [](int, int) {});
}

namespace {
using Ingredients = std::map<int, int>;

Ingredients RecipeCosts(const INVENT_MATERIAL_LIST &recipe) {
    Ingredients costs;
    if (!recipe.material || recipe.num < 1 || recipe.num > 4) return {};
    for (int i = 0; i < recipe.num; ++i) {
        const auto &part = recipe.material[i];
        if (part.item_id <= 0 || !part.num) return {};
        costs[part.item_id] += part.num;
    }
    return costs;
}

// Hold debits only on the game thread until the exact output plan succeeds.
// The planner can reuse slots emptied by the recipe. No events run during a preview.
struct IngredientDebit {
    std::vector<std::pair<CGameDataUsed *, CGameDataUsed>> undo;
    ~IngredientDebit() {
        for (auto it = undo.rbegin(); it != undo.rend(); ++it) *it->first = it->second;
    }

    bool Take(CUserDataManager &user, const Ingredients &costs, int count) {
        for (auto [id, amount] : costs) {
            int left = amount * count;
            auto take = [&](CGameDataUsed &item) {
                if (!left || (item.item_no != id && !item.GetGiftBoxSameItemNum(id))) return;
                undo.emplace_back(&item, item);
                left -= DeleteItem_Local(&item, id, left);
            };
            for (int i = BagSlots - 1; i >= 0 && left; --i) take(user.used_data[i]);
            for (auto &character : user.chara_data)
                for (auto &item : character.active_item) take(item);
            if (left) return false;
        }
        return true;
    }
};
} // namespace

int CraftLimit(CUserDataManager &user, int output, const INVENT_MATERIAL_LIST &recipe) {
    const auto costs = RecipeCosts(recipe);
    const auto *common = GetCommonItemData(output);
    if (!common || costs.empty()) return 0;
    int count = std::min(99, common->max_num - user.GetNumSameItem(output));
    for (auto [id, amount] : costs) count = std::min(count, user.GetNumSameItem(id) / amount);
    // A smaller batch can free fewer slots. Recompute if capacity reduces the bound.
    while (count > 0) {
        IngredientDebit debit;
        if (!debit.Take(user, costs, count)) return 0;
        const int fits = Capacity(user, output, count);
        if (fits == count) return count;
        count = fits;
    }
    return 0;
}

CraftResult Craft(CUserDataManager &user, int output, const INVENT_MATERIAL_LIST &recipe,
                  int count, int &firstSlot) {
    const auto costs = RecipeCosts(recipe);
    if (costs.empty() || count < 1 || count > 99) return CraftResult::MissingMaterials;
    IngredientDebit debit;
    if (!debit.Take(user, costs, count)) return CraftResult::MissingMaterials;
    if (Insert(user, output, count, true, &firstSlot) != count) return CraftResult::NoSpace;
    debit.undo.clear();
    user.GetCostume(output);
    for (auto [id, amount] : costs)
        events::Publish({.kind = events::Kind::ItemRemoved, .amount = double(amount * count), .item = id});
    events::Publish({.kind = events::Kind::ItemAcquired, .amount = double(count), .item = output});
    return CraftResult::Made;
}

int AddToBag(CUserDataManager &user, int item, int requested) {
    const int added = Insert(user, item, requested, false);
    if (added > 0)
        dc2::events::Publish({.kind = dc2::events::Kind::ItemAcquired, .amount = double(added), .item = item});
    return added;
}

static bool InsertReward(CUserDataManager &user, int item, int quantity) {
    // Trigger items belong to GetItemNotOver's scripted acquisition path.
    if (quantity <= 0 || item == ITEM_ID_CORE || item == ITEM_ID_MAP || item == ITEM_ID_MAGIC_CRYSTAL ||
        item == ITEM_ID_BADGE_BOX || item == ITEM_ID_LURE_ROD) return false;
    if (Insert(user, item, quantity, true) != quantity) return false;
    user.GetCostume(item);
    return true;
}

bool GrantReward(CUserDataManager &user, int item, int quantity) {
    if (!InsertReward(user, item, quantity)) return false;
    dc2::events::Publish({.kind = dc2::events::Kind::RewardGranted, .amount = double(quantity), .item = item});
    return true;
}

bool CollectExpedition(CUserDataManager &user, int member, int choice) {
    if (member < 1 || member > party::count) return false;
    auto &companion = user.party_chara[member - 1];
    dc2::events::Event collected{.kind = dc2::events::Kind::ExpeditionCollected, .companion = member,
                                 .job = static_cast<int>(party::Role(companion))};
    if (!party::Claim(companion, choice, [&](int item, int quantity) {
            collected.item = item;
            collected.amount = quantity;
            return InsertReward(user, item, quantity);
        })) return false;
    dc2::events::Publish({.kind = dc2::events::Kind::RewardGranted, .amount = collected.amount,
                          .item = collected.item, .companion = member});
    dc2::events::Publish(collected);
    return true;
}

int MainBagSize() { return MainBagSlots; }

// Unlike script removal, a plugin must never spend a quick item, open a gift
// or consume a partial payment. Stage every stack before publishing one event.
bool AutoRepair(CUserDataManager &user, CGameDataUsed &weapon, int threshold) {
    if (threshold <= 0 || weapon.used_type != USED_ITEM_TYPE_WEAPON) return false;
    const auto &gauge = weapon.data.weapon.whp;
    if (gauge.max <= 0 || gauge.now * 100 > gauge.max * threshold || !weapon.IsRepair()) return false;
    const int powder = weapon.GetEnableRepairItemNo();
    if (!RemoveFromBagExact(user, powder, 1)) return false;
    weapon.Repair(999);
    events::Publish({.kind = events::Kind::RepairUsed, .item = weapon.item_no, .target = powder});
    return true;
}

bool RemoveFromBagExact(CUserDataManager &user, int item, int quantity) {
    if (item <= 0 || quantity <= 0) return false;
    std::vector<Change> changes;
    int remaining = quantity;
    for (int i = MainBagSlots - 1; i >= 0 && remaining; --i) {
        auto &src = user.used_data[i];
        if (src.item_no != item || src.used_type != USED_ITEM_TYPE_ITEM) continue;
        const int n = std::min(remaining, src.GetNum());
        if (n <= 0) continue;
        auto &change = changes.emplace_back();
        change.slot = i;
        change.value = src;
        if (change.value.DeleteNum(n) != n) return false;
        remaining -= n;
    }
    if (remaining) return false;
    for (const auto &change : changes) user.used_data[change.slot] = change.value;
    events::Publish({.kind = events::Kind::ItemRemoved, .amount = double(quantity), .item = item});
    return true;
}

bool EquipFromBag(CUserDataManager &user, int character, int slot, int expected) {
    if (character < USER_CHARA_MAX || character > USER_CHARA_MONICA ||
        slot < 0 || slot >= MainBagSlots || expected <= 0) return false;
    auto &item = user.used_data[slot];
    if (item.item_no != expected || item.IsFishingRod()) return false;
    int dest = -1;
    if (IsItemtypeWhoisEquip(expected, &dest) != character || dest < 0 || dest >= 5 ||
        user.chara_data[character].equip[dest].IsFishingRod()) return false;
    return Equip(user, character, item);
}

bool FitsEquipment(int character, int slot, const CGameDataUsed &item) {
    const int type = SearchEquipType(character, slot);
    return type != ITEM_DATA_NONE && item.item_type == type && catalog::ValidItem(item);
}

bool Equip(CUserDataManager &user, int character, CGameDataUsed &source) {
    if (character < USER_CHARA_MAX || character > USER_CHARA_ROBO) return false;
    const bool robot = character == USER_CHARA_ROBO;
    for (int slot = 0; slot < (robot ? 4 : 5); ++slot) {
        if (!FitsEquipment(character, slot, source)) continue;
        auto &dest = robot ? user.robo_data.parts[slot] : user.chara_data[character].equip[slot];
        if (&dest == &source) return false;
        const int previous = dest.item_no;
        if (robot) GameDataSwap(&dest, &source, 0);
        else GameDataSwap(&source, &dest, 0);
        if (auto *battle = GetBattleCharaInfo()) battle->RefreshParamater();
        dc2::events::Publish({.kind = dc2::events::Kind::EquipmentChanged, .item = dest.item_no,
                              .target = previous, .character = character, .slot = slot});
        return true;
    }
    return false;
}

bool CreditFloor(DNG_BATTLE_AREA &area, CUserDataManager *user) {
    if (area.battle_clear) return false;
    area.battle_clear = true;
    if (user) party::CreditClear(*user);
    dc2::events::Publish({.kind = dc2::events::Kind::FloorClear});
    return true;
}

float PickupAbs(const CUserDataManager *user, float amount) {
    return party::Abs(user, amount);
}
} // namespace dc2::gameplay
