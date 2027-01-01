#define CT_HOST_BUILD
#include "platform/plugin_state.hpp"
#include "menucommon.hpp"
#include "savedata.hpp"
#include "scenesnd.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace dc2::plugins {
// All wire data consists of full fixed-width fields. Never compare native game structs.
static_assert(sizeof(ct_slot_v1) == 48 && sizeof(ct_world_v1) == 40 && sizeof(ct_player_v1) == 96);
static_assert(offsetof(ct_state_page_v1, rows) == 184);

bool StateFeed::Image::Same(const Image &other) const {
    return rows.size() == other.rows.size() &&
        !std::memcmp(&world, &other.world, sizeof(world)) &&
        !std::memcmp(&player, &other.player, sizeof(player)) &&
        (rows.empty() || !std::memcmp(rows.data(), other.rows.data(), rows.size() * sizeof(ct_slot_v1)));
}

void StateFeed::Clear() {
    mode = 0;
    mode_id = revision = 0;
    current.rows.clear();
    scratch.rows.clear();
}

bool StateFeed::Capture(CSaveData &save, uint32_t kind, uint64_t serial, const CScene &scene,
                        bool back_room, bool trial) {
    return Capture(save, kind, serial, scene.now_map_no, scene.now_sub_map_no,
                   scene.day, scene.time, back_room, trial, &scene);
}

bool StateFeed::Capture(CSaveData &save, uint32_t kind, uint64_t serial, int map, int interior,
                        int day, float hour, bool back_room, bool trial, const CScene *scene) {
    if (!serial || (kind != CT_TOWN && kind != CT_DUNGEON)) return false;
    auto &u = save.user_data;
    auto &w = scratch.world;
    const bool dungeon = kind == CT_DUNGEON;
    const int minute = std::isfinite(hour) && hour >= 0 && hour <= 24 ? int(hour * 60) % 1440 : -1;
    w = {map, interior, -1, -1, GetNowChapter(&save), save.game_progress, day, minute,
         uint32_t(dungeon && back_room), uint32_t(dungeon && trial)};
    const int stage = save.save_dungeon.stage_id;
    if (dungeon && stage >= 0 && stage < SAVE_DUNGEON_NUM) {
        w.stage = stage;
        w.floor = save.save_dungeon.floor_id[stage];
    }
    auto &p = scratch.player;
    p = {u.active_chr_no, u.money, u.yarikomi_medal, u.NowPartyCharaID(),
         u.active_chr_no == USER_CHARA_MONSTER ? u.monster_id : -1, u.party_member};
    for (int i = 0; i < 2; ++i) {
        const auto &c = u.chara_data[i];
        p.vitals[i] = {c.hp.now, c.hp.max, c.status_attr, c.defence};
    }
    p.vitals[CT_RIDEPOD] = {u.robo_data.hp.now, u.robo_data.hp.max, 0, 0};
    p.actor_slot = -1;
    if (scene && scene->player_chara >= 0 && scene->player_chara < scene->chara_num &&
        size_t(scene->player_chara) < std::size(scene->chara)) {
        // GetSceneCharacter can clear a retired slot. Inspection must never do that.
        const auto &slot = scene->chara[scene->player_chara];
        if (slot.status && slot.ResourcesLive()) {
            auto *actor = slot.Resource().Get();
            sceVu0FVECTOR pos{}, rot{};
            actor->GetPosition(pos);
            actor->GetRotation(rot);
            p.actor_slot = scene->player_chara;
            p.has_pose = 1;
            p.x = pos[0];
            p.y = pos[1];
            p.z = pos[2];
            p.yaw = rot[1];
        }
    }

    scratch.rows.clear();
    auto add = [&](CGameDataUsed &item, int place, int owner, int slot) {
        if (item.item_no <= 0) return;
        ct_slot_v1 row{place, owner, slot, item.item_no, item.GetNum(), item.used_type, -1, -1};
        if (item.used_type == USED_ITEM_TYPE_WEAPON) {
            const auto &weapon = item.data.weapon;
            row.level = weapon.level;
            row.synthesis = weapon.fusion_point;
            row.durability = weapon.whp.now;
            row.max_durability = weapon.whp.max;
            row.abs = weapon.abs.now;
            row.max_abs = weapon.abs.max;
        } else if (item.used_type == USED_ITEM_TYPE_ROBO_PART) {
            row.durability = item.data.robopart.whp.now;
            row.max_durability = item.data.robopart.whp.max;
        }
        scratch.rows.push_back(row);
    };
    for (int i = 0; i < MainBagSlots; ++i) add(u.used_data[i], CT_BAG, -1, i);
    for (int i = MainBagSlots; i < BagSlots; ++i) add(u.used_data[i], CT_OVERFLOW, -1, i - MainBagSlots);
    for (int i = 0; i < 2; ++i) {
        auto &c = u.chara_data[i];
        int slot = 0;
        for (auto &item : c.active_item) add(item, CT_QUICK, i, slot++);
        slot = 0;
        for (auto &item : c.equip) add(item, CT_EQUIPPED, i, slot++);
    }
    int slot = 0;
    for (auto &item : u.robo_data.parts) add(item, CT_RIDEPOD_PART, CT_RIDEPOD, slot++);

    if (mode_id == serial && mode == kind && current.Same(scratch)) return false;
    if (mode_id != serial || mode != kind) revision = 0;
    mode_id = serial;
    mode = kind;
    ++revision;
    std::swap(current, scratch);
    return true;
}

bool StateFeed::Page(uint32_t index, ct_state_page_v1 &out) const {
    const auto total = uint32_t(current.rows.size());
    const auto pages = total ? (total - 1) / CT_STATE_ROWS + 1 : 1u;
    if (!mode_id || index >= pages) return false;
    const auto offset = index * CT_STATE_ROWS;
    const auto count = std::min<uint32_t>(CT_STATE_ROWS, total - offset);
    out = {sizeof(out), mode, mode_id, revision, index, pages, count, total,
           MainBagSlots, BagSlots - MainBagSlots, current.world, current.player};
    if (count) std::copy_n(current.rows.data() + offset, count, out.rows);
    return true;
}
} // namespace dc2::plugins
