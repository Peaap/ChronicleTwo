#include "platform/gameplay_balance.hpp"
#include "campaign_save.hpp"
#include "platform/session.hpp"
#include "platform/mod_api.hpp"
#include "platform/native_plugins.hpp"
#include "platform/item_definitions.hpp"
#include "platform/gameplay_services.hpp"
#include <vector>
#include "object/dun/floor_snapshot.hpp"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <limits>
#include <nlohmann/json.hpp>
#include <memory>
#include <type_traits>
#include <utility>

#include "mainloop.hpp"
#include "text/bounded.hpp"
#include "memcard.hpp"
#include "play_time.hpp"
#include "save_slots.hpp"
#include "title.hpp"
#include "userdata.hpp"
#include "platform/weapon_abs.hpp"
#include "platform/party_affinity.hpp"

namespace {
// A floor number identifies a location, not a playthrough. Replacing the
// campaign must also retire snapshots even when the new floor is identical.
struct CampaignSession {
    std::string progress = "{}";
    std::string currentManual;
    bool finalVictory = false;
    int dungeon_tree_flag = 0;
    std::unique_ptr<SaveDocument> floor_entry;
    std::vector<int> pending_items;
    int retry_ticks = 0;
};
CampaignSession session;


u64 MaxUniqueCounter(const SaveSlotList &list) {
    u64 newest = 0;
    for (const auto &slot : list.saves) {
        if (slot.state == SaveSlotState::Ready && slot.info.state) {
            newest = std::max(newest, slot.info.unique_counter);
        }
    }
    return newest;
}

/**
 * Returns the saved stage and floor, using -1 for an invalid stage's floor.
 */
std::pair<int, int> FloorOf(const CSaveData &save) {
    const auto &dungeon = save.save_dungeon;
    if (dungeon.stage_id < 0 || dungeon.stage_id >= SAVE_DUNGEON_NUM) {
        return {dungeon.stage_id, -1};
    }
    return {dungeon.stage_id, dungeon.floor_id[dungeon.stage_id]};
}

// Builds the retail save image; no PC metadata is embedded in the payload.
void BuildImage(SAVEDATA_FORMAT &image, int program_loop_no, unsigned long long newest) {
    auto &save = *GetSaveData();
    std::memset(&image, 0, sizeof(image));
    dc2::text::Copy(image.version, dc2::text::View("dc2Ver4"));
    std::memcpy(&image.save_data, &save, sizeof(save));
    if (save.GetBitFlag(SAVE_FLAG_COSTUME_UNLOCK)) {
        image.costume_bit = save.user_data.GetCostumeBit();
        image.omake_flag |= OMAKE_ENABLE_COSTUME | OMAKE_ENABLE_DUNGEON;
    }
    if (save.GetBitFlag(SAVE_FLAG_FINNY_FRENZY_UNLOCKED)) {
        image.omake_flag |= OMAKE_ENABLE_GYORACE;
    }
    image.dng_tree_flag = session.dungeon_tree_flag;
    image.unique_counter = newest == std::numeric_limits<unsigned long long>::max() ? newest : newest + 1;
    image.progress = save.game_progress;
    image.fish_num = save.user_data.CountFish();
    image.program_loop_no = program_loop_no;
    image.map_no = save.map_no;
    image.dungeon_no = save.save_dungeon.stage_id;
    if (image.dungeon_no >= 0 && image.dungeon_no < SAVE_DUNGEON_NUM) {
        image.floor_id = save.save_dungeon.floor_id[image.dungeon_no];
    }
}

// Every save's, the autosave's included, so that the newest save is the one written last.
u64 NewestCounter() {
    return MaxUniqueCounter(SaveSlotScan(true));
}

// The game as it stands: the retail image and the layouts the towns keep beside their records.
std::unique_ptr<SaveDocument> BuildDocument(int program_loop_no, unsigned long long newest) {
    auto document = std::make_unique<SaveDocument>();
    document->progress = dc2::plugins::SnapshotCampaign(dc2::mods::Snapshot(session.progress));
    BuildImage(document->image, program_loop_no, newest);
    const auto &save = *GetSaveData();
    for (std::size_t i = 0; i < document->towns.size(); ++i) {
        if (const TownLayout *town = PortFindTownLayout(save.edit_data[i])) {
            document->towns[i] = *town;
        }
    }
    return document;
}
} // namespace

