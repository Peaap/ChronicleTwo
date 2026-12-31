#pragma once

#include "platform/gameplay_balance.hpp"
#include "platform/party_policy.hpp"
#include "savedatadungeon.hpp"
#include "userdata.hpp"
#include "npccfg.hpp"
#include "party_specialist.hpp"
#include <algorithm>
#include <array>

namespace party {
constexpr int count = 26;
inline bool Enabled() {
    return balance::Get().companions && Ready();
}
inline bool Expeditions() {
    return balance::Get().expeditions && Ready();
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
    return d[0] == 0xA4 && d[1] == 2 && d[3] < End && (d[3] >= Gather || !d[4]) && d[5] < 100;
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
    return m.status && Query(GM_TRAVELS,{Role(m),Active(m),bool(m.status)})[0] == 1;
}
inline int Slot(const CUserDataManager &user, Job job) {
    for (int i = 0; i < count; ++i)
        if (user.party_chara[i].status && Role(user.party_chara[i]) == job) return i + 1;
    return 0;
}
inline bool Passive(CUserDataManager &user, int id) {
    return user.NowPartyCharaID() == id || (Enabled() && Slot(user, Support) == id && Query(GM_SUPPORT,{Support})[0] == 1);
}
inline bool HasPassive(int active, int id) {
    if (active == id) return true;
    auto *user = GetUserDataMan();
    return user && Enabled() && Slot(*user, Support) == id && Query(GM_SUPPORT,{Support})[0] == 1;
}
inline int AbsPercent(const CUserDataManager *user) {
    if (!user || !Enabled()) return 0;
    int best = 0;
    for (int i = 0; i < count; ++i) {
        const auto &m = user->party_chara[i];
        if (Travels(m)) best = std::max(best, Clears(m));
    }
    return Bonus(best);
}
inline float Abs(const CUserDataManager *user, float value) {
    return value > 0 ? value * (1.f + AbsPercent(user) * .01f) : value;
}
constexpr int maxExpeditions = 2;
inline bool CanDispatch(const CUserDataManager &user) {
    if (!Expeditions()) return false;
    int away = 0;
    for (const auto &member : user.party_chara)
        if (member.status && Role(member) >= Gather && member.unk_6[4]) ++away;
    return away < maxExpeditions && Query(GM_CAPACITY,{away})[0] == 1;
}
inline bool Assign(CUserDataManager &user, int id, Job job) {
    if (!(job >= Gather ? Expeditions() : Enabled()) || id < 1 || id >= count || job < Free || job >= End) return false;
    auto &m = user.party_chara[id-1];
    if (!m.status || Active(m) || Role(m) >= Gather || (job >= Gather && Role(m) != Free)) return false;
    if (Query(GM_ASSIGN,{id,Role(m),job,Active(m),bool(m.status)})[0] != 1) return false;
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
    if (!Expeditions()) return;
    const unsigned period = Query(GM_PERIOD,{int(day),int(std::clamp(hour,0.f,23.f))})[0];
    if (!Ready()) return;
    if (Rotation(user) != period) StoreRotation(user, period);
}
inline std::array<Job, 5> Offers(const CUserDataManager &user) {
    unsigned state = Rotation(user);
    const auto &d = user.unk_44da2;
    const int taken = d[0] == 'R' && d[1] == 'B' && d[2] == 1 ? d[7] : 0;
    const auto ids = Board(state,taken);
    std::array<Job,5> board{};
    for (int i=0; i<5; ++i) {
        const unsigned id = ids[i];
        board[i] = (i<3 && (taken & (1<<i))) || id < Gather || id >= End ? End : static_cast<Job>(id);
    }
    return board;
}
inline bool HuntResult(int job) { return job >= FlamePair && job <= ProtectorPair; }

inline bool Dispatch(CUserDataManager &user, int id, Job job) {
    const auto board = Offers(user);
    for (int i = 0; i < 5; ++i) {
        if (board[i] != job || job == End) continue;
        const unsigned result = Query(GM_LOCK,{int(Rotation(user)),id,job})[0];
        if (job == CrystalHunt ? (result < FlamePair || result > ProtectorPair) : result != unsigned(job)) return false;
        const auto locked = static_cast<Job>(result);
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
    if (Query(GM_PROMOTE,{id,old,job,Active(m),bool(m.status)})[0] != 1) return false;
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
        const auto id = Query(GM_GREETING,{completed,seen})[0];
        return id <= Fifteen ? static_cast<Greeting>(id) : Regular;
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
    if (!Enabled() && !Expeditions()) return;
    if (Enabled()) Recover(&user, Recovery(GM_FLOOR));
    for (int i = 0; i < count; ++i) {
        auto &m = user.party_chara[i];
        if (!m.status) continue;
        const bool training = Enabled() && Travels(m);
        const bool working = Expeditions() && !Active(m) && Role(m) >= Gather && m.unk_6[4];
        if (!training && !working) continue;
        const int clears = Clears(m);
        const auto next = Query(GM_CLEAR,{training,clears,m.unk_6[4],Active(m)});
        if (!Ready()) return;
        if (training && clears < 3 && next[0] == unsigned(clears+1)) {
            Upgrade(m);
            ++m.unk_6[2];
        } else if (working && next[1] == unsigned(m.unk_6[4]-1) && --m.unk_6[4] == 0) {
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
    if (!Expeditions() || !reward || m.unk_6[4] || !m.status || Active(m)) return false;
    if (Query(GM_CLAIM,{job,choice,m.unk_6[4],Active(m),bool(m.status)})[0] != 1) return false;
    if (!grant(reward->item, reward->quantity)) return false;
    m.unk_6[3] = Free;
    return true;
}
inline void MoveIn(CUserDataManager &user, int npc, int &occupant) {
    user.SetPartyCharaStatus(npc, PARTY_CHARA_STATUS_IN_HOUSE);
    occupant = npc;
}
} // namespace party
