#pragma once

#include "platform/gameplay_balance.hpp"
#include "savedatadungeon.hpp"
#include "userdata.hpp"
#include "npccfg.hpp"
#include "party_specialist.hpp"
#include <algorithm>
#include <array>

namespace party {
constexpr int count = 26;
inline bool Enabled() {
    const auto &preset = balance::Get().preset;
    return preset == "Enhanced" || preset == "Custom";
}

// Each new reward has its own stable job number in the save. Never reorder.
// Jobs 3..7 remain claimable for trips dispatched before rotating offers.
enum Job {
    Free, Support, Reserve, Gather, Supply, Fishing, Salvage, CrystalHunt, Treasure,
    Stamina, Resurrection, LevelUp, Garnet, Amethyst, Aquamarine, Diamond, Emerald,
    Pearl, Ruby, Peridot, Sapphire, Opal, Topaz, Turquoise, SunStone, MoonStone,
    Wealth, Dark, Indestructible, Poison, Time, Bandit, Absorption, Healing,
    BullsEye, Experience, FlamePair, ChillPair, LightningPair, HunterPair, HolyPair,
    DestructionPair, WindPair, SeaDragonPair, ProtectorPair, End
};
struct Reward { const char *label; int item; int quantity; };
struct Assignment { const char *name; int floors; Reward choices[3]; };
constexpr Assignment jobs[End] = {
    {"Standby",0,{}}, {"Support",0,{}}, {"Reserve",0,{}},
    {"Building supplies",2,{{"Rolling Log x10",210,10},{"Sturdy Rock x10",211,10},{"Sturdy Cloth x8",214,8}}},
    {"Dungeon supplies",2,{{"Premium Chicken x3",270,3},{"Repair Powder x3",294,3},{"Resurrection Powder",273,1}}},
    {"Fishing bait",3,{{"Mimi x15",313,15},{"Carrot x10",315,10},{"Petite Fish x10",319,10}}},
    {"Metal salvage",3,{{"Scrap of Metal x8",224,8},{"Hunk of Copper x5",227,5},{"Silver Ball x3",226,3}}},
    {"Crystal hunt",4,{{"Hunter Crystal x2",178,2},{"Holy Crystal x2",179,2},{"Sea Dragon Crystal x2",182,2}}},
    {"Power Crystal",5,{{"Power Crystal",183,1}}},
    {"Stamina Drink x3",2,{{"Stamina Drink x3",274,3}}},
    {"Resurrection Powder",3,{{"Resurrection Powder",273,1}}},
    {"Level Up Powder",5,{{"Level Up Powder",295,1}}},
    {"Garnet",4,{{"Garnet",186,1}}},
    {"Amethyst",4,{{"Amethyst",187,1}}},
    {"Aquamarine",4,{{"Aquamarine",188,1}}},
    {"Diamond",4,{{"Diamond",189,1}}},
    {"Emerald",4,{{"Emerald",190,1}}},
    {"Pearl",4,{{"Pearl",191,1}}},
    {"Ruby",4,{{"Ruby",192,1}}},
    {"Peridot",4,{{"Peridot",193,1}}},
    {"Sapphire",4,{{"Sapphire",194,1}}},
    {"Opal",4,{{"Opal",195,1}}},
    {"Topaz",4,{{"Topaz",196,1}}},
    {"Turquoise",4,{{"Turquoise",197,1}}},
    {"Sun Stone",4,{{"Sun Stone",198,1}}},
    {"Moon Stone",4,{{"Moon Stone",199,1}}},
    {"Wealth Coin",4,{{"Wealth Coin",200,1}}},
    {"Dark Coin",4,{{"Dark Coin",201,1}}},
    {"Indestructible Coin",4,{{"Indestructible Coin",202,1}}},
    {"Poison Coin",4,{{"Poison Coin",203,1}}},
    {"Time Coin",4,{{"Time Coin",204,1}}},
    {"Bandit Coin",4,{{"Bandit Coin",205,1}}},
    {"Absorption Coin",4,{{"Absorption Coin",206,1}}},
    {"Healing Coin",4,{{"Healing Coin",207,1}}},
    {"Bull's-Eye Coin",4,{{"Bull's-Eye Coin",208,1}}},
    {"Experience Coin",4,{{"Experience Coin",209,1}}},
    {"Crystal hunt",4,{{"Flame Crystal x2",175,2}}},
    {"Crystal hunt",4,{{"Chill Crystal x2",176,2}}},
    {"Crystal hunt",4,{{"Lightning Crystal x2",177,2}}},
    {"Crystal hunt",4,{{"Hunter Crystal x2",178,2}}},
    {"Crystal hunt",4,{{"Holy Crystal x2",179,2}}},
    {"Crystal hunt",4,{{"Destruction Crystal x2",180,2}}},
    {"Crystal hunt",4,{{"Wind Crystal x2",181,2}}},
    {"Crystal hunt",4,{{"Sea Dragon Crystal x2",182,2}}},
    {"Crystal hunt",4,{{"Protector Crystal x2",184,2}}},
};

inline const Reward *RewardAt(int job, int choice) {
    if (job < Gather || job >= End || choice < 0 || choice >= 3) return nullptr;
    const auto &reward = jobs[job].choices[choice];
    return reward.quantity ? &reward : nullptr;
}

// Keep the 12-byte retail record intact. Version 1 held four distinct floor keys.
// Version 2: tag, version, training (low two bits) + research count, job,
// remaining clears (zero means ready), and fractional AP in hundredths.
inline bool Current(const PARTY_CHARA_INFO &m) {
    const auto &d = m.unk_6;
    return d[0] == 0xA4 && d[1] == 2 && d[3] < End && d[4] <= jobs[d[3]].floors && d[5] < 100;
}
inline int Clears(const PARTY_CHARA_INFO &m) {
    const auto &d = m.unk_6;
    if (Current(m)) return d[2] & 3;
    if (d[0] != 0xA4 || d[1] != 1) return 0;
    int n = 0;
    for (int i = 2; i < 6; ++i) {
        if (!d[i]) continue;
        if (i != n + 2 || d[i] > SAVE_DUNGEON_FLOOR_NUM ||
            std::find(d + 2, d + i, d[i]) != d + i) return 0;
        ++n;
    }
    return std::min(n, 3);
}
inline void Init(PARTY_CHARA_INFO &m, int clears) {
    auto &d = m.unk_6;
    d[0] = 0xA4;
    d[1] = 2;
    d[2] = clears;
    d[3] = d[4] = d[5] = 0;
}
inline void Upgrade(PARTY_CHARA_INFO &m) {
    if (!Current(m)) Init(m, Clears(m));
}
inline Job Role(const PARTY_CHARA_INFO &m) {
    return Current(m) ? static_cast<Job>(m.unk_6[3]) : Free;
}
inline bool Active(const PARTY_CHARA_INFO &m) { return m.status & PARTY_CHARA_STATUS_IN_PARTY; }
inline bool Travels(const PARTY_CHARA_INFO &m) {
    return Active(m) || (m.status && (Role(m) == Support || Role(m) == Reserve));
}
inline int Slot(const CUserDataManager &user, Job job) {
    for (int i = 0; i < count; ++i)
        if (user.party_chara[i].status && Role(user.party_chara[i]) == job) return i + 1;
    return 0;
}
inline bool Passive(CUserDataManager &user, int id) {
    return user.NowPartyCharaID() == id || (Enabled() && Slot(user, Support) == id);
}
inline bool HasPassive(int active, int id) {
    if (active == id) return true;
    auto *user = GetUserDataMan();
    return user && Enabled() && Slot(*user, Support) == id;
}
inline int AbsPercent(const CUserDataManager *user) {
    if (!user || !Enabled()) return 0;
    int best = 0;
    for (int i = 0; i < count; ++i) {
        const auto &m = user->party_chara[i];
        if (Travels(m)) best = std::max(best, Clears(m));
    }
    return 2 * best;
}
inline float Abs(const CUserDataManager *user, float value) {
    return value > 0 ? value * (1.f + AbsPercent(user) * .01f) : value;
}
constexpr int maxExpeditions = 2;
inline bool CanDispatch(const CUserDataManager &user) {
    int away = 0;
    for (const auto &member : user.party_chara)
        if (member.status && Role(member) >= Gather && member.unk_6[4]) ++away;
    return away < maxExpeditions;
}
inline bool Assign(CUserDataManager &user, int id, Job job) {
    if (!Enabled() || id < 1 || id >= count || job < Free || job >= End) return false;
    auto &m = user.party_chara[id-1];
    if (!m.status || Active(m) || Role(m) >= Gather || (job >= Gather && Role(m) != Free)) return false;
    if (job >= Gather && !CanDispatch(user)) return false;
    if (job == Support || job == Reserve) {
        if (int old = Slot(user, job)) user.party_chara[old-1].unk_6[3] = Free;
    }
    Upgrade(m);
    m.unk_6[3] = job;
    m.unk_6[4] = jobs[job].floors;
    return true;
}
// Roll three different categories, drawing without replacement. The Power
// Crystal stays available. Store the rotation and taken slots in existing
// serialized padding so loading an older save needs no schema migration.
struct Pool { Job first; Job last; int weight; };
constexpr Pool pools[] = {
    {Stamina, Stamina, 28}, {Resurrection, Resurrection, 22},
    {Garnet, MoonStone, 30}, {Wealth, Experience, 15}, {LevelUp, LevelUp, 5}
};
inline unsigned Rotation(const CUserDataManager &user) {
    const auto &d = user.unk_44da2;
    if (d[0] != 'R' || d[1] != 'B' || d[2] != 1) return 0;
    return unsigned(d[3]) | (unsigned(d[4]) << 8) | (unsigned(d[5]) << 16) | (unsigned(d[6]) << 24);
}
inline void StoreRotation(CUserDataManager &user, unsigned next) {
    auto &d = user.unk_44da2;
    d[0] = 'R';
    d[1] = 'B';
    d[2] = 1;
    for (int i = 0; i < 4; ++i) d[3+i] = static_cast<u8>(next >> (8*i));
    d[7] = 0;
}
// Resolve on access, including after time skips and loading a save.
inline void RefreshBoard(CUserDataManager &user, unsigned day, float hour) {
    const unsigned period = day * 4u + (hour >= 18 ? 3u : hour >= 12 ? 2u : hour >= 6 ? 1u : 0u);
    if (Rotation(user) != period) StoreRotation(user, period);
}
inline std::array<Job, 5> Offers(const CUserDataManager &user) {
    unsigned state = Rotation(user);
    const auto &d = user.unk_44da2;
    const int taken = d[0] == 'R' && d[1] == 'B' && d[2] == 1 ? d[7] : 0;
    auto draw = [&](int limit) {
        unsigned x = (state += 0x9e3779b9u);
        x = (x ^ (x >> 16)) * 0x85ebca6bu;
        x = (x ^ (x >> 13)) * 0xc2b2ae35u;
        return int((x ^ (x >> 16)) % limit);
    };
    std::array<Job, 5> board{End, End, End, CrystalHunt, Treasure};
    unsigned used = 0;
    int total = 0;
    for (const auto &pool : pools) total += pool.weight;
    for (int slot = 0; slot < 3; ++slot) {
        int roll = draw(total);
        for (const auto &pool : pools) {
            const unsigned bit = 1u << (pool.first - Stamina);
            if (used & bit) continue;
            roll -= pool.weight;
            if (roll >= 0) continue;
            used |= bit;
            total -= pool.weight;
            const Job job = static_cast<Job>(pool.first + draw(pool.last - pool.first + 1));
            if (!(taken & (1 << slot))) board[slot] = job;
            break;
        }
    }
    return board;
}
inline bool HuntResult(int job) { return job >= FlamePair && job <= ProtectorPair; }

inline bool Dispatch(CUserDataManager &user, int id, Job job) {
    const auto board = Offers(user);
    for (int i = 0; i < 5; ++i) {
        if (board[i] != job || job == End) continue;
        Job locked = job;
        if (job == CrystalHunt) {
            // Draw once per dispatch, independent of the world RNG. Retain
            // the result in the job byte through saves and failed pickups.
            unsigned seed = Rotation(user) * 0x9e3779b9u + unsigned(id) * 0x85ebca6bu;
            seed ^= seed >> 16;
            seed *= 0xc2b2ae35u;
            seed ^= seed >> 13;
            locked = static_cast<Job>(FlamePair + seed % (ProtectorPair - FlamePair + 1));
        }
        if (!Assign(user, id, locked)) return false;
        if (i < 3) {
            auto &d = user.unk_44da2;
            if (d[0] != 'R' || d[1] != 'B' || d[2] != 1) StoreRotation(user, 0);
            d[7] |= 1 << i;
        }
        return true;
    }
    return false;
}
inline bool Promote(CUserDataManager &user, int id) {
    if (!Enabled() || id < 1 || id >= count || user.NowPartyCharaID() == count) return false;
    auto &m = user.party_chara[id-1];
    const auto job = Role(m);
    if (!m.status || Active(m) || job >= Gather) return false;
    const int old = user.NowPartyCharaID();
    user.SetPartyCharaStatus(id, PARTY_CHARA_STATUS_IN_PARTY);
    if (old && job != Free) Assign(user, old, job);
    return true;
}
inline void Restore(PARTY_CHARA_INFO &m, int cap, int percent) {
    if (cap <= 0 || percent <= 0) return;
    Upgrade(m);
    const int credit = cap * percent + m.unk_6[5];
    m.point = std::min(cap, m.point + credit / 100);
    m.unk_6[5] = m.point == cap ? 0 : credit % 100;
}
inline void Recover(CUserDataManager *user, int percent) {
    if (!user || !Enabled()) return;
    for (int i = 0; i < count; ++i) {
        auto &m = user->party_chara[i];
        if (Travels(m))
            if (auto *npc = GetPartyNPCData(i + 1)) Restore(m, npc->max_npc_point, percent);
    }
}
// Called once on the battle_clear transition, never on a back-room transfer.
// Six reserved bytes already serialized by SaveJson. Preserve the retail layout.
// Count completions at the transition to ready, regardless of bag capacity.
struct Coordinator {
    u8 &completed;
    u8 &seen;
    enum Greeting { Regular, Introduction, Five, Fifteen };
    Greeting Next() const {
        if (!(seen & 1)) return Introduction;
        if (completed >= 5 && !(seen & 2)) return Five;
        if (completed >= 15 && !(seen & 4)) return Fifteen;
        return Regular;
    }
    void Acknowledge(int greeting) {
        if (greeting != Regular && greeting == Next()) seen |= 1 << (greeting - 1);
    }
};
inline Coordinator CoordinatorState(CUserDataManager &user) {
    auto &data = user.unk_44dc2;
    if (data[0] != 'R' || data[1] != 'O' || data[2] != 'S' || data[3] != 1) {
        data[0] = 'R';
        data[1] = 'O';
        data[2] = 'S';
        data[3] = 1;
        data[4] = data[5] = 0;
    }
    return {data[4], data[5]};
}
inline void CreditClear(CUserDataManager &user) {
    if (!Enabled()) return;
    Recover(&user, 25);
    for (int i = 0; i < count; ++i) {
        auto &m = user.party_chara[i];
        if (Travels(m)) {
            Upgrade(m);
            if (Clears(m) < 3) ++m.unk_6[2];
        } else if (Role(m) >= Gather && m.unk_6[4] && --m.unk_6[4] == 0) {
            auto state = CoordinatorState(user);
            if (state.completed < 255) ++state.completed;
        }
    }
}
// Read-only compatibility for bestiary entries earned before Crystal Hunt.
inline int Notes(const CUserDataManager &user) {
    int total = 0;
    for (int i = 0; i < count; ++i)
        if (Current(user.party_chara[i])) total += user.party_chara[i].unk_6[2] >> 2;
    return total;
}
template<class Grant>
bool Claim(PARTY_CHARA_INFO &m, int choice, Grant grant) {
    const auto job = Role(m);
    const auto *reward = RewardAt(job, choice);
    if (!Enabled() || !reward || m.unk_6[4] || !m.status || Active(m)) return false;
    if (!grant(reward->item, reward->quantity)) return false;
    m.unk_6[3] = Free;
    return true;
}
inline void MoveIn(CUserDataManager &user, int npc, int &occupant) {
    user.SetPartyCharaStatus(npc, PARTY_CHARA_STATUS_IN_HOUSE);
    occupant = npc;
}
} // namespace party