bool SaveSlotWriteAutosave(int program_loop_no, const AutosaveSpawn *spawn) {
    if (dc2::floor::InTrial() || dc2::floor::BackFloor()) return false;
    if ((program_loop_no != LOOP_EDIT && program_loop_no != LOOP_DUNGEON) ||
        FilesCreateDirectory(SaveSlotsRoot()) == FilesResult::kFailed) {
        return false;
    }
    // A floor's events can change flags whose effects live only in the running floor (a boss that an arrival
    // scene sets loose, say). The floor load event that loading runs replays those events only from the
    // state before them, so a dungeon autosave is the game as the floor's load event began.
    // Travel inside one floor never requests a new arrival save.
    if (program_loop_no == LOOP_DUNGEON && !dc2::floor::Tracking() && !SaveSlotHasFloorEntry()) {
        return false;
    }
    const auto list = SaveSlotScan(true);
    const auto newest = MaxUniqueCounter(list);
    if (list.read_failed || newest == std::numeric_limits<u64>::max()) {
        return false;
    }
    if (program_loop_no == LOOP_DUNGEON && dc2::floor::Tracking()) {
        auto current = BuildDocument(program_loop_no, newest);
        current->image.dng_tree_flag = 0;
        return dc2::floor::WriteSession(current->progress) &&
               SaveSlotWrite(SaveSlotAutosavePath(), *current, true) == FilesResult::kWritten;
    }
    if (program_loop_no == LOOP_DUNGEON) {
        // Only the counter belongs to the write; the save data, the towns' layouts and the header are the entry's.
        session.floor_entry->image.unique_counter = newest + 1;
        return SaveSlotWrite(SaveSlotAutosavePath(), *session.floor_entry, true) == FilesResult::kWritten;
    }
    auto document = BuildDocument(program_loop_no, newest);
    if (spawn != nullptr) {
        if (spawn->map_no != document->image.map_no) {
            return false;
        }
        document->spawn = *spawn;
        document->spawn->counter = document->image.unique_counter;
    }
    return SaveSlotWrite(SaveSlotAutosavePath(), *document, true) == FilesResult::kWritten;
}

void SaveSlotRecordFloorEntry() {
    if (GetSaveData() == nullptr) {
        session.floor_entry.reset();
        return;
    }
    session.floor_entry = BuildDocument(LOOP_DUNGEON, 0);
    // Loading resumes on the floor itself, never on the floor list.
    session.floor_entry->image.dng_tree_flag = 0;
}

void SaveSlotForgetFloorEntry() { session.floor_entry.reset(); }

bool SaveSlotHasFloorEntry() {
    const CSaveData *save = GetSaveData();
    if (!session.floor_entry || save == nullptr) {
        return false;
    }
    const auto floor = FloorOf(session.floor_entry->image.save_data);
    return floor.second >= 0 && floor == FloorOf(*save);
}


void SetDngTreeFlag(int flag) { session.dungeon_tree_flag = flag; }
void campaign::BindPlugins() {
    dc2::plugins::RestoreCampaign(session.progress);
    session.pending_items.clear();
    session.retry_ticks = 0;
    const auto &defs = dc2::catalog::RegisteredItems();
    if (defs.empty()) return;
    const auto data = nlohmann::json::parse(session.progress);
    const auto claimed = data.value("georamod_starters", nlohmann::json::object());
    if (!claimed.is_object()) return;
    for (const auto &[id, def] : defs)
        if (def.starter && !claimed.contains(def.key)) session.pending_items.push_back(id);
}

bool campaign::PendingStarterItems() { return !session.pending_items.empty(); }

void campaign::GrantStarterItems(CUserDataManager &user) {
    if (!PendingStarterItems() || session.retry_ticks-- > 0) return;
    session.retry_ticks = 59;
    auto data = nlohmann::json::parse(session.progress);
    const auto &defs = dc2::catalog::RegisteredItems();
    std::erase_if(session.pending_items, [&](int id) {
        auto it = defs.find(id);
        if (it == defs.end()) return true;
        if (!dc2::gameplay::GrantReward(user, id, it->second.starter)) return false;
        data["georamod_starters"][it->second.key] = true;
        return true;
    });
    session.progress = data.dump();
}

void campaign::ResetProgress() {
    session = {};
    dc2::mods::Restore(session.progress);
    BindPlugins();
    SaveSlotSetPendingSpawn(std::nullopt);
    dc2::floor::ResetSession();
}
int campaign::LatestRow(bool manual_only) {
    int                row = -1;
    unsigned long long newest = 0;
    for (std::size_t i = 0; i < SaveSlots.saves.size(); ++i) {
        const auto &slot = SaveSlots.saves[i];
        if (manual_only && slot.autosave) continue;
        if (slot.state == SaveSlotState::Ready && slot.info.state && (row < 0 || slot.info.unique_counter > newest)) {
            row = static_cast<int>(i);
            newest = slot.info.unique_counter;
        }
    }
    return row;
}
int campaign::SizeKiB(int loop) {
    return static_cast<int>((SaveJsonWrite(*BuildDocument(loop, MaxUniqueCounter(SaveSlots))).size() + 1023) / 1024);
}

namespace {
FilesResult PublishNewSlot(const SaveDocument &document, std::filesystem::path &path) {
    auto result = FilesResult::kFailed;
    // Rescan and write without replacing, so a competing process cannot turn New Save into an
    // unconfirmed overwrite.
    for (int attempt = 0; attempt < 100; ++attempt) {
        auto current = SaveSlotScan();
        if (current.read_failed) {
            break;
        }
        int number = SaveSlotFirstFree(current);
        if (number < 0) {
            break;
        }
        path = SaveSlotPath(number);
        result = SaveSlotWrite(path, document, false);
        if (result != FilesResult::kExists) {
            break;
        }
    }
    return result;
}

bool CarryGear(const CGameDataUsed &item) {
    return item.item_no > 0 && (item.used_type == USED_ITEM_TYPE_WEAPON ||
        item.used_type == USED_ITEM_TYPE_COSTUME || item.used_type == USED_ITEM_TYPE_ROBO_PART);
}

std::string SourceKey(const SaveSlot &slot) {
    return SaveSlotPath(slot.number, slot.second_card).filename().string();
}
} // namespace

void campaign::OnDungeonEvent(int event) {
    auto *save = GetSaveData();
    // Only the Dark Genie victory script. The movie viewer runs event 18200.
    session.finalVictory = event == 510 && save && !dc2::floor::InTrial() &&
        FloorOf(*save) == std::pair{6, 38} &&
        (save->GetBitFlag(SAVE_FLAG_CHAPTER_8) || save->GetBitFlag(SAVE_FLAG_CHAPTER_8_STARTED));
}

bool campaign::CanOfferPlus() {
    return balance::Get().new_game_plus && session.finalVictory && GetSaveData() && !dc2::floor::InTrial();
}

bool campaign::SourceProtected(int row) {
    if (row < 0 || std::cmp_greater_equal(row, SaveSlots.saves.size())) return false;
    const auto data = nlohmann::json::parse(session.progress);
    return data.contains("ngplus") && data["ngplus"].contains("sources") &&
           data["ngplus"]["sources"].contains(SourceKey(SaveSlots.saves[row]));
}

int campaign::CreatePlusAfterCredits() {
    if (!CanOfferPlus() || FilesCreateDirectory(SaveSlotsRoot()) == FilesResult::kFailed) return 0;
    const auto catalog = SaveSlotScan(true);
    const auto newest = MaxUniqueCounter(catalog);
    if (catalog.read_failed || newest == std::numeric_limits<u64>::max()) return 0;
    const auto &source = *GetSaveData();

    // Start with clean story, quest, map, town and party state. Never load the
    // completed campaign into the active game to construct its successor.
    auto fresh = std::make_unique<SaveDocument>();
    auto &image = fresh->image;
    auto &save = image.save_data;
    save.Initialize();
    save.config = source.config;
    const auto &from = source.user_data;
    auto &to = save.user_data;
    for (int hero = 0; hero < 2; ++hero) {
        auto &out = to.chara_data[hero];
        const auto &in = from.chara_data[hero];
        for (size_t i = 0; i < std::size(out.equip); ++i)
            if (CarryGear(in.equip[i])) out.equip[i] = in.equip[i];
    }
    int next = 0;
    for (const auto &item : from.used_data)
        if (CarryGear(item)) to.used_data[next++] = item;
    to.costume_bit = from.costume_bit;
    to.monster_box = from.monster_box;
    for (size_t i = 0; i < std::size(to.robo_data.parts); ++i)
        if (CarryGear(from.robo_data.parts[i])) to.robo_data.parts[i] = from.robo_data.parts[i];
    for (int i = 0; i < party::count; ++i) {
        const auto &member = from.party_chara[i];
        if (party::Clears(member))
            party::Init(to.party_chara[i], party::Clears(member));
    }

    dc2::text::Copy(image.version, dc2::text::View("dc2Ver4"));
    image.unique_counter = newest + 1;
    image.progress = save.game_progress;
    image.program_loop_no = LOOP_DUNGEON;
    image.dungeon_no = 0;
    image.floor_id = 20;
    image.map_no = save.map_no;
    auto previous = nlohmann::json::parse(session.progress);
    auto sources = nlohmann::json::object();
    if (previous.contains("ngplus") && previous["ngplus"].contains("sources") &&
        previous["ngplus"]["sources"].is_object()) sources = previous["ngplus"]["sources"];
    if (!session.currentManual.empty()) sources[session.currentManual] = true;
    fresh->progress = nlohmann::json{{"ngplus", {{"active", true}, {"opening", true}, {"sources", sources}}}}.dump();
    std::filesystem::path path;
    if (PublishNewSlot(*fresh, path) != FilesResult::kWritten) return 0;
    session.finalVictory = false;
    bool second = false;
    return SaveSlotNumber(path.filename().string(), second) + 1;
}

bool campaign::BeginPlus() {
    auto data = nlohmann::json::parse(session.progress);
    if (!data.contains("ngplus") || !data["ngplus"].contains("opening") ||
        data["ngplus"]["opening"] != true) return false;
    data["ngplus"].erase("opening");
    session.progress = data.dump();
    SaveSlotForgetFloorEntry();
    return true;
}

bool campaign::Save(int &row, bool create, int loop, bool menu_list) {
    if (!create && SourceProtected(row)) return false;
    if (dc2::floor::InTrial()) return false;
    if (!GetSaveData() || SaveSlots.read_failed || row < 0 ||
        (!create && std::cmp_greater_equal(row, SaveSlots.saves.size()))) {
        return false;
    }
    if ((!create && SaveSlots.saves[row].autosave) ||
        FilesCreateDirectory(SaveSlotsRoot()) == FilesResult::kFailed) {
        return false;
    }

    // A confirmed overwrite stays valid even when an unrelated legacy-card root is unreadable.
    const auto newest = std::max(MaxUniqueCounter(SaveSlots), NewestCounter());
    if (newest == std::numeric_limits<u64>::max()) {
        return false;
    }
    const auto document = BuildDocument(loop, newest);
    if (loop == LOOP_DUNGEON && dc2::floor::Tracking()) {
        document->image.dng_tree_flag = 0;
        if (!dc2::floor::WriteSession(document->progress)) return false;
    }

    std::filesystem::path path;
    FilesResult           result = FilesResult::kFailed;
    if (create) {
        result = PublishNewSlot(*document, path);
    } else {
        const auto &slot = SaveSlots.saves[row];
        path = SaveSlotPath(slot.number, slot.second_card);
        // A legacy row can still be replaced, but the original image is never modified.
        result = SaveSlotWrite(slot, *document);
    }
    if (result != FilesResult::kWritten) {
        return false;
    }
    session.currentManual = path.filename().string();
    SaveSlots = menu_list ? SaveSlotMenuList() : SaveSlotScan(false);
    for (std::size_t i = 0; i < SaveSlots.saves.size(); ++i) {
        if (SaveSlots.saves[i].path == path) {
            row = static_cast<int>(i);
        }
    }
    return true;
}

bool dc2::session::Control::Continue(campaign::Destination &target) {
    auto request = std::exchange(pending, std::nullopt);
    if (!request) return false;
    SaveSlots = SaveSlotScan(true);
    for (size_t row = 0; row < SaveSlots.saves.size(); ++row) {
        const auto &slot = SaveSlots.saves[row];
        if (slot.path.filename() != request->filename || slot.path.parent_path() != SaveSlotsRoot()) continue;
        if (slot.state != SaveSlotState::Ready || !campaign::Load(static_cast<int>(row), target)) break;
        std::fprintf(stderr, "launcher: loaded %s loop=%d map=%d dungeon=%d floor=%d\n",
                     request->filename.c_str(), target.loop, target.map, target.dungeon, target.floor);
        return true;
    }
    outcome = Outcome::LoadFailed;
    std::fprintf(stderr, "launcher: selected save unavailable or invalid, staying at title\n");
    return false;
}

bool campaign::Load(int row, Destination &destination) {
    SaveSlotSetPendingSpawn(std::nullopt);
    auto document = std::make_unique<SaveDocument>();
    if (!GetSaveData() || row < 0 || std::cmp_greater_equal(row, SaveSlots.saves.size()) ||
        SaveSlotRead(SaveSlots.saves[row].path, *document) != SaveSlotState::Ready) {
        return false;
    }
    // SaveSlotRead has validated and converted the save; the retail photo address rebinding runs when its menu opens.
    const auto &image = document->image;
    if (image.program_loop_no == LOOP_DUNGEON) {
        if (!dc2::floor::ReadSession(document->progress, image.dungeon_no, image.floor_id)) return false;
    } else {
        dc2::floor::ResetSession();
    }
    auto       *save = GetSaveData();
    std::memcpy(static_cast<void *>(save), &image.save_data, sizeof(*save));
    weapon_abs::UpdateLegacyGauges(save->user_data);
    auto *battle = GetBattleCharaInfo();
    std::memset(battle->status_fraction, 0, sizeof(battle->status_fraction));
    std::memset(battle->monster_power_fraction, 0, sizeof(battle->monster_power_fraction));
    battle->poison_count = 0.0f;
    battle->regen_count = 0.0f;
    for (std::size_t i = 0; i < document->towns.size(); ++i) {
        PortTownLayout(save->edit_data[i]) = std::move(document->towns[i]);
    }
    const auto &slot = SaveSlots.saves[row];
    session = CampaignSession{.progress = std::move(document->progress),
                              .currentManual = slot.autosave ? std::string{} : SourceKey(slot),
                              .dungeon_tree_flag = image.dng_tree_flag,
                              .floor_entry = {}};
    dc2::mods::Restore(session.progress);
    BindPlugins();
    destination = {image.program_loop_no, image.map_no, image.dungeon_no, image.floor_id, image.dng_tree_flag};
    if (SaveSlots.saves[row].autosave && image.program_loop_no == LOOP_EDIT && document->spawn &&
        document->spawn->map_no == image.map_no) {
        SaveSlotSetPendingSpawn(document->spawn);
    }
    if (save->tour.base_day <= 0 && save->GetBitFlag(SAVE_FLAG_FISHING_CONTEST_UNLOCKED)) {
        save->tour.base_day = 7;
    }
    PlayTimeReset();
    dc2::floor::BindLoadedCampaign();
    return true;
}

namespace {
int BestFields(const nlohmann::json &data, const std::string &key) {
    auto it = data.find(key);
    return it != data.end() && it->is_number_integer() && *it > 0 && *it <= INT_MAX ? it->get<int>() : 0;
}
}

int campaign::TrialBest(const std::string &key) {
    return BestFields(nlohmann::json::parse(session.progress), key);
}

// Called between scenes. Never merge temporary drops, story flags or equipment wear.
bool campaign::RestoreTrial(std::string &checkpoint, const std::string &key, int fields, int reward, bool crest, int hero, int &bonus) {
    auto doc = std::make_unique<SaveDocument>();
    auto *save = GetSaveData();
    if (!save || SaveJsonRead(checkpoint, *doc) != SaveJsonError::None) return false;
    auto &image = doc->image;
    if (fields > 0) {
        auto data = nlohmann::json::parse(doc->progress);
        // Only the improvement over the already claimed medal pays synthesis points.
        const auto claimed = key + ".synthesis";
        const int paid = BestFields(data, claimed);
        auto &weapon = image.save_data.user_data.GetCharaDataPtr(hero)->equip[CHARA_EQUIP_MELEE];
        const int before = weapon.RemainFusion();
        if (bonus > paid && !weapon.IsFishingRod()) weapon.AddFusionPoint(bonus - paid);
        bonus = weapon.RemainFusion() - before;
        if (bonus > 0) data[claimed] = paid + bonus;
        if (crest) data[key + ".crest"] = 1;
        const int best = BestFields(data, key);
        if (!best || fields < best) data[key] = fields;
        doc->progress = data.dump();
        image.save_data.user_data.AddMoney(reward);
        checkpoint = SaveJsonWrite(*doc);
    }
    std::memcpy(static_cast<void *>(save), &image.save_data, sizeof(*save));
    for (std::size_t i = 0; i < doc->towns.size(); ++i)
        PortTownLayout(save->edit_data[i]) = std::move(doc->towns[i]);
    session.progress = std::move(doc->progress);
    dc2::mods::Restore(session.progress);
    BindPlugins();
    return true;
}

std::string campaign::DungeonCheckpoint() {
    return SaveJsonWrite(*BuildDocument(LOOP_DUNGEON, 0));
}

// Carry the complete current campaign across the boundary once. Only the parent
// floor's visit/kill record and destination belong to the suspended scene.
std::string campaign::WithExcursionRewards(const std::string &parent) {
    auto old = std::make_unique<SaveDocument>();
    if (SaveJsonRead(parent, *old) != SaveJsonError::None) return {};
    auto current = BuildDocument(LOOP_DUNGEON, 0);
    auto &image = current->image;
    auto &src = old->image.save_data.save_dungeon;
    auto &dst = image.save_data.save_dungeon;
    const auto [stage, floor] = FloorOf(old->image.save_data);
    if (stage < 0 || stage >= SAVE_DUNGEON_NUM || floor < 0 ||
        image.save_data.user_data.active_chr_no != old->image.save_data.user_data.active_chr_no) return {};
    auto *record = src.GetFloorInfoPtr(stage, floor);
    if (!record) return {};
    *dst.GetFloorInfoPtr(stage, floor) = *record;
    image.dungeon_no = dst.stage_id = stage;
    image.floor_id = dst.floor_id[stage] = floor;
    dst.prev_floor_id[stage] = src.prev_floor_id[stage];
    image.map_no = image.save_data.map_no = old->image.map_no;
    image.dng_tree_flag = old->image.dng_tree_flag;
    return SaveJsonWrite(*current);
}

bool campaign::RestoreDungeonCheckpoint(const std::string &text) {
    auto document = std::make_unique<SaveDocument>();
    auto *save = GetSaveData();
    if (!save || SaveJsonRead(text, *document) != SaveJsonError::None) return false;
    const auto &image = document->image;
    const auto &data = image.save_data;
    if (image.program_loop_no != LOOP_DUNGEON || FloorOf(data) != FloorOf(*save) ||
        data.user_data.active_chr_no != save->user_data.active_chr_no) return false;
    // Keep the allocation and addresses borrowed by the running scene. Only restore
    // campaign records that can change on the excursion. Town layouts and photos stay live.
    std::copy_n(data.bit_flag, std::size(data.bit_flag), save->bit_flag);
    std::copy_n(data.short_flag, std::size(data.short_flag), save->short_flag);
    std::copy_n(data.map_flag, std::size(data.map_flag), save->map_flag);
    save->save_dungeon = data.save_dungeon;
    save->day = data.day;
    save->now_time = data.now_time;
    save->time_stop = data.time_stop;
    save->game_progress = data.game_progress;
    save->play_time = data.play_time;
    save->monster_book = data.monster_book;
    save->quest_data = data.quest_data;
    auto &user = save->user_data;
    const auto &saved = data.user_data;
    user.money = saved.money;
    std::copy_n(saved.used_data, std::size(saved.used_data), user.used_data);
    std::copy_n(saved.chara_data, std::size(saved.chara_data), user.chara_data);
    std::copy_n(saved.esa, std::size(saved.esa), user.esa);
    std::copy_n(saved.party_chara, std::size(saved.party_chara), user.party_chara);
    std::copy_n(saved.unk_44da2, 8, user.unk_44da2); // expedition board
    std::copy_n(saved.unk_44dc2, 6, user.unk_44dc2); // coordinator milestones
    user.robo_data = saved.robo_data;
    user.monster_box = saved.monster_box;
    user.yarikomi_medal = saved.yarikomi_medal;
    user.party_member = saved.party_member;
    user.last_refresh_time = saved.last_refresh_time;
    user.npc_refresh_day = saved.npc_refresh_day;
    user.npc_refresh_hour = saved.npc_refresh_hour;
    session.progress = std::move(document->progress);
    dc2::mods::Restore(session.progress);
    BindPlugins();
    return true;
}
