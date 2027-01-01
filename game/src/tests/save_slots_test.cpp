#include "platform/georamod_rules.hpp"
#include "save_recovery.hpp"
#include "platform/gameplay_events.hpp"
#include "platform/native_plugins.hpp"
#include "platform/runtime_ownership.hpp"
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <barrier>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "assets/data_registry.hpp"
#include "dataread.hpp"
#include "dng_event.hpp"
#include "dng_main.hpp"
#include "font.hpp"
#include "gamepad.hpp"
#include "inventmn.hpp"
#include "menushop.hpp"
#include "ui/idea_book.hpp"
#include "mainloop.hpp"
#include "menuaqua.hpp"
#include "menucls1.hpp"
#include "menucommon.hpp"
#include "menumain.hpp"
#include "menuop.hpp"
#include "platform/clock.hpp"
#include "platform/config.hpp"
#include "platform/files.hpp"
#include "platform/game_loop_state.hpp"
#include "platform/paths.hpp"
#include "platform_fixture.hpp"
#include "play_time.hpp"
#include "save_json.hpp"
#include "save_slots.hpp"
#include "title.hpp"
#include "campaign_save.hpp"
#include "platform/session.hpp"
#include "platform/party_affinity.hpp"
#include "object/dun/floor_snapshot.hpp"
#include "platform/gameplay_stats.hpp"
#include "platform/gameplay_balance.hpp"
#include "platform/gameplay_services.hpp"
#include "platform/qol.hpp"
#include "platform/georamod_rules.hpp"
#include "dng_object.hpp"
#include "menudraw.hpp"
#include "scene.hpp"
#include "scoped_global_object.hpp"

namespace fs = std::filesystem;

namespace {
/**
 * Restores the selected language and its exact font table after localized fixture work.
 */
struct FontLanguageState {
    std::array<u8, sizeof(FONT_TBL_BIN)> previous_table{};                 /**< Font bytes belonging to the enclosing scope. */
    int                                  previous_language = LanguageCode; /**< Selected language belonging to the enclosing scope. */

    /**
     * Captures the complete font record before the fixture changes its language.
     */
    FontLanguageState() {
        std::memcpy(previous_table.data(), GetYoyakuTblTop() - offsetof(FONT_TBL_BIN, yoyaku_tbl), previous_table.size());
    }

    /**
     * Restores the enclosing language and font record after fixture cleanup.
     */
    ~FontLanguageState() {
        std::memcpy(GetYoyakuTblTop() - offsetof(FONT_TBL_BIN, yoyaku_tbl), previous_table.data(), previous_table.size());
        LanguageCode = previous_language;
    }
};

class SaveSlotTest : public testing::Test {
protected:
    FontLanguageState                font_language; /**< Language and font state restored even after a fixture assertion fails. */
    fs::path                         root;
    std::unique_ptr<SAVEDATA_FORMAT> image = std::make_unique<SAVEDATA_FORMAT>();
    std::unique_ptr<SAVEDATA_FORMAT> buffer = std::make_unique<SAVEDATA_FORMAT>();
    std::unique_ptr<SaveDocument>    document = std::make_unique<SaveDocument>();
    std::unique_ptr<CSaveData>       live = std::make_unique<CSaveData>();
    CSaveData                       *previous = PortActiveSaveData;
    CMemoryCardManager               manager;

    void SetUp() override {
        SaveSlotSetImportHook({});
        root = fs::temp_directory_path() / ("dc2_save_slots_" + std::to_string(dc::test::ProcessId())) / "save";
        fs::remove_all(root.parent_path());
        fs::create_directories(root / "saves");
        PathsSetSaveRoot(root);
        std::memset(image.get(), 0, sizeof(*image));
        std::strcpy(image->version, "dc2Ver4");
        image->map_no = 10;
        image->save_data.map_no = 10;
        image->save_data.game_progress = 2;
        image->save_data.play_time = 123456;
        image->unique_counter = 1;
        PortActiveSaveData = live.get();
        manager.save_buffer = buffer.get();
        manager.InitForMC();
        SaveSlots = {};
        SaveSlotSetPendingSpawn(std::nullopt);
        SaveSlotForgetFloorEntry();
        ClearTowns();
    }

    // The live layouts are found by the address of their record, which a later test's save data may reuse.
    void ClearTowns() {
        for (const CEditData &data : live->edit_data) {
            PortClearTownLayout(data);
        }
    }

    void TearDown() override {
        gameplay_stats::End();
        campaign::ResetProgress();
        SaveSlotSetImportHook({});
        manager.FinishForMC();
        PortActiveSaveData = previous;
        SaveSlots = {};
        SaveSlotSetPendingSpawn(std::nullopt);
        SaveSlotForgetFloorEntry();
        ClearTowns();
        SaveSlotNew = false;
        PathsReset();
        std::error_code error;
        fs::remove_all(root.parent_path(), error);
    }

    // A JSON save of the image at a .json path; the raw image elsewhere, as a legacy save.
    void Write(const fs::path &path) {
        if (path.extension() != ".json") {
            WriteRaw(path);
            return;
        }
        fs::create_directories(path.parent_path());
        const auto text = SaveJsonWrite(Document());
        ASSERT_EQ(FilesWrite(path, text.data(), text.size(), false), FilesResult::kWritten);
    }

    void WriteRaw(const fs::path &path, std::size_t size = sizeof(SAVEDATA_FORMAT)) {
        fs::create_directories(path.parent_path());
        ASSERT_EQ(FilesWrite(path, image.get(), size, false), FilesResult::kWritten);
    }

    static void WriteText(const fs::path &path, std::string_view text) {
        fs::create_directories(path.parent_path());
        ASSERT_EQ(FilesWrite(path, text.data(), text.size(), true), FilesResult::kWritten);
    }

    // The fixture image as a save document with empty towns.
    const SaveDocument &Document() {
        *document = {};
        std::memcpy(static_cast<void *>(&document->image), image.get(), sizeof(*image));
        return *document;
    }

    // The unique counter of the save at a path, JSON or legacy, or 0 when it cannot be read.
    static u64 Counter(const fs::path &path) {
        auto read = std::make_unique<SaveDocument>();
        return SaveSlotRead(path, *read) == SaveSlotState::Ready ? read->image.unique_counter : 0;
    }

    // Changes a value inside the save body, leaving the header and the stored checksum as they were.
    static void Corrupt(const fs::path &path) {
        auto        bytes = Bytes(path);
        std::string text(bytes.begin(), bytes.end());
        const auto  at = text.find("\"time_stop\": 0");
        ASSERT_NE(at, std::string::npos);
        text[at + std::strlen("\"time_stop\": ")] = '1';
        WriteText(path, text);
    }

    static std::vector<char> Bytes(const fs::path &path) {
        std::ifstream input(path, std::ios::binary);
        return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    }

    static std::size_t FlatCount() {
        std::size_t count = 0;
        for (const auto &entry : fs::directory_iterator(SaveSlotsRoot())) {
            bool second = false;
            count += entry.is_regular_file() && SaveSlotNumber(entry.path().filename().string(), second) >= 0;
        }
        return count;
    }

    fs::path Archived(int card, int number) {
        auto name = SaveSlotPath(number).filename().replace_extension();
        return root / "imported" / (card ? "mc1" : "mc0") / name / name;
    }

    fs::path Legacy(int card, int number) {
        auto name = SaveSlotPath(number).filename().replace_extension();
        return root / (card ? "mc1" : "mc0") / name / name;
    }

    // A legacy image in the flat save folder.
    static fs::path Raw(int number, bool second_card = false) {
        return SaveSlotPath(number, second_card).replace_extension();
    }
};

struct SaveSlotImportConfiguration {
    int  card;
    bool collision;
};

class SaveSlotImportTest : public SaveSlotTest, public testing::WithParamInterface<SaveSlotImportConfiguration> {};

INSTANTIATE_TEST_SUITE_P(CardsAndCollisions, SaveSlotImportTest,
                         testing::Values(SaveSlotImportConfiguration{0, false}, SaveSlotImportConfiguration{0, true},
                                         SaveSlotImportConfiguration{1, false}, SaveSlotImportConfiguration{1, true}),
                         [](const testing::TestParamInfo<SaveSlotImportConfiguration> &info) {
                             return "Card" + std::to_string(info.param.card) + (info.param.collision ? "Collision" : "NoCollision");
                         });

std::string MessageText(const CDC2Mes &message) {
    std::string text;
    const auto *font = GetYoyakuTblTop();
    for (int i = 0; i < message.tbl_num; ++i) {
        const auto code = message.tbl[i].code;
        if (code == MES_CODE_SPACE) {
            text += ' ';
        } else if (code == MES_CODE_NEWLINE) {
            text += '\n';
        } else if (code < GetYoyakuTblNum()) {
            text += font[code * 2 + 1] == ' ' ? static_cast<char>(font[code * 2]) : '?';
        }
    }
    return text;
}

/**
 * Reads exactly the initialized bytes of localized save messages through the native asset index.
 */
std::vector<std::uint8_t> SaveMessages(int language) {
    const auto                path = "menu/" + std::to_string(language) + "/save.pac/allmenu.mes";
    const auto                file = DataReadFind(path.c_str());
    std::vector<std::uint8_t> bytes;
    if (!file || !vfs::Read(*file, bytes) || bytes.empty()) {
        return {};
    }
    return bytes;
}

struct MenuRig {
    CSaveMenuClass      menu;
    CMenuKeyFunc        common;
    CMenuPosDataManage  layout = {};
    CMenuPosDataForm    form = {};
    CDC2Mes             message;
    CMenuKeyFunc       *old_common = MenuCommonInfo;
    CMenuPosDataManage *old_layout = MenuPosData;
    CDC2Mes            *old_messages[9]{};
    CMenuPosDataForm   *old_forms[9]{};
    int                 old_language = LanguageCode;

    MenuRig() {
        LanguageCode = LANG_ENGLISH;
        common.key_enable = true;
        MenuCommonInfo = &common;
        MenuPosData = &layout;
        for (int i = 0; i < 9; ++i) {
            old_messages[i] = MenuDCMsg[i];
            old_forms[i] = MenuMesForm[i];
            MenuDCMsg[i] = &message;
            MenuMesForm[i] = &form;
        }
        menu.first_step = false;
        menu.CBaseMenuClass::mode = MENU_ASK_MODE_NONE;
        menu.mode = SAVE_MENU_MODE_SAVE;
        menu.step = SAVE_MENU_STEP_READY;
        menu.page = SAVE_MENU_PAGE_FILE_LIST;
        menu.phase = SAVE_LIST_PHASE_SELECT;
        menu.cursor_form = &form;
        menu.list_form = &form;
        menu.scrlbar_form = &form;
        menu.script = const_cast<char *>("");
        menu.script_size = 0;
        GamePad__2.key_lock = 0;
        GamePad__2.previous_pad[0].button = 0;
        GamePad__2.pad[0].button = 0;
    }

    ~MenuRig() {
        MenuCommonInfo = old_common;
        MenuPosData = old_layout;
        LanguageCode = old_language;
        for (int i = 0; i < 9; ++i) {
            MenuDCMsg[i] = old_messages[i];
            MenuMesForm[i] = old_forms[i];
        }
        GamePad__2.pad[0].button = 0;
    }

    void Press(int button) {
        GamePad__2.pad[0].button = button;
        menu.KeyStep();
        GamePad__2.pad[0].button = 0;
    }

    void Idle() {
        for (int i = 0; i < 10; ++i) {
            menu.KeyStep();
        }
    }
};
} // namespace

TEST_F(SaveSlotTest, GeoraModCampaignRoundTrip) {
    const char *profile = std::getenv("DC2_TEST_CAMPAIGN_PLUGINS");
    if (!profile) GTEST_SKIP() << "Run test_plugin_campaign.py";
    namespace p = dc2::plugins;
    using Kind = dc2::events::Kind;
    using Json = nlohmann::json;
    struct Cleanup { ~Cleanup() { p::Shutdown(); } } cleanup;
    image->program_loop_no = LOOP_EDIT;
    const auto a = SaveSlotPath(0), b = SaveSlotPath(1);
    Write(a);
    Write(b);
    const auto unmodified = Bytes(b);
    int row = 0;
    auto load = [&](const char *pack, const fs::path &file) {
        p::Start(fs::path(profile) / pack);
        ASSERT_EQ(p::Report().size(), 2u);
        for (const auto &r : p::Report())
            ASSERT_EQ(r.loaded, std::string_view(pack) != "off") << r.detail;
        SaveSlots = SaveSlotScan(false);
        row = 0;
        while (row < int(SaveSlots.saves.size()) && SaveSlots.saves[row].path != file) ++row;
        campaign::Destination dest{};
        ASSERT_TRUE(campaign::Load(row, dest));
        p::Enter(false);
    };
    auto save = [&](const fs::path &file) {
        ASSERT_TRUE(campaign::Save(row, false, LOOP_EDIT));
        p::Leave();
        ASSERT_EQ(SaveSlotRead(file, *document), SaveSlotState::Ready);
    };
    auto inspect = [&](int schema, int first, int second) {
        const auto progress = Json::parse(document->progress);
        for (auto id : {"field_ledger", "ledger_wasm"}) {
            const auto &rec = progress.at("georamod").at(id);
            EXPECT_EQ(rec.at("schema"), schema);
            EXPECT_EQ(rec.at("words")[0], first);
            EXPECT_EQ(rec.at("words")[1], second);
        }
    };
    ASSERT_NO_FATAL_FAILURE(load("v1", a));
    p::Observe({.kind = Kind::FloorClear});
    p::Observe({.kind = Kind::FloorClear});
    ASSERT_NO_FATAL_FAILURE(save(a));
    inspect(1, 2, 0);
    const auto records = Json::parse(document->progress);
    ASSERT_NO_FATAL_FAILURE(load("off", a));
    live->user_data.money = 737;
    p::Observe({.kind = Kind::FloorClear});
    ASSERT_NO_FATAL_FAILURE(save(a));
    EXPECT_EQ(Json::parse(document->progress), records);
    EXPECT_EQ(Bytes(b), unmodified);
    const auto before = Bytes(a);
    ASSERT_NO_FATAL_FAILURE(load("v2", a));
    EXPECT_EQ(live->user_data.money, 737);
    EXPECT_EQ(Bytes(a), before);
    p::Observe({.kind = Kind::MonsterDefeated, .credited = true});
    p::Observe({.kind = Kind::FloorClear});
    ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_EDIT, nullptr));
    ASSERT_EQ(SaveSlotRead(SaveSlotAutosavePath(), *document), SaveSlotState::Ready);
    inspect(2, 1, 3);
    ASSERT_NO_FATAL_FAILURE(save(a));
    inspect(2, 1, 3);
    const auto migrated = Json::parse(document->progress);
    for (const char *variant : {"v1", "decline", "off", "unaware"}) {
        ASSERT_NO_FATAL_FAILURE(load(variant, a));
        for (const auto &r : p::Report()) EXPECT_FALSE(r.loaded);
        p::Observe({.kind = Kind::FloorClear});
        ASSERT_NO_FATAL_FAILURE(save(a));
        EXPECT_EQ(Json::parse(document->progress), migrated);
    }
    ASSERT_NO_FATAL_FAILURE(load("v2", b));
    ASSERT_NO_FATAL_FAILURE(save(b));
    inspect(2, 0, 0);
    ASSERT_NO_FATAL_FAILURE(load("v2", a));
    p::Observe({.kind = Kind::FloorClear});
    ASSERT_NO_FATAL_FAILURE(save(a));
    inspect(2, 1, 4);
    auto mixed = Json::parse(document->progress);
    mixed["georamod"]["absent"] = {{"custom", "kept"}};
    mixed["georamod"]["ledger_wasm"]["words"][0] = -1;
    mixed["mods"]["counter"] = {{"version", 1}, {"data", {{"visits", 9}}}};
    document->progress = mixed.dump();
    ASSERT_EQ(SaveSlotWrite(a, *document, true), FilesResult::kWritten);
    ASSERT_NO_FATAL_FAILURE(load("v2", a));
    p::Observe({.kind = Kind::FloorClear});
    ASSERT_NO_FATAL_FAILURE(save(a));
    mixed["georamod"]["field_ledger"]["words"][1] = 5;
    EXPECT_EQ(Json::parse(document->progress), mixed);
    campaign::ResetProgress();
    for (const auto &r : p::Report()) EXPECT_TRUE(r.loaded);
    const auto fresh = Json::parse(p::SnapshotCampaign("{}"));
    EXPECT_EQ(fresh["georamod"]["ledger_wasm"]["words"][1], 0);
}

TEST_F(SaveSlotTest, NewGamePlusCreatesAnIndependentCampaign) {
    auto &source = image->save_data;
    source.SetBitFlag(SAVE_FLAG_CHAPTER_8, 1);
    source.SetBitFlag(111, 1);
    source.game_progress = 10;
    source.user_data.money = 876;
    source.save_dungeon.GetFloorInfoPtr(0, 7)->flag = DNG_FLOOR_FLAG_CLEAR;
    auto &u = source.user_data;
    auto &weapon = u.chara_data[0].equip[0];
    weapon.item_no = 2;
    weapon.used_type = USED_ITEM_TYPE_WEAPON;
    weapon.data.weapon.fusion_point = 83;
    u.chara_data[1].equip[1] = weapon;
    u.chara_data[1].equip[1].item_no = 92;
    u.used_data[149] = weapon;
    u.used_data[0].item_no = 270;
    u.used_data[0].used_type = USED_ITEM_TYPE_ITEM;
    u.monster_box.monster[1].enable = 1;
    auto &npc = u.party_chara[0];
    npc.status = PARTY_CHARA_STATUS_JOINED;
    npc.chara_no = 1;
    npc.unk_6[0] = 0xA4;
    npc.unk_6[1] = 1;
    npc.unk_6[2] = 3;
    npc.unk_6[3] = 4;
    const auto original = SaveSlotPath(0);
    image->program_loop_no = LOOP_EDIT;
    Write(original);
    const auto before = Bytes(original);
    SaveSlots = SaveSlotScan(true);
    campaign::Destination dest{};
    ASSERT_TRUE(campaign::Load(0, dest));
    live->save_dungeon.stage_id = 6;
    live->save_dungeon.floor_id[6] = 38;
    live->user_data.chara_data[0].equip[0].data.weapon.fusion_point = 97;
    live->user_data.money = 42;
    campaign::OnDungeonEvent(510);
    ASSERT_TRUE(campaign::CanOfferPlus());
    ASSERT_EQ(campaign::CreatePlusAfterCredits(), 2);
    EXPECT_EQ(campaign::CreatePlusAfterCredits(), 0);
    EXPECT_EQ(live->user_data.money, 42);
    SaveSlots = SaveSlotScan(true);
    ASSERT_EQ(SaveSlots.saves.size(), 2u);
    int row = SaveSlots.saves[0].path == original ? 1 : 0;
    EXPECT_TRUE(SaveSlots.saves[row].new_game_plus);
    EXPECT_FALSE(SaveSlots.saves[1-row].new_game_plus);
    ASSERT_TRUE(campaign::Load(row, dest));
    EXPECT_TRUE(campaign::BeginPlus());
    EXPECT_FALSE(campaign::BeginPlus());
    EXPECT_EQ(live->game_progress, 1);
    EXPECT_EQ(live->play_time, 0);
    EXPECT_FALSE(live->GetBitFlag(111));
    EXPECT_FALSE(live->GetBitFlag(SAVE_FLAG_CHAPTER_8));
    EXPECT_EQ(live->save_dungeon.GetFloorInfoPtr(0,7)->flag, 0);
    auto &out = live->user_data;
    EXPECT_EQ(out.money, 0);
    EXPECT_EQ(out.chara_data[0].equip[0].data.weapon.fusion_point, 97);
    EXPECT_EQ(out.chara_data[1].equip[1].item_no, 92);
    EXPECT_EQ(out.used_data[0].item_no, 2);
    EXPECT_EQ(out.used_data[1].item_no, 0);
    EXPECT_TRUE(out.monster_box.monster[1].enable);
    EXPECT_EQ(out.party_chara[0].status, 0);
    EXPECT_EQ(out.party_chara[0].chara_no, -1);
    EXPECT_EQ(party::Clears(out.party_chara[0]), 2);
    int old = 1 - row;
    EXPECT_FALSE(campaign::Save(old, false, LOOP_EDIT));
    live->map_no = 10;
    ASSERT_TRUE(campaign::Save(row, false, LOOP_EDIT));
    ASSERT_TRUE(campaign::Load(row, dest));
    EXPECT_FALSE(campaign::BeginPlus());
    EXPECT_EQ(party::Clears(live->user_data.party_chara[0]), 2);
    EXPECT_TRUE(campaign::SourceProtected(1-row));
    EXPECT_TRUE(SaveSlotScan(false).saves[row].new_game_plus);
    EXPECT_FALSE(SaveSlotScan(false).saves[1-row].new_game_plus);
    ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_EDIT));
    EXPECT_TRUE(SaveSlotScan(true).saves.front().new_game_plus);
    EXPECT_EQ(Bytes(original), before);
}

TEST_F(SaveSlotTest, NewGamePlusHasNoSquareShortcut) {
    image->save_data.SetBitFlag(SAVE_FLAG_CHAPTER_8, 1);
    Write(SaveSlotPath(0));
    const auto before = Bytes(SaveSlotPath(0));
    SaveSlots = SaveSlotScan(true);
    MenuRig rig;
    rig.menu.mode = SAVE_MENU_MODE_LOAD;
    rig.Idle();
    rig.Press(PAD_SQUARE);
    EXPECT_NE(rig.menu.phase, SAVE_LIST_PHASE_NOTICE);
    EXPECT_EQ(SaveSlotScan(true).saves.size(), 1u);
    EXPECT_EQ(Bytes(SaveSlotPath(0)), before);
}

TEST_F(SaveSlotTest, NewGamePlusRequiresChapterEightFinalVictory) {
    live->save_dungeon.stage_id = 6;
    live->save_dungeon.floor_id[6] = 38;
    campaign::OnDungeonEvent(510);
    EXPECT_FALSE(campaign::CanOfferPlus());
    live->SetBitFlag(SAVE_FLAG_CHAPTER_8_STARTED, 1);
    campaign::OnDungeonEvent(18200);
    EXPECT_EQ(campaign::CreatePlusAfterCredits(), 0);
    live->save_dungeon.floor_id[6] = 37;
    campaign::OnDungeonEvent(510);
    EXPECT_FALSE(campaign::CanOfferPlus());
    live->save_dungeon.floor_id[6] = 38;
    campaign::OnDungeonEvent(510);
    EXPECT_TRUE(campaign::CanOfferPlus());
    campaign::OnDungeonEvent(18200);
    EXPECT_FALSE(campaign::CanOfferPlus());
    EXPECT_TRUE(SaveSlotScan(true).saves.empty());
}

TEST_F(SaveSlotTest, ExcursionPreservesSpendingAndRewardsWithoutRepeatingThem) {
    auto &d = live->save_dungeon;
    d.stage_id = 1;
    d.floor_id[1] = 4;
    d.GetFloorInfoPtr(1, 4)->kill_count = 9;
    live->user_data.money = 250;
    auto parent = campaign::DungeonCheckpoint();
    d.floor_id[1] = 3;
    d.GetFloorInfoPtr(1, 3)->kill_count = 5;
    d.GetFloorInfoPtr(1, 4)->kill_count = 0;
    live->user_data.money -= 70;
    live->user_data.yarikomi_medal = 7;
    auto merged = campaign::WithExcursionRewards(parent);
    ASSERT_FALSE(merged.empty());
    d.floor_id[1] = 4;
    for (int i = 0; i < 2; ++i) {
        ASSERT_TRUE(campaign::RestoreDungeonCheckpoint(merged));
        EXPECT_EQ(live->user_data.money, 180);
        EXPECT_EQ(live->user_data.yarikomi_medal, 7);
        EXPECT_EQ(d.GetFloorInfoPtr(1, 4)->kill_count, 9);
        EXPECT_EQ(d.GetFloorInfoPtr(1, 3)->kill_count, 5);
    }
}

TEST_F(SaveSlotTest, InvalidDungeonExtensionDoesNotReplaceCampaign) {
    live->user_data.money = 321;
    image->program_loop_no = LOOP_DUNGEON;
    image->dungeon_no = image->save_data.save_dungeon.stage_id = 1;
    image->floor_id = image->save_data.save_dungeon.floor_id[1] = 3;
    for (const auto *payload : {R"({"dungeonSnapshot":{"version":2}})",
                               R"({"dungeonSnapshot":{"version":1,"active":{"stage":1,"floor":3,"seed":1,"random":2,"layout":"zz"}}})"}) {
        Document();
        document->progress = payload;
        WriteText(SaveSlotPath(0), SaveJsonWrite(*document));
        SaveSlots = SaveSlotScan(false);
        ASSERT_EQ(SaveSlots.saves.size(), 1u);
        campaign::Destination target{};
        EXPECT_FALSE(campaign::Load(0, target));
        EXPECT_EQ(live->user_data.money, 321);
        EXPECT_FALSE(dc2::floor::Tracking());
    }
}

TEST_F(SaveSlotTest, NamesAreCanonicalAndIgnoreTemporaryFiles) {
    bool second = false;
    EXPECT_EQ(SaveSlotNumber("BESCES-51190dkcl0", second), 0);
    EXPECT_FALSE(second);
    EXPECT_EQ(SaveSlotNumber("BESCES-51190dkcl0.json", second), 0);
    EXPECT_FALSE(second);
    EXPECT_EQ(SaveSlotNumber("BESCES-51190dkcl999999999.card2", second), 999999999);
    EXPECT_TRUE(second);
    EXPECT_EQ(SaveSlotNumber("BESCES-51190dkcl3.card2.json", second), 3);
    EXPECT_TRUE(second);
    EXPECT_EQ(SaveSlotPath(3, true).filename(), "BESCES-51190dkcl3.card2.json");
    EXPECT_EQ(SaveSlotAutosavePath().filename(), "autosave.json");
    for (const auto *name : {"BESCES-51190dkcl01", "BESCES-51190dkcl-1", "BESCES-51190dkcl1000000000",
                             "BESCES-51190dkcl0.123.tmp", "BESCES-51190dkcl0.json.1a2b.tmp", "BESCES-51190dkcl",
                             "BESCES-51190dkcl0.json.json", "icon.sys", "../BESCES-51190dkcl0"}) {
        EXPECT_EQ(SaveSlotNumber(name, second), -1) << name;
    }
}

TEST_F(SaveSlotTest, LegacyInventoryImageKeepsFollowingFields) {
    auto &user = image->save_data.user_data;
    user.money = 789;
    auto *bytes = reinterpret_cast<char *>(image.get());
    auto *gap = reinterpret_cast<char *>(&user.used_data[LegacyBagSlots]);
    constexpr size_t growth = ExtraBagSlots * sizeof(CGameDataUsed);
    std::memmove(gap, gap + growth, sizeof(*image) - (gap - bytes) - growth);
    WriteRaw(Raw(0), sizeof(*image) - growth);
    ASSERT_EQ(SaveSlotRead(Raw(0), *document), SaveSlotState::Ready);
    auto &copy = document->image.save_data.user_data;
    EXPECT_EQ(copy.money, 789);
    for (int i = LegacyBagSlots; i < BagSlots; ++i) EXPECT_LE(copy.used_data[i].item_no, 0);
}

TEST_F(SaveSlotTest, ImportsBothCardsAndArchivesCompleteOriginalEntries) {
    std::vector<std::vector<char>> originals;
    for (int number = 0; number < 3; ++number) {
        image->unique_counter = number + 1;
        Write(Legacy(0, number));
        originals.push_back(Bytes(Legacy(0, number)));
    }
    image->unique_counter = 99;
    Write(Legacy(1, 0));
    const auto second = Bytes(Legacy(1, 0));
    const auto icon = Legacy(0, 0).parent_path() / "icon.sys";
    std::ofstream(icon) << "original icon";
    const auto icon_bytes = Bytes(icon);
    auto       list = SaveSlotScan();
    ASSERT_EQ(list.saves.size(), 4);
    EXPECT_FALSE(list.read_failed);
    for (int number = 0; number < 3; ++number) {
        EXPECT_EQ(Bytes(Archived(0, number)), originals[number]);
        EXPECT_EQ(Counter(SaveSlotPath(number)), number + 1);
    }
    EXPECT_EQ(Bytes(Archived(1, 0)), second);
    EXPECT_EQ(Counter(SaveSlotPath(0, true)), 99);
    EXPECT_EQ(Bytes(Archived(0, 0).parent_path() / "icon.sys"), icon_bytes);
    EXPECT_FALSE(fs::exists(Legacy(0, 0).parent_path()));
    EXPECT_FALSE(fs::exists(Legacy(1, 0).parent_path()));
    EXPECT_EQ(SaveSlotScan().saves.size(), 4); // Reopening never duplicates imports.
}

TEST_F(SaveSlotTest, DifferentLegacyCollisionImportsWithoutReplacingFlatFile) {
    Write(Legacy(0, 0));
    const auto original = Bytes(Legacy(0, 0));
    image->unique_counter = 42;
    Write(SaveSlotPath(0));
    auto before = Bytes(SaveSlotPath(0));
    auto list = SaveSlotScan();
    ASSERT_EQ(list.saves.size(), 2);
    EXPECT_EQ(list.saves[0].info.unique_counter, 42);
    EXPECT_EQ(Counter(SaveSlotPath(1)), 1);
    EXPECT_EQ(Bytes(Archived(0, 0)), original);
    EXPECT_EQ(SaveSlotScan().saves.size(), 2);
    fs::remove(SaveSlotPath(1));
    EXPECT_EQ(SaveSlotScan().saves.size(), 1);
    EXPECT_EQ(Bytes(SaveSlotPath(0)), before);
}

TEST_F(SaveSlotTest, UnusableEntriesReserveNamesEvenWhenUnreadableRowsAreSkipped) {
    WriteRaw(Raw(0), 100);
    image->incomplete = 1;
    Write(Raw(1));
    image->incomplete = 0;
    image->check_digit = 999999;
    Write(Raw(2));
    image->check_digit = 0;
    std::memset(image->version, 'x', sizeof(image->version));
    Write(Raw(3));
    fs::create_directory(SaveSlotPath(4));
    fs::create_directories(Legacy(0, 5).parent_path());
    WriteText(SaveSlotPath(6), "{\"format\": \"something else\"}");
    auto before = Bytes(Raw(2));
    auto list = SaveSlotScan();
    ASSERT_EQ(list.saves.size(), 5);
    EXPECT_EQ(list.saves[0].state, SaveSlotState::WrongSize);
    EXPECT_EQ(list.saves[1].state, SaveSlotState::Incomplete);
    EXPECT_EQ(list.saves[2].state, SaveSlotState::Ready);
    EXPECT_EQ(SaveSlotRead(Raw(2), *document), SaveSlotState::BadChecksum);
    EXPECT_EQ(list.saves[3].state, SaveSlotState::WrongVersion);
    EXPECT_EQ(list.saves[4].state, SaveSlotState::Invalid);
    EXPECT_STREQ(SaveSlotStatus(list.saves[4].state), "Unusable save (contents)");
    EXPECT_EQ(SaveSlotRows(list, true), 6);
    EXPECT_EQ(SaveSlotRows(list, false), 5);
    EXPECT_EQ(SaveSlotFirstFree(list), 7);
    EXPECT_EQ(Bytes(Raw(2)), before);
    EXPECT_FALSE(fs::exists(root / "imported"));
}

TEST_F(SaveSlotTest, CatalogHasNoRetailSlotLimitAndOnlyOneNewRow) {
    for (int number = 0; number < 31; ++number) {
        image->unique_counter = number + 1;
        Write(SaveSlotPath(number));
    }
    manager.GetAllSaveFileInfo();
    EXPECT_EQ(manager.CheckDataFileNum(), 31);
    EXPECT_EQ(manager.GetUpdateFile(), 30);
    EXPECT_EQ(manager.CheckMaxUniqueCounter(), 31);
    EXPECT_EQ(SaveSlotRows(SaveSlots, false), 31);
    EXPECT_EQ(SaveSlotRows(SaveSlots, true), 32);
    for (int row = -1; row <= 32; ++row) {
        EXPECT_EQ(SaveSlotIsNew(SaveSlots, row, true), row == 31);
        EXPECT_FALSE(SaveSlotIsNew(SaveSlots, row, false));
    }
    SaveSlotNew = true;
    manager.SaveToMc(31);
    ASSERT_EQ(manager.error.code, MC_ERROR_NONE);
    EXPECT_TRUE(fs::is_regular_file(SaveSlotPath(31)));
    EXPECT_EQ(SaveSlotRows(SaveSlots, true), 33);
}

TEST_F(SaveSlotTest, NewSaveCannotReplaceAFileCreatedAfterDiscovery) {
    manager.GetAllSaveFileInfo();
    Write(SaveSlotPath(0));
    auto original = Bytes(SaveSlotPath(0));
    SaveSlotNew = true;
    manager.SaveToMc(0);
    ASSERT_EQ(manager.error.code, MC_ERROR_NONE);
    EXPECT_EQ(Bytes(SaveSlotPath(0)), original);
    EXPECT_TRUE(fs::is_regular_file(SaveSlotPath(1)));
    EXPECT_EQ(manager.file_no, 1);
}

TEST_F(SaveSlotTest, LoadBeyondRetailLimitRestoresPayloadAndTransition) {
    image->program_loop_no = LOOP_DUNGEON;
    image->dungeon_no = 2;
    image->floor_id = 4;
    image->dng_tree_flag = 1;
    Write(SaveSlotPath(81));
    manager.GetAllSaveFileInfo();
    ASSERT_EQ(manager.LoadFromMc(0), MC_STEP_DONE);
    EXPECT_EQ(manager.error.code, MC_ERROR_NONE);
    EXPECT_EQ(live->map_no, 10);
    EXPECT_EQ(live->play_time, 123456);
    EXPECT_EQ(manager.load_program_loop_no, LOOP_DUNGEON);
    EXPECT_EQ(manager.load_dungeon_no, 2);
    EXPECT_EQ(manager.load_floor_id, 4);
    EXPECT_EQ(manager.load_dng_tree_flag, 1);
}

TEST_F(SaveSlotTest, DungeonAutosaveLoadsOnItsFloor) {
    live->save_dungeon.stage_id = 3;
    live->save_dungeon.floor_id[3] = 7;
    SaveSlotRecordFloorEntry();
    SetDngTreeFlag(1);
    ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_DUNGEON));
    SetDngTreeFlag(0);

    manager.GetAllSaveFileInfo();
    ASSERT_EQ(manager.LoadFromMc(0), MC_STEP_DONE);
    EXPECT_EQ(manager.error.code, MC_ERROR_NONE);
    EXPECT_EQ(manager.load_program_loop_no, LOOP_DUNGEON);
    EXPECT_EQ(manager.load_dungeon_no, 3);
    EXPECT_EQ(manager.load_floor_id, 7);
    EXPECT_EQ(manager.load_dng_tree_flag, 0);
}

// Underground Channel's pump room: Linda's arrival scene sets flag 103 and then sets the boss loose. A save of
// the floor after the scene would load with the flag set and no boss, so the autosave keeps the floor's entry.
TEST_F(SaveSlotTest, DungeonAutosaveKeepsTheStateTheFloorWasEnteredWith) {
    live->save_dungeon.stage_id = 0;
    live->save_dungeon.floor_id[0] = 4;
    live->user_data.money = 303;
    DungeonFloorInit();
    live->SetBitFlag(103, 1);
    live->user_data.money = 999;
    ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_DUNGEON));

    ASSERT_EQ(SaveSlotRead(SaveSlotAutosavePath(), *document), SaveSlotState::Ready);
    EXPECT_EQ(document->image.program_loop_no, LOOP_DUNGEON);
    EXPECT_EQ(document->image.dungeon_no, 0);
    EXPECT_EQ(document->image.floor_id, 4);
    EXPECT_EQ(document->image.save_data.GetBitFlag(103), 0);
    EXPECT_EQ(document->image.save_data.user_data.money, 303);
    // The live game is untouched, and a town autosave still writes it as it stands.
    EXPECT_EQ(live->GetBitFlag(103), 1);
    ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_EDIT));
    ASSERT_EQ(SaveSlotRead(SaveSlotAutosavePath(), *document), SaveSlotState::Ready);
    EXPECT_EQ(document->image.save_data.GetBitFlag(103), 1);
}

TEST_F(SaveSlotTest, DungeonAutosaveNeedsAnEntryStateOfTheCurrentFloor) {
    live->save_dungeon.stage_id = 0;
    live->save_dungeon.floor_id[0] = 3;
    EXPECT_FALSE(SaveSlotHasFloorEntry());
    EXPECT_FALSE(SaveSlotWriteAutosave(LOOP_DUNGEON));
    EXPECT_FALSE(fs::exists(SaveSlotAutosavePath()));

    SaveSlotRecordFloorEntry();
    EXPECT_TRUE(SaveSlotHasFloorEntry());
    ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_DUNGEON));
    const auto original = Bytes(SaveSlotAutosavePath());
    // Another floor, or the same floor number of another dungeon, is not the recorded one.
    live->save_dungeon.floor_id[0] = 4;
    EXPECT_FALSE(SaveSlotHasFloorEntry());
    EXPECT_FALSE(SaveSlotWriteAutosave(LOOP_DUNGEON));
    live->save_dungeon.floor_id[0] = 3;
    live->save_dungeon.stage_id = 1;
    live->save_dungeon.floor_id[1] = 3;
    EXPECT_FALSE(SaveSlotWriteAutosave(LOOP_DUNGEON));
    live->save_dungeon.stage_id = -1;
    EXPECT_FALSE(SaveSlotHasFloorEntry());
    EXPECT_EQ(Bytes(SaveSlotAutosavePath()), original);

    live->save_dungeon.stage_id = 0;
    EXPECT_TRUE(SaveSlotHasFloorEntry());
    SaveSlotForgetFloorEntry();
    EXPECT_FALSE(SaveSlotHasFloorEntry());
    EXPECT_FALSE(SaveSlotWriteAutosave(LOOP_DUNGEON));
    EXPECT_EQ(Bytes(SaveSlotAutosavePath()), original);
}

namespace {

/**
 * Builds a town layout exceeding retail capacity with houses, placement history and a river grid.
 */
TownLayout LargeTown(int seed) {
    TownLayout town;
    const int  parts = EDIT_DATA_PARTS_MAX + 40;
    for (int i = 0; i < parts; ++i) {
        TownPart part;
        part.id = seed * 1000 + i + 1;
        part.state = static_cast<s8>(1 + i % 2);
        part.angle = static_cast<s8>(i % 4);
        part.pos = {static_cast<s16>(i), static_cast<s16>(seed), static_cast<s16>(-i)};
        part.color[i % EDIT_DATA_COLOR_MAX] = {0x80, static_cast<u8>(i), static_cast<u8>(seed)};
        part.house_no = i % 10 == 0 ? i / 10 + 1 : 0;
        town.parts.push_back(part);
    }
    for (int i = 0; i < parts / 10 + 1; ++i) {
        town.houses.push_back({.npc_no = static_cast<s16>(seed * 100 + i)});
    }
    for (int i = 1; i < parts; ++i) {
        town.place_log.push_back({.parts_no = static_cast<s16>(i), .base_no = static_cast<s16>(i - 1)});
    }
    TownGrid river;
    river.num_x = 3;
    river.num_z = 2;
    river.pos = {1, 2, 3};
    river.cells = {1, 0, 1, 1, 0, static_cast<u8>(seed & 1)};
    town.grids.push_back(river);
    return town;
}

/**
 * Checks every saved component of a town layout.
 */
void ExpectSameTown(const TownLayout &actual, const TownLayout &expected) {
    ASSERT_EQ(actual.parts.size(), expected.parts.size());
    for (std::size_t i = 0; i < expected.parts.size(); ++i) {
        EXPECT_EQ(actual.parts[i].id, expected.parts[i].id) << i;
        EXPECT_EQ(actual.parts[i].state, expected.parts[i].state) << i;
        EXPECT_EQ(actual.parts[i].angle, expected.parts[i].angle) << i;
        EXPECT_EQ(actual.parts[i].pos, expected.parts[i].pos) << i;
        EXPECT_EQ(actual.parts[i].color, expected.parts[i].color) << i;
        EXPECT_EQ(actual.parts[i].house_no, expected.parts[i].house_no) << i;
    }
    ASSERT_EQ(actual.houses.size(), expected.houses.size());
    for (std::size_t i = 0; i < expected.houses.size(); ++i) {
        EXPECT_EQ(actual.houses[i].npc_no, expected.houses[i].npc_no) << i;
    }
    ASSERT_EQ(actual.place_log.size(), expected.place_log.size());
    for (std::size_t i = 0; i < expected.place_log.size(); ++i) {
        EXPECT_EQ(actual.place_log[i].parts_no, expected.place_log[i].parts_no) << i;
        EXPECT_EQ(actual.place_log[i].base_no, expected.place_log[i].base_no) << i;
    }
    ASSERT_EQ(actual.grids.size(), expected.grids.size());
    for (std::size_t i = 0; i < expected.grids.size(); ++i) {
        EXPECT_EQ(actual.grids[i].num_x, expected.grids[i].num_x) << i;
        EXPECT_EQ(actual.grids[i].num_z, expected.grids[i].num_z) << i;
        EXPECT_EQ(actual.grids[i].pos, expected.grids[i].pos) << i;
        EXPECT_EQ(actual.grids[i].cells, expected.grids[i].cells) << i;
    }
}

} // namespace

// The towns' Georama layouts are kept beside the save data, found by the address of the live town records, so the
// dungeon autosave's entry state owns copies of them: the autosave writes and loads every layout, past retail's part
// limit too, rather than the empty towns a copy of the save data alone would find.
TEST_F(SaveSlotTest, DungeonAutosaveRoundTripsTheTownsLayouts) {
    const TownLayout first = LargeTown(1);
    const TownLayout second = LargeTown(2);
    PortTownLayout(live->edit_data[1]) = first;
    PortTownLayout(live->edit_data[3]) = second;
    live->save_dungeon.stage_id = 2;
    live->save_dungeon.floor_id[2] = 5;
    DungeonFloorInit();
    // The entry state holds the towns as the floor began, whatever later becomes of the live layouts.
    PortTownLayout(live->edit_data[1]).parts.resize(1);
    PortClearTownLayout(live->edit_data[3]);
    ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_DUNGEON));

    ASSERT_EQ(SaveSlotRead(SaveSlotAutosavePath(), *document), SaveSlotState::Ready);
    EXPECT_EQ(document->image.program_loop_no, LOOP_DUNGEON);
    ExpectSameTown(document->towns[1], first);
    ExpectSameTown(document->towns[3], second);
    EXPECT_TRUE(document->towns[0].parts.empty());
    EXPECT_TRUE(document->towns[2].parts.empty());
    EXPECT_TRUE(document->towns[4].parts.empty());

    // Loading puts every layout back beside the live records.
    ClearTowns();
    manager.GetAllSaveFileInfo();
    ASSERT_EQ(manager.LoadFromMc(0), MC_STEP_DONE);
    ASSERT_EQ(manager.error.code, MC_ERROR_NONE);
    EXPECT_EQ(manager.load_program_loop_no, LOOP_DUNGEON);
    EXPECT_EQ(manager.load_dungeon_no, 2);
    EXPECT_EQ(manager.load_floor_id, 5);
    ASSERT_NE(PortFindTownLayout(live->edit_data[1]), nullptr);
    ASSERT_NE(PortFindTownLayout(live->edit_data[3]), nullptr);
    ExpectSameTown(*PortFindTownLayout(live->edit_data[1]), first);
    ExpectSameTown(*PortFindTownLayout(live->edit_data[3]), second);

    // A town autosave and a save from the save screen write the layouts as they stand.
    ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_EDIT));
    ASSERT_EQ(SaveSlotRead(SaveSlotAutosavePath(), *document), SaveSlotState::Ready);
    ExpectSameTown(document->towns[1], first);
    ExpectSameTown(document->towns[3], second);
    SaveSlotNew = true;
    manager.SaveToMc(0);
    ASSERT_EQ(manager.error.code, MC_ERROR_NONE);
    ASSERT_EQ(SaveSlotRead(SaveSlotPath(0), *document), SaveSlotState::Ready);
    ExpectSameTown(document->towns[1], first);
    ExpectSameTown(document->towns[3], second);
}

TEST_F(SaveSlotTest, EssentialsAreOptInAndUseRealPickupAndRecoveryPaths) {
    struct Reset { fs::path root; ~Reset() { balance::Load(root / "defaults"); } } reset{root};
    balance::Load(root);
    int count = 0;
    for (const auto &pkg : balance::Defaults()) {
        if (!pkg.source.starts_with("qol-")) continue;
        EXPECT_FALSE(pkg.enabled);
        EXPECT_EQ(balance::Controls(pkg).size(), 1);
        ++count;
    }
    EXPECT_EQ(count, 12);
    EXPECT_EQ(balance::Get().wrench_speed_percent, 100);
    EXPECT_FALSE(balance::Get().skip_chest_scene);
    EXPECT_FALSE(balance::Get().qol_tracker);
    EXPECT_EQ(balance::Get().qol_magnet, 0);
    EXPECT_FALSE(qol::ToggleMark(10, true));
    CPullItem drop{};
    drop.state = PULL_ITEM_STATE_LAND;
    drop.can_get = true;
    drop.get_delay = 0;
    drop.type = PULL_ITEM_MONEY;
    drop.get_range = 1;
    float player[4] = {75, 0, 0, 1};
    drop.IsGet(player);
    EXPECT_EQ(drop.state, PULL_ITEM_STATE_LAND);

    nlohmann::json enabled;
    for (auto id : {"planner", "repair", "tracker", "inventory", "magnet", "shopping",
                    "photos", "backups", "history", "speed", "wrenches", "chests"})
        enabled["disabled_packages"]["Enhanced"][std::string("qol-") + id] = false;
    enabled["georamod"]["Enhanced"]["qol_backups"] = 2;
    std::ofstream(root / "balance.json") << enabled;
    balance::Load(root);
    auto &rules = balance::Get();
    EXPECT_TRUE(rules.qol_tracker && rules.qol_inventory && rules.qol_history &&
                rules.qol_shopping && rules.qol_planner && rules.qol_photos);
    EXPECT_EQ(rules.qol_magnet, 5);
    EXPECT_EQ(rules.qol_speed, 2);
    EXPECT_EQ(rules.wrench_speed_percent, 125);
    EXPECT_TRUE(rules.skip_chest_scene);
    EXPECT_EQ(rules.qol_repair, 15);
    EXPECT_EQ(rules.qol_backups, 2);
    auto form = std::make_unique<CMenuPosDataForm>();
    form->FormFadeIn(8, 1);
    EXPECT_EQ(form->rgba_add[3], 32);
    form->FormFadeOut(8, 1);
    EXPECT_EQ(form->rgba_add[3], -32);
    form->FormFadeIn(2, 1);
    EXPECT_GT(form->rgba_add[3], 0);
    for (const auto &pkg : balance::Defaults())
        if (pkg.source.starts_with("qol-")) EXPECT_TRUE(pkg.enabled);
    drop.get_delay = 2;
    drop.IsGet(player);
    EXPECT_EQ(drop.state, PULL_ITEM_STATE_LAND);
    drop.get_delay = 0;
    drop.IsGet(player);
    EXPECT_EQ(drop.state, PULL_ITEM_STATE_COLLECT);
    EXPECT_FALSE(drop.can_get);
    EXPECT_TRUE(qol::ToggleMark(10, true));
    EXPECT_TRUE(qol::ToggleMark(10, false));
    EXPECT_TRUE(qol::Locked(10));
    EXPECT_TRUE(qol::Favorite(10));
    EXPECT_TRUE(qol::ToggleMark(10, true));
    EXPECT_FALSE(qol::Locked(10));
    EXPECT_TRUE(qol::Favorite(10));
    qol::PinRecipe(22, 3, {{10, 6}});
    EXPECT_TRUE(qol::Pinned(22, 3));
    qol::PinRecipe(22, 3, {{10, 6}});
    EXPECT_FALSE(qol::Pinned(22, 3));

    live->map_no = 12;
    for (int i = 0; i < 4; ++i) ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_EDIT));
    const auto dir = root / "save-recovery/autosave-history";
    ASSERT_TRUE(fs::is_directory(dir));
    EXPECT_EQ(std::distance(fs::directory_iterator(dir), fs::directory_iterator{}), 2);
    for (auto &entry : fs::directory_iterator(dir)) {
        std::ifstream stream(entry.path(), std::ios::binary);
        std::string bytes{std::istreambuf_iterator<char>(stream), {}};
        EXPECT_EQ(dc2::save::ReadVerifiedCopy(bytes, *document), SaveJsonError::None);
    }
}

TEST_F(SaveSlotTest, AutosaveIsOneFileListedFirstForLoadingOnly) {
    Write(SaveSlotPath(0));
    live->map_no = 12;
    ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_EDIT));
    ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_EDIT));
    EXPECT_TRUE(fs::is_regular_file(SaveSlotAutosavePath()));
    EXPECT_EQ(FlatCount(), 1);

    manager.GetAllSaveFileInfo();
    ASSERT_EQ(SaveSlots.saves.size(), 2);
    EXPECT_TRUE(SaveSlots.saves[0].autosave);
    EXPECT_EQ(SaveSlots.saves[0].info.unique_counter, 3);
    EXPECT_EQ(manager.GetUpdateFile(), 0);
    live->map_no = 0;
    ASSERT_EQ(manager.LoadFromMc(0), MC_STEP_DONE);
    EXPECT_EQ(manager.error.code, MC_ERROR_NONE);
    EXPECT_EQ(live->map_no, 12);
    EXPECT_EQ(manager.load_program_loop_no, LOOP_EDIT);

    // A save made after the autosave is the newest.
    SaveSlotRefresh(manager, false);
    ASSERT_EQ(SaveSlots.saves.size(), 1);
    EXPECT_FALSE(SaveSlots.saves[0].autosave);
    SaveSlotNew = true;
    manager.SaveToMc(1);
    ASSERT_EQ(manager.error.code, MC_ERROR_NONE);
    manager.GetAllSaveFileInfo();
    ASSERT_EQ(SaveSlots.saves.size(), 3);
    EXPECT_EQ(SaveSlots.saves[manager.GetUpdateFile()].number, 1);
}

TEST_F(SaveSlotTest, ManualSaveCannotOverwriteAnAutosaveRow) {
    ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_EDIT));
    const auto original = Bytes(SaveSlotAutosavePath());
    manager.GetAllSaveFileInfo();
    ASSERT_TRUE(SaveSlots.saves[0].autosave);
    manager.SaveToMc(0);
    EXPECT_EQ(manager.error.code, MC_ERROR_FILE);
    EXPECT_EQ(Bytes(SaveSlotAutosavePath()), original);
    EXPECT_EQ(FlatCount(), 0);
}

TEST_F(SaveSlotTest, TownAutosaveKeepsItsSpawnInsideTheSave) {
    live->map_no = 42;
    AutosaveSpawn spawn;
    spawn.map_no = 42;
    spawn.position[0] = 15.5f;
    spawn.camera_ref[2] = -8;
    ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_EDIT, &spawn));
    const auto original = Bytes(SaveSlotAutosavePath());
    const auto text = std::string(original.begin(), original.end());
    EXPECT_NE(text.find("\n  \"schema_version\": 1"), std::string::npos);
    EXPECT_NE(text.find("\"spawn\""), std::string::npos);
    ASSERT_EQ(SaveSlotRead(SaveSlotAutosavePath(), *document), SaveSlotState::Ready);
    ASSERT_TRUE(document->spawn);
    EXPECT_EQ(document->spawn->counter, document->image.unique_counter);
    EXPECT_EQ(document->spawn->map_no, 42);
    EXPECT_FLOAT_EQ(document->spawn->position[0], 15.5f);
    EXPECT_FLOAT_EQ(document->spawn->camera_ref[2], -8);
    EXPECT_FALSE(fs::exists(SaveSlotsRoot() / "autosave.spawn.1.json"));

    // A spot of another map, or with unusable coordinates, is dropped while the save still loads.
    spawn.map_no = 43;
    EXPECT_FALSE(SaveSlotWriteAutosave(LOOP_EDIT, &spawn));
    EXPECT_EQ(Bytes(SaveSlotAutosavePath()), original);
    auto       json = nlohmann::json::parse(text);
    const auto unusable = json;
    for (const auto &change : {nlohmann::json{{"position", {1, 2, 3}}}, nlohmann::json{{"position", {1e100, 0, 0, 0}}},
                               nlohmann::json{{"map_no", "ten"}}}) {
        json = unusable;
        json["pc"]["spawn"].update(change);
        json.erase("checksum");
        WriteText(SaveSlotAutosavePath(), json.dump(2));
        ASSERT_EQ(SaveSlotRead(SaveSlotAutosavePath(), *document), SaveSlotState::Ready) << change.dump();
        EXPECT_FALSE(document->spawn) << change.dump();
    }
}

TEST_F(SaveSlotTest, AutosaveSpawnIsConsumedOnceAfterLoadingTheAutosave) {
    live->map_no = 10;
    AutosaveSpawn first;
    first.map_no = 10;
    first.position[0] = 1;
    ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_EDIT, &first));
    AutosaveSpawn second = first;
    second.position[0] = 2;
    ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_EDIT, &second));
    manager.GetAllSaveFileInfo();
    manager.LoadFromMc(0);
    const auto pending = SaveSlotTakePendingSpawn(10);
    ASSERT_TRUE(pending);
    EXPECT_FLOAT_EQ(pending->position[0], 2);
    EXPECT_EQ(pending->counter, 2);
    EXPECT_FALSE(SaveSlotTakePendingSpawn(10));
    manager.LoadFromMc(0);
    manager.LoadFromMc(99);
    EXPECT_FALSE(SaveSlotTakePendingSpawn(10));
    Write(SaveSlotPath(0));
    manager.GetAllSaveFileInfo();
    manager.LoadFromMc(1);
    EXPECT_FALSE(SaveSlotTakePendingSpawn(10));
    // A dungeon autosave carries no spot.
    SaveSlotRecordFloorEntry();
    ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_DUNGEON, &second));
    ASSERT_EQ(SaveSlotRead(SaveSlotAutosavePath(), *document), SaveSlotState::Ready);
    EXPECT_FALSE(document->spawn);
}

TEST_F(SaveSlotTest, FailedAutosavePayloadCannotApplyOrphanSpawn) {
    fs::create_directory(SaveSlotAutosavePath());
    AutosaveSpawn spawn;
    live->map_no = spawn.map_no = 10;
    EXPECT_FALSE(SaveSlotWriteAutosave(LOOP_EDIT, &spawn));
    EXPECT_TRUE(fs::is_directory(SaveSlotAutosavePath()));
    manager.GetAllSaveFileInfo();
    manager.LoadFromMc(0);
    EXPECT_EQ(manager.error.code, MC_ERROR_LOAD);
    EXPECT_FALSE(SaveSlotTakePendingSpawn(10));
}

TEST_F(SaveSlotTest, PendingSpawnIsDiscardedOnMapMismatchAndNewGame) {
    AutosaveSpawn spawn;
    spawn.counter = 1;
    spawn.map_no = 42;
    SaveSlotSetPendingSpawn(spawn);
    EXPECT_FALSE(SaveSlotTakePendingSpawn(43));
    EXPECT_FALSE(SaveSlotTakePendingSpawn(42));
    SaveSlotSetPendingSpawn(spawn);
    InitSaveData();
    EXPECT_FALSE(SaveSlotTakePendingSpawn(42));
}

TEST_F(SaveSlotTest, CounterExhaustionPreservesExistingSaves) {
    image->unique_counter = std::numeric_limits<u64>::max();
    Write(SaveSlotPath(0));
    const auto original = Bytes(SaveSlotPath(0));
    EXPECT_FALSE(SaveSlotWriteAutosave(LOOP_EDIT));
    manager.GetAllSaveFileInfo();
    manager.SaveToMc(0);
    EXPECT_EQ(manager.error.code, MC_ERROR_FILE);
    EXPECT_EQ(Bytes(SaveSlotPath(0)), original);
    EXPECT_FALSE(fs::exists(SaveSlotAutosavePath()));
}

TEST_F(SaveSlotTest, ArrivalAutosaveWaitsForControlAndEnabledConfigurationThenRunsOnce) {
    const bool old_enabled = PortAutosave;
    const int  old_capture = PortCaptureMode;
    const auto old_mode = DngStatus.mode;
    auto      *old_area = BattleAreaScene;
    const auto old_event = GetMainScene()->event_run;
    const auto old_lock = GamePad__2.key_lock;
    const auto old_config = ConfigGet();
    auto       area = dc2::test::BindGlobalOwner<BattleAreaScene>(std::make_unique<DNG_BATTLE_AREA>());

    struct Restore {
        std::function<void()> action;

        ~Restore() { action(); }
    } restore{[&] {
        PortAutosave = old_enabled;
        PortCaptureMode = old_capture;
        DngStatus.mode = old_mode;
        BattleAreaScene = old_area;
        GetMainScene()->event_run = old_event;
        GamePad__2.key_lock = old_lock;
        const auto bytes = ConfigSerialize(old_config);
        FilesWrite(root.parent_path() / "config.json", bytes.data(), bytes.size(), true);
        ConfigLoad();
        PortAutosaveResetArrival();
    }};

    auto configure = [&](bool enabled) {
        auto config = old_config;
        config.autosave = enabled;
        const auto bytes = ConfigSerialize(config);
        ASSERT_EQ(FilesWrite(root.parent_path() / "config.json", bytes.data(), bytes.size(), true), FilesResult::kWritten);
        ASSERT_TRUE(ConfigLoad());
    };
    PortAutosaveResetArrival();
    PortAutosave = true;
    PortCaptureMode = CAPTURE_OFF;
    GamePad__2.key_lock = 0;
    GetMainScene()->event_run = false;
    live->save_dungeon.stage_id = 2;
    live->save_dungeon.floor_id[2] = 7;
    SaveSlotRecordFloorEntry();
    configure(true);
    for (auto mode : {DNG_STATUS_MENU, DNG_STATUS_EVENT, DNG_STATUS_EVENT_EDIT, DNG_STATUS_EVENT_MENU, DNG_STATUS_EXIT}) {
        DngStatus.mode = mode;
        PortAutosaveStep(LOOP_DUNGEON);
        EXPECT_FALSE(fs::exists(SaveSlotAutosavePath()));
    }
    DngStatus.mode = DNG_STATUS_FIELD;
    for (int flag : {DNG_PAUSE_PLAYER_STEP, DNG_PAUSE_FIELD_STEP}) {
        area->pause_flag = flag;
        PortAutosaveStep(LOOP_DUNGEON);
        EXPECT_FALSE(fs::exists(SaveSlotAutosavePath()));
    }
    area->pause_flag = 0;
    GamePad__2.key_lock = 1;
    PortAutosaveStep(LOOP_DUNGEON);
    GamePad__2.key_lock = 0;
    GetMainScene()->event_run = true;
    PortAutosaveStep(LOOP_DUNGEON);
    GetMainScene()->event_run = false;
    EXPECT_FALSE(fs::exists(SaveSlotAutosavePath()));
    EXPECT_TRUE(SaveSlotHasFloorEntry());
    ASSERT_TRUE(fs::create_directory(SaveSlotAutosavePath()));
    PortAutosaveStep(LOOP_DUNGEON);
    EXPECT_TRUE(SaveSlotHasFloorEntry());
    ASSERT_TRUE(fs::remove(SaveSlotAutosavePath()));
    for (int i = 0; i < 179; ++i) PortAutosaveStep(LOOP_DUNGEON);
    EXPECT_FALSE(fs::exists(SaveSlotAutosavePath()));
    PortAutosaveStep(LOOP_DUNGEON);
    EXPECT_EQ(Counter(SaveSlotAutosavePath()), 1);
    EXPECT_FALSE(SaveSlotHasFloorEntry());
    PortAutosaveStep(LOOP_DUNGEON);
    EXPECT_EQ(Counter(SaveSlotAutosavePath()), 1);
    // With autosave off at a floor's first controllable frame, the floor is passed over: its entry state lacks what
    // the player goes on to do there, so turning autosave on again does not write it.
    const std::vector<std::function<void(bool)>> switches = {
        [&](bool on) { PortCaptureMode = on ? CAPTURE_OFF : CAPTURE_OFF + 1; },
        [&](bool on) { PortAutosave = on; },
        [&](bool on) { configure(on); },
    };
    for (std::size_t i = 0; i < switches.size(); ++i) {
        live->save_dungeon.floor_id[2] = static_cast<s16>(20 + i);
        SaveSlotRecordFloorEntry();
        switches[i](false);
        PortAutosaveStep(LOOP_DUNGEON);
        EXPECT_FALSE(SaveSlotHasFloorEntry()) << i;
        switches[i](true);
        PortAutosaveStep(LOOP_DUNGEON);
        EXPECT_EQ(Counter(SaveSlotAutosavePath()), 1) << i;
    }
    // A floor reached without its load event's entry state is passed over, and stays passed over.
    live->save_dungeon.floor_id[2] = 8;
    PortAutosaveStep(LOOP_DUNGEON);
    EXPECT_EQ(Counter(SaveSlotAutosavePath()), 1);
    live->save_dungeon.floor_id[2] = 9;
    SaveSlotRecordFloorEntry();
    PortAutosaveStep(LOOP_DUNGEON);
    ASSERT_EQ(SaveSlotRead(SaveSlotAutosavePath(), *document), SaveSlotState::Ready);
    EXPECT_EQ(document->image.unique_counter, 2);
    EXPECT_EQ(document->image.floor_id, 9);
    // Entering a loop forgets both the arrival and the entry state.
    PortAutosaveResetArrival();
    PortAutosaveStep(LOOP_DUNGEON);
    EXPECT_EQ(Counter(SaveSlotAutosavePath()), 2);
    PortAutosaveResetArrival();
    SaveSlotRecordFloorEntry();
    PortAutosaveStep(LOOP_DUNGEON);
    EXPECT_EQ(Counter(SaveSlotAutosavePath()), 3);
}

TEST_F(SaveSlotTest, FishlessAutosaveCannotBypassFinnyFrenzyEligibility) {
    Write(SaveSlotAutosavePath());
    manager.GetAllSaveFileInfo();
    MenuRig rig;
    rig.menu.mode = SAVE_MENU_MODE_GYORACE_LOAD;
    rig.Idle();
    rig.Press(PAD_CROSS);
    EXPECT_EQ(rig.menu.phase, SAVE_LIST_PHASE_NOTICE);
    EXPECT_EQ(rig.message.mes_no, 0x13AA);
}

TEST_F(SaveSlotTest, EligibleAutosaveLoadsDirectlyFromFinnyFrenzyMenu) {
    image->fish_num = 1;
    Write(SaveSlotAutosavePath());
    manager.GetAllSaveFileInfo();
    MenuRig rig;
    rig.menu.mode = SAVE_MENU_MODE_GYORACE_LOAD;
    rig.Idle();
    rig.Press(PAD_CROSS);
    EXPECT_EQ(rig.menu.phase, SAVE_LIST_PHASE_LOADING);
}

TEST_F(SaveSlotTest, FailedLoadDoesNotPartiallyReplaceLiveStateOrDeleteFile) {
    Write(SaveSlotPath(0));
    Corrupt(SaveSlotPath(0));
    auto before = Bytes(SaveSlotPath(0));
    live->map_no = 42;
    live->play_time = 777;
    manager.GetAllSaveFileInfo();
    manager.LoadFromMc(0);
    EXPECT_EQ(manager.error.code, MC_ERROR_LOAD);
    EXPECT_EQ(live->map_no, 42);
    EXPECT_EQ(live->play_time, 777);
    EXPECT_EQ(Bytes(SaveSlotPath(0)), before);
}

TEST_F(SaveSlotTest, ConfirmedOverwritePublishesCompleteImageAndKeepsLegacyBackup) {
    Write(Legacy(0, 0));
    auto original = Bytes(Legacy(0, 0));
    manager.GetAllSaveFileInfo();
    live->map_no = 21;
    live->play_time = 9999;
    SetDngTreeFlag(1);
    SaveSlotNew = false; // The menu calls the writer only after its Yes confirmation.
    manager.SaveToMc(0);
    ASSERT_EQ(manager.error.code, MC_ERROR_NONE);
    ASSERT_EQ(SaveSlotRead(SaveSlotPath(0), *document), SaveSlotState::Ready);
    EXPECT_EQ(document->image.save_data.map_no, 21);
    EXPECT_EQ(document->image.save_data.play_time, 9999);
    EXPECT_EQ(document->image.incomplete, 0);
    EXPECT_EQ(document->image.dng_tree_flag, 1);
    EXPECT_EQ(Bytes(Archived(0, 0)), original);
    int files = 0;
    for (const auto &entry : fs::directory_iterator(SaveSlotsRoot())) {
        EXPECT_FALSE(entry.path().string().ends_with(".tmp"));
        ++files;
    }
    EXPECT_EQ(files, 1);
}

TEST_F(SaveSlotTest, FailedPublicationPreservesOccupiedNameAndReportsError) {
    fs::create_directory(SaveSlotPath(0));
    std::ofstream(SaveSlotPath(0) / "keep.txt") << "keep";
    manager.GetAllSaveFileInfo();
    SaveSlotNew = false;
    manager.SaveToMc(0);
    EXPECT_EQ(manager.error.code, MC_ERROR_FILE);
    EXPECT_TRUE(fs::exists(SaveSlotPath(0) / "keep.txt"));
    EXPECT_TRUE(SaveSlotScan().saves.empty());
}

TEST_F(SaveSlotTest, InvalidCatalogRootReportsErrorAndRefusesNewSave) {
    fs::remove(root / "saves");
    std::ofstream(root / "saves") << "occupied";
    manager.GetAllSaveFileInfo();
    EXPECT_TRUE(SaveSlots.read_failed);
    EXPECT_EQ(SaveSlotFirstFree(SaveSlots), -1);
    EXPECT_EQ(SaveSlotRows(SaveSlots, true), 0);
    EXPECT_FALSE(SaveSlotIsNew(SaveSlots, 0, true));
    SaveSlotNew = true;
    manager.SaveToMc(0);
    EXPECT_EQ(manager.error.code, MC_ERROR_FILE);
    EXPECT_TRUE(fs::is_regular_file(root / "saves"));
}

TEST_F(SaveSlotTest, CorruptRowUsesRetailOverwriteConfirmationAndNoNeverWrites) {
    WriteText(SaveSlotPath(0), "corrupt");
    auto before = Bytes(SaveSlotPath(0));
    manager.GetAllSaveFileInfo();
    MenuRig rig;
    rig.Idle();
    rig.Press(PAD_CROSS);
    EXPECT_EQ(rig.menu.phase, SAVE_LIST_PHASE_CONFIRM_SAVE);
    EXPECT_EQ(rig.menu.save_kind, SAVE_FILE_OVERWRITE);
    EXPECT_EQ(rig.message.mes_no, 0xBC4);
    EXPECT_EQ(rig.message.GetMsgCursor(), 1);
    rig.Idle();
    rig.Press(PAD_CROSS);
    EXPECT_EQ(rig.menu.phase, SAVE_LIST_PHASE_SELECT);
    EXPECT_EQ(manager.GetFuncNo(), MC_FUNC_IDLE);
    EXPECT_EQ(Bytes(SaveSlotPath(0)), before);
}

TEST_F(SaveSlotTest, DirectCampaignRoundTripPreservesProgressAndOriginalBackup) {
    struct RestoreRules {
        fs::path dir;
        ~RestoreRules() { balance::Load(dir); }
    } restore{root / "defaults"};
    manager.save_buffer = nullptr;
    const auto path = SaveSlotPath(0);
    auto old = nlohmann::json::parse(SaveJsonWrite(Document()));
    old.erase("checksum");
    old["pc"].erase("progression");
    WriteText(path, old.dump());
    const auto original = Bytes(path);
    SaveSlots = SaveSlotScan();
    campaign::Destination dest{};
    int row = 0;
    ASSERT_TRUE(campaign::Load(row, dest));
    live->map_no = 44;
    ASSERT_TRUE(campaign::Save(row, false, LOOP_EDIT));
    const auto backup = root / "before-progress-v1" / path.filename();
    EXPECT_EQ(Bytes(backup), original);
    ASSERT_EQ(SaveSlotRead(path, *document), SaveSlotState::Ready);
    document->progress = R"({"goal":27})";
    ASSERT_EQ(SaveSlotWrite(path, *document, true), FilesResult::kWritten);
    for (auto name : {"Original", "Custom", "Hardcore", "Enhanced"}) {
        WriteText(root / "balance.json", nlohmann::json{{"preset", name}, {"custom", {{"abs_growth_percent", 10}}}}.dump());
        balance::Load(root);
        ASSERT_EQ(balance::Get().preset, name);
        if (balance::Get().preset == "Custom") EXPECT_EQ(balance::Get().abs_growth_percent, 10);
        campaign::ResetProgress();
        SaveSlots = SaveSlotScan();
        ASSERT_TRUE(campaign::Load(row, dest));
        EXPECT_EQ(dest.map, 44);
        ASSERT_TRUE(campaign::Save(row, false, LOOP_EDIT));
        ASSERT_EQ(SaveSlotRead(path, *document), SaveSlotState::Ready);
        EXPECT_EQ(document->progress, R"({"goal":27})");
    }
    EXPECT_EQ(Bytes(backup), original);
    ASSERT_EQ(SaveSlotRead(backup, *document), SaveSlotState::Ready);
    EXPECT_EQ(document->image.map_no, 10);
    EXPECT_EQ(document->progress, "{}");
    fs::copy_file(backup, path, fs::copy_options::overwrite_existing);
    campaign::ResetProgress();
    SaveSlots = SaveSlotScan();
    ASSERT_TRUE(campaign::Load(row, dest));
    EXPECT_EQ(dest.map, 10);
    EXPECT_EQ(Bytes(path), original);
    ASSERT_TRUE(campaign::Save(row, false, LOOP_EDIT));
    ASSERT_EQ(SaveSlotRead(path, *document), SaveSlotState::Ready);
    EXPECT_EQ(document->progress, "{}");
    EXPECT_EQ(Bytes(backup), original);
}

TEST_F(SaveSlotTest, FutureProgressAndBlockedBackupPreventReplacement) {
    const auto path = SaveSlotPath(0);
    auto json = nlohmann::json::parse(SaveJsonWrite(Document()));
    json.erase("checksum");
    json["pc"]["progression"]["version"] = 999;
    WriteText(path, json.dump());
    const auto original = Bytes(path);
    EXPECT_EQ(SaveSlotRead(path, *document), SaveSlotState::WrongVersion);
    EXPECT_EQ(SaveSlotWrite(path, Document(), true), FilesResult::kFailed);
    EXPECT_EQ(Bytes(path), original);
    WriteText(path, SaveJsonWrite(Document()));
    const auto valid = Bytes(path);
    WriteText(root / "before-progress-v1", "blocked");
    EXPECT_EQ(SaveSlotWrite(path, Document(), true), FilesResult::kFailed);
    EXPECT_EQ(Bytes(path), valid);
}

TEST_F(SaveSlotTest, StatisticsAreOptInAndOutsideCampaignFiles) {
    dc2::events::Publish({.kind = dc2::events::Kind::Fp, .amount = 6});
    EXPECT_FALSE(fs::exists(root / "gameplay-stats"));
    ASSERT_TRUE(gameplay_stats::Begin(root));
    dc2::events::Publish({.kind = dc2::events::Kind::FloorEnter, .companion = 9, .stage = 1, .floor = 4});
    dc2::events::Publish({.kind = dc2::events::Kind::WeaponAbs, .amount = 42, .item = 6});
    dc2::events::Publish({.kind = dc2::events::Kind::FloorExit});
    dc2::events::Publish({.kind = dc2::events::Kind::FloorExit});
    gameplay_stats::End();
    const auto file = fs::directory_iterator(root / "gameplay-stats")->path();
    std::ifstream input(file);
    std::string log((std::istreambuf_iterator<char>(input)), {});
    EXPECT_NE(log.find(",1,4,weapon_abs,42,6,"), std::string::npos);
    EXPECT_NE(log.find(",1,4,floor_exit,"), std::string::npos);
    EXPECT_EQ(log.find(",floor_exit,"), log.rfind(",floor_exit,"));
    EXPECT_EQ(log.find(",weapon_abs,"), log.rfind(",weapon_abs,"));
    EXPECT_TRUE(SaveSlotScan().saves.empty());
}

TEST_F(SaveSlotTest, OverwriteRequiresYesAndRetainsConfirmationInputDelay) {
    Write(SaveSlotPath(0));
    manager.GetAllSaveFileInfo();
    MenuRig rig;
    rig.Idle();
    rig.Press(PAD_CROSS);
    rig.Idle();
    rig.Press(PAD_LEFT | PAD_CROSS);
    EXPECT_EQ(rig.menu.phase, SAVE_LIST_PHASE_CONFIRM_SAVE);
    EXPECT_EQ(rig.message.GetMsgCursor(), 0);
    EXPECT_EQ(manager.GetFuncNo(), MC_FUNC_IDLE);
    rig.Idle();
    rig.Press(PAD_CROSS);
    EXPECT_EQ(rig.menu.phase, SAVE_LIST_PHASE_SAVING);
    EXPECT_EQ(manager.GetFuncNo(), MC_FUNC_IDLE);
    EXPECT_FALSE(SaveSlotNew);
}

TEST_F(SaveSlotTest, MenuScrollsPastThirteenAndClampsItsVisibleWindow) {
    for (int i = 0; i < 31; ++i) {
        Write(SaveSlotPath(i));
    }
    manager.GetAllSaveFileInfo();
    MenuRig rig;
    rig.menu.select = 12;
    rig.menu.top = 10;
    rig.Idle();
    rig.Press(PAD_DOWN);
    EXPECT_EQ(rig.menu.select, 13);
    EXPECT_EQ(rig.menu.top, 11);
    rig.menu.select = 31;
    rig.menu.top = 31;
    rig.Press(PAD_DOWN);
    EXPECT_EQ(rig.menu.select, 31);
    EXPECT_EQ(rig.menu.top, 29);
    EXPECT_TRUE(SaveSlotIsNew(SaveSlots, rig.menu.select, true));
}

TEST_F(SaveSlotTest, DeletedImportsStayDeletedAcrossLaterScans) {
    Write(Legacy(0, 0));
    image->unique_counter = 2;
    Write(Legacy(1, 0));
    ASSERT_EQ(SaveSlotScan().saves.size(), 2);
    fs::remove(SaveSlotPath(0));
    fs::remove(SaveSlotPath(0, true));
    SaveSlots = {};
    EXPECT_TRUE(SaveSlotScan().saves.empty());
    EXPECT_TRUE(fs::exists(Archived(0, 0)));
    EXPECT_TRUE(fs::exists(Archived(1, 0)));
}

TEST_F(SaveSlotTest, IdenticalFlatSaveRetiresItsLegacyCopyBeforeManualDeletion) {
    Write(Legacy(0, 3));
    Write(SaveSlotPath(3));
    ASSERT_EQ(SaveSlotScan().saves.size(), 1);
    fs::remove(SaveSlotPath(3));
    EXPECT_TRUE(SaveSlotScan().saves.empty());
}

TEST_F(SaveSlotTest, ListingDefersChecksumValidationUntilLoad) {
    Write(SaveSlotPath(0));
    Corrupt(SaveSlotPath(0));
    auto list = SaveSlotScan();
    ASSERT_EQ(list.saves.size(), 1);
    EXPECT_EQ(list.saves[0].state, SaveSlotState::Ready);
    EXPECT_EQ(list.saves[0].info.play_time, 123456);
    EXPECT_EQ(SaveSlotRead(SaveSlotPath(0), *document), SaveSlotState::BadChecksum);
}

TEST_F(SaveSlotTest, HeaderCacheUsesSizeAndTimeWhileLoadAlwaysRevalidates) {
    Write(SaveSlotPath(0));
    ASSERT_EQ(SaveSlotScan().saves.size(), 1);
    const auto  stamp = fs::last_write_time(SaveSlotPath(0));
    auto        bytes = Bytes(SaveSlotPath(0));
    std::string text(bytes.begin(), bytes.end());
    const auto  at = text.find("\"schema_version\": 1");
    ASSERT_NE(at, std::string::npos);
    text[at + std::strlen("\"schema_version\": ")] = '9';
    WriteText(SaveSlotPath(0), text);
    fs::last_write_time(SaveSlotPath(0), stamp);
    auto cached = SaveSlotScan();
    ASSERT_EQ(cached.saves.size(), 1);
    EXPECT_EQ(cached.saves[0].state, SaveSlotState::Ready);
    EXPECT_EQ(SaveSlotRead(SaveSlotPath(0), *document), SaveSlotState::WrongVersion);
    fs::last_write_time(SaveSlotPath(0), stamp + std::chrono::seconds(2));
    EXPECT_EQ(SaveSlotScan().saves[0].state, SaveSlotState::WrongVersion);
    WriteText(SaveSlotPath(0), "not a save");
    EXPECT_EQ(SaveSlotScan().saves[0].state, SaveSlotState::Invalid);
}

TEST_F(SaveSlotTest, UnreadableUnrelatedEntriesAreSkipped) {
    Write(SaveSlotPath(0));
    fs::create_directory(SaveSlotPath(1));
    auto list = SaveSlotScan();
    ASSERT_EQ(list.saves.size(), 1);
    EXPECT_FALSE(list.read_failed);
    EXPECT_EQ(list.saves[0].number, 0);
}

TEST_F(SaveSlotTest, DurableSaveRemainsSuccessfulWhenPostWriteScanFails) {
    Write(SaveSlotPath(0));
    manager.GetAllSaveFileInfo();
    // The catalog was readable at selection; an unrelated legacy-card root
    // becomes unreadable before the confirmed overwrite is published.
    ASSERT_TRUE(fs::remove_all(root / "mc1"));
    std::ofstream(root / "mc1") << "occupied";
    live->map_no = 21;
    SaveSlotNew = false;
    ASSERT_EQ(manager.SaveToMc(0), MC_STEP_DONE);
    EXPECT_EQ(manager.error.code, MC_ERROR_NONE);
    EXPECT_EQ(manager.total_transferred, sizeof(SAVEDATA_FORMAT));
    EXPECT_TRUE(SaveSlots.read_failed);
    ASSERT_EQ(SaveSlotRead(SaveSlotPath(0), *document), SaveSlotState::Ready);
    EXPECT_EQ(document->image.save_data.map_no, 21);
}

TEST_F(SaveSlotTest, VersionTwoLoadsAndUsesRetailInventionConversion) {
    std::strcpy(image->version, "dc2Ver2");

    // Retail's old INVENT_CREATED_ITEM record is twelve bytes; conversion
    // copies the first two shorts of each of its 128 entries to four-byte cards.
    struct OldCard {
        short          item_id;
        unsigned short flags;
        unsigned char  unused[8];
    };

    static_assert(sizeof(OldCard) == 12);
    auto *source = image->save_data.GetUserDataManager()->GetInventUserData();
    for (int i = 0; i < 128; ++i) {
        const OldCard card{.item_id = static_cast<short>(i + 1), .flags = static_cast<unsigned short>(i + 100), .unused = {}};
        auto         *bytes = reinterpret_cast<char *>(source) + offsetof(CInventUserData, created_item);
        std::memcpy(bytes + i * sizeof(OldCard), &card, sizeof(card));
    }
    image->check_digit = image->check_digit_half = 999999; // Retail does not check Ver2 digits.
    Write(Legacy(0, 7));
    manager.GetAllSaveFileInfo();
    ASSERT_EQ(SaveSlots.saves.size(), 1);
    EXPECT_EQ(SaveSlots.saves[0].state, SaveSlotState::Ready);
    ASSERT_EQ(manager.LoadFromMc(0), MC_STEP_DONE);
    ASSERT_EQ(manager.error.code, MC_ERROR_NONE);
    auto *converted = live->GetUserDataManager()->GetInventUserData();
    for (int i = 0; i < 128; ++i) {
        EXPECT_EQ(converted->created_item[i].item_id, i + 1);
        EXPECT_EQ(converted->created_item[i].unk_2, i + 100);
    }
    EXPECT_EQ(live->map_no, 10);
}

TEST_F(SaveSlotTest, NewSaveAndFinnyPromptsUseRetailMessagesInEveryPalLanguage) {
    const char *data = std::getenv("DC2_DATA");
    if (!data) {
        GTEST_SKIP() << "DC2_DATA supplies the retail font table";
    }
    PathsSetDataRoot(data);
    DataReadIndex(data);
    ASSERT_EQ(LoadFontTblBin(), 1);
    image->fish_num = 5;
    Write(SaveSlotPath(7));
    manager.GetAllSaveFileInfo();
    for (int language = LANG_ENGLISH; language <= LANG_SPANISH; ++language) {
        {
            MenuRig rig;
            LanguageCode = language;
            rig.menu.select = 1;
            rig.Idle();
            rig.Press(PAD_CROSS);
            EXPECT_EQ(rig.menu.phase, SAVE_LIST_PHASE_CONFIRM_SAVE);
            EXPECT_EQ(rig.message.mes_no, 0xBC3);
            EXPECT_GT(rig.message.values[0], 0);
            EXPECT_EQ(rig.message.GetMsgCursor(), 1);
        }
        {
            MenuRig rig;
            LanguageCode = language;
            rig.menu.mode = SAVE_MENU_MODE_GYORACE_LOAD;
            rig.Idle();
            rig.Press(PAD_CROSS);
            EXPECT_EQ(rig.message.mes_no, 0x13A9);
            EXPECT_EQ(rig.message.values[0], 8);
            EXPECT_EQ(rig.message.values[1], 5);
        }
    }
}

TEST_F(SaveSlotTest, NoFishAndOperationFailuresUseRetailNotices) {
    const char *data = std::getenv("DC2_DATA");
    if (!data) {
        GTEST_SKIP() << "DC2_DATA supplies the retail font table";
    }
    PathsSetDataRoot(data);
    DataReadIndex(data);
    ASSERT_EQ(LoadFontTblBin(), 1);
    Write(SaveSlotPath(7));
    manager.GetAllSaveFileInfo();
    {
        MenuRig rig;
        rig.menu.mode = SAVE_MENU_MODE_GYORACE_LOAD;
        rig.Idle();
        rig.Press(PAD_CROSS);
        EXPECT_EQ(rig.menu.phase, SAVE_LIST_PHASE_NOTICE);
        EXPECT_EQ(rig.message.mes_no, 0x13AA);
        EXPECT_EQ(rig.message.values[0], 8);
    }
    for (bool writing : {true, false}) {
        MenuRig rig;
        rig.Idle();
        rig.menu.phase = writing ? SAVE_LIST_PHASE_SAVING : SAVE_LIST_PHASE_LOADING;
        manager.save_buffer = nullptr;
        rig.menu.select = 99;
        rig.menu.save_kind = SAVE_FILE_OVERWRITE;
        rig.menu.KeyStep();
        EXPECT_EQ(rig.menu.phase, SAVE_LIST_PHASE_NOTICE);
        EXPECT_EQ(rig.message.mes_no, writing ? 0xBC1 : 0xBC6);
    }
}

TEST_F(SaveSlotTest, FlatLegacyImagesConvertOnceAndMoveToTheArchive) {
    image->unique_counter = 5;
    Write(Raw(3));
    image->unique_counter = 6;
    Write(Raw(4, true));
    const auto original = Bytes(Raw(3));
    image->unique_counter = 7;
    Write(Raw(9));
    Write(SaveSlotPath(9)); // Already converted: the legacy image only moves.
    auto list = SaveSlotScan();
    ASSERT_EQ(list.saves.size(), 3);
    EXPECT_EQ(Counter(SaveSlotPath(3)), 5);
    EXPECT_EQ(Counter(SaveSlotPath(4, true)), 6);
    EXPECT_EQ(Bytes(root / "imported" / "flat" / Raw(3).filename()), original);
    EXPECT_TRUE(fs::exists(root / "imported" / "flat" / Raw(4, true).filename()));
    EXPECT_TRUE(fs::exists(root / "imported" / "flat" / Raw(9).filename()));
    EXPECT_FALSE(fs::exists(Raw(3)));
    EXPECT_FALSE(fs::exists(Raw(9)));
    EXPECT_EQ(SaveSlotScan().saves.size(), 3);
    EXPECT_EQ(FlatCount(), 3);

    // The legacy autosave becomes the JSON autosave.
    image->unique_counter = 8;
    Write(SaveSlotsRoot() / "autosave");
    list = SaveSlotScan();
    ASSERT_EQ(list.saves.size(), 4);
    EXPECT_TRUE(list.saves[0].autosave);
    EXPECT_EQ(list.saves[0].path, SaveSlotAutosavePath());
    EXPECT_EQ(Counter(SaveSlotAutosavePath()), 8);
    EXPECT_TRUE(fs::exists(root / "imported" / "flat" / "autosave"));
}

TEST_F(SaveSlotTest, CollisionAllocationReservesUnreadableNamesOnBothCards) {
    Write(SaveSlotPath(0));
    image->unique_counter = 2;
    Write(Legacy(0, 0));
    const auto original = Bytes(Legacy(0, 0));
    fs::create_directories(Legacy(0, 1).parent_path());
    fs::create_directories(Legacy(1, 2).parent_path());
    auto list = SaveSlotScan();
    ASSERT_EQ(list.saves.size(), 2);
    EXPECT_EQ(Counter(SaveSlotPath(3)), 2);
    EXPECT_EQ(Bytes(Archived(0, 0)), original);
    EXPECT_EQ(SaveSlotFirstFree(list), 4);
    EXPECT_TRUE(fs::exists(Legacy(0, 1).parent_path()));
    EXPECT_TRUE(fs::exists(Legacy(1, 2).parent_path()));
}

TEST_F(SaveSlotTest, PublishedSaveInvalidatesHeaderEvenWithUnchangedTimestamp) {
    Write(SaveSlotPath(0));
    ASSERT_EQ(SaveSlotScan().saves[0].info.unique_counter, 1);
    const auto stamp = fs::last_write_time(SaveSlotPath(0));
    image->unique_counter = 99;
    image->save_data.play_time = 900;
    ASSERT_EQ(SaveSlotWrite(SaveSlotPath(0), Document(), true), FilesResult::kWritten);
    fs::last_write_time(SaveSlotPath(0), stamp);
    manager.GetAllSaveFileInfo();
    ASSERT_EQ(SaveSlots.saves.size(), 1);
    EXPECT_EQ(SaveSlots.saves[0].info.unique_counter, 99);
    EXPECT_EQ(SaveSlots.saves[0].info.play_time, 900);
    SaveSlotNew = false;
    live->play_time = 1000;
    ASSERT_EQ(manager.SaveToMc(0), MC_STEP_DONE);
    EXPECT_EQ(manager.error.code, MC_ERROR_NONE);
    EXPECT_EQ(SaveSlots.saves[0].info.unique_counter, 100);
    EXPECT_EQ(SaveSlots.saves[0].info.play_time, 1000);
}

TEST_F(SaveSlotTest, HomeCombinesOnlyReadyCampaignsAndCompleteExtras) {
    SaveSlotList list;
    for (int i = 0; i < 4; ++i) {
        auto &slot = list.saves.emplace_back();
        slot.state = i == 3 ? SaveSlotState::Invalid : SaveSlotState::Ready;
        slot.info.state = i != 2;
        slot.info.omake_flag = i == 0 ? OMAKE_ENABLE_GYORACE : i == 1 ? OMAKE_ENABLE_COSTUME : 0xff;
        slot.info.costume_bit = 1 << i;
    }
    u_long costumes = 0;
    EXPECT_EQ(list.TitleUnlocks(&costumes), OMAKE_ENABLE_GYORACE | OMAKE_ENABLE_COSTUME);
    EXPECT_EQ(costumes, 3);
    auto write_extra = [&](int port, int bits, bool incomplete, size_t bytes = sizeof(CSubGameData)) {
        const auto folder = root / ("mc" + std::to_string(port)) / "BESCES-51190dc2omake";
        fs::create_directories(folder);
        CSubGameData data;
        data.play_enable = bits;
        data.incomplete = incomplete;
        std::ofstream(folder / "BESCES-51190dc2omake", std::ios::binary).write(reinterpret_cast<const char *>(&data), bytes);
    };
    write_extra(0, 1, true);
    write_extra(1, 2, false, 256);
    EXPECT_EQ(SubGameUnlocks(), 0);
    write_extra(0, 1, false);
    EXPECT_EQ(SubGameUnlocks(), OMAKE_ENABLE_DUNGEON);
    write_extra(1, 2, false);
    EXPECT_EQ(SubGameUnlocks(), OMAKE_ENABLE_DUNGEON | OMAKE_ENABLE_GYORACE);
}

TEST_F(SaveSlotTest, VersionTwoMetadataDoesNotUnlockOrSelectNewestBeforeConversion) {
    Write(SaveSlotPath(0));
    std::strcpy(image->version, "dc2Ver2");
    image->unique_counter = 9999;
    image->omake_flag = 0xff;
    image->costume_bit = 0xffff;
    image->debug_code = 42;
    Write(Raw(1));
    manager.GetAllSaveFileInfo();
    ASSERT_EQ(SaveSlots.saves.size(), 2);
    EXPECT_EQ(SaveSlots.saves[1].state, SaveSlotState::Ready);
    EXPECT_EQ(SaveSlots.saves[1].path, SaveSlotPath(1));
    EXPECT_EQ(SaveSlots.saves[1].info.unique_counter, 0);
    u_long costumes = 0;
    EXPECT_EQ(manager.CheckOmake(&costumes), 0);
    EXPECT_EQ(costumes, 0);
    EXPECT_EQ(manager.CheckDebugCode(), 0);
    EXPECT_EQ(manager.GetUpdateFile(), 0);
    EXPECT_EQ(manager.CheckMaxUniqueCounter(), 1);
    EXPECT_EQ(manager.LoadFromMc(1), MC_STEP_DONE);
    EXPECT_EQ(manager.error.code, MC_ERROR_NONE);
}

TEST_F(SaveSlotTest, FirstFreeIsACatalogSnapshotRefreshedByScans) {
    auto list = SaveSlotScan();
    EXPECT_EQ(SaveSlotFirstFree(list), 0);
    Write(SaveSlotPath(0));
    EXPECT_EQ(SaveSlotFirstFree(list), 0);
    list = SaveSlotScan();
    EXPECT_EQ(SaveSlotFirstFree(list), 1);
    fs::remove(SaveSlotPath(0));
    EXPECT_EQ(SaveSlotFirstFree(list), 1);
    EXPECT_EQ(SaveSlotFirstFree(SaveSlotScan()), 0);
}

TEST_F(SaveSlotTest, LocalizedSavePromptsUseNativeDocumentSize) {
    const char *data = std::getenv("DC2_DATA");
    if (!data) {
        GTEST_SKIP() << "DC2_DATA supplies localized menu folders and the font table";
    }
    PathsSetDataRoot(data);
    DataReadIndex(data);
    image->fish_num = 5;
    Write(SaveSlotPath(7));
    manager.GetAllSaveFileInfo();
    for (int language : {LANG_ENGLISH, LANG_SPANISH}) {
        LanguageCode = language;
        ASSERT_EQ(LoadFontTblBin(), 1);
        auto message_data = SaveMessages(language);
        ASSERT_FALSE(message_data.empty());
        const auto messages = dc2::text::MessageTable::Parse(std::as_bytes(std::span(message_data)));
        ASSERT_TRUE(messages);
        for (bool finny : {false, true}) {
            MenuRig rig;
            LanguageCode = language;
            rig.message.SetMessData(messages, messages);
            rig.menu.mode = finny ? SAVE_MENU_MODE_GYORACE_LOAD : SAVE_MENU_MODE_SAVE;
            rig.menu.select = finny ? 0 : 1;
            rig.Idle();
            rig.Press(PAD_CROSS);
            rig.message.StepMsg();
            const auto  text = MessageText(rig.message);
            std::string expected;
            const auto size = std::to_string(campaign::SizeKiB(NowProgramLoopNo));
            if (language == LANG_ENGLISH) {
                expected = finny ? "File 8 has data for 5 fish.\nLoad fish data from file 8?"
                                 : "At least " + size + "KB is necessary\nfor a new file.\nOK to save?";
            } else {
                expected = finny ? "El archivo 8 tiene datos de 5 peces.\nCargar los datos de peces del archivo 8?"
                                 : "Necesitas al menos " + size + " KB \npara guardar datos.\nGuardar?";
            }
            EXPECT_EQ(text, expected);
        }
    }
}

TEST_F(SaveSlotTest, ExistingMarkersAreIgnoredAndLeftUntouched) {
    std::vector<std::vector<char>> originals;
    for (int card : {0, 1}) {
        Write(Legacy(card, 0));
        originals.push_back(Bytes(Legacy(card, 0)));
        const auto marker = root / ".save-imports" / Legacy(card, 0).filename();
        fs::create_directories(marker.parent_path());
        std::ofstream(marker) << "imported\n";
    }
    const auto marker0 = Bytes(root / ".save-imports" / Legacy(0, 0).filename());
    ASSERT_EQ(SaveSlotScan().saves.size(), 1); // The same save on both cards shares one converted copy.
    EXPECT_EQ(Counter(SaveSlotPath(0)), 1);
    EXPECT_EQ(Bytes(Archived(0, 0)), originals[0]);
    EXPECT_EQ(Bytes(Archived(1, 0)), originals[1]);
    EXPECT_EQ(Bytes(root / ".save-imports" / Legacy(0, 0).filename()), marker0);
}

TEST_F(SaveSlotTest, IdenticalPayloadAtAnotherNumberOrCardNeedsNoNewCopy) {
    Write(SaveSlotPath(7, true));
    const auto converted = Bytes(SaveSlotPath(7, true));
    Write(Legacy(0, 0));
    const auto original = Bytes(Legacy(0, 0));
    Write(Legacy(1, 3));
    auto list = SaveSlotScan();
    ASSERT_EQ(list.saves.size(), 1);
    EXPECT_EQ(list.saves[0].path, SaveSlotPath(7, true));
    EXPECT_EQ(Bytes(SaveSlotPath(7, true)), converted);
    EXPECT_EQ(Bytes(Archived(0, 0)), original);
    EXPECT_EQ(Bytes(Archived(1, 3)), original);
    EXPECT_FALSE(fs::exists(SaveSlotPath(0)));
    EXPECT_FALSE(fs::exists(SaveSlotPath(3, true)));
}

TEST_F(SaveSlotTest, OccupiedArchiveNamesAreNeverReplaced) {
    Write(Archived(0, 0));
    const auto previous = Bytes(Archived(0, 0));
    image->unique_counter = 42;
    Write(Legacy(0, 0));
    const auto original = Bytes(Legacy(0, 0));
    ASSERT_EQ(SaveSlotScan().saves.size(), 1);
    const auto alternate = Archived(0, 0).parent_path().string() + ".1";
    EXPECT_EQ(Bytes(Archived(0, 0)), previous);
    EXPECT_EQ(Bytes(fs::path(alternate) / Legacy(0, 0).filename()), original);
    EXPECT_EQ(Counter(SaveSlotPath(0)), 42);
    EXPECT_FALSE(fs::exists(Legacy(0, 0).parent_path()));
}

TEST_F(SaveSlotTest, UnwritableFlatDirectoryKeepsOnlyTheOriginalReadableRow) {
    Write(Legacy(0, 3));
    const auto original = Bytes(Legacy(0, 3));
    fs::remove(root / "saves");
    std::ofstream(root / "saves") << "blocked";
    auto list = SaveSlotScan();
    ASSERT_EQ(list.saves.size(), 1);
    EXPECT_EQ(list.saves[0].path, Legacy(0, 3));
    EXPECT_TRUE(list.read_failed);
    EXPECT_EQ(SaveSlotWrite(list.saves[0], Document()), FilesResult::kFailed);
    EXPECT_EQ(Bytes(Legacy(0, 3)), original);
    EXPECT_FALSE(fs::exists(root / "imported"));
    fs::remove(root / "saves");
    fs::create_directory(root / "saves");
    SaveSlots = {};
    ASSERT_EQ(SaveSlotScan().saves.size(), 1);
    EXPECT_EQ(Bytes(Archived(0, 3)), original);
}

TEST_P(SaveSlotImportTest, ArchiveMoveFailureRescansConvergeWithoutExtraCopies) {
    const auto [card, collision] = GetParam();
    fs::remove_all(root);
    fs::create_directories(root / "saves");
    image->unique_counter = 1;
    if (collision) {
        Write(SaveSlotPath(0, card != 0));
    }
    image->unique_counter = 42;
    Write(Legacy(card, 0));
    const auto original = Bytes(Legacy(card, 0));
    int        publications = 0;
    SaveSlotSetImportHook([&](auto stage, const auto &, const auto &) {
        publications += stage == SaveSlotImportStage::Published;
        return stage != SaveSlotImportStage::BeforeArchive;
    });
    const auto flat = SaveSlotPath(collision ? 1 : 0, card != 0);
    for (int scan = 0; scan < 3; ++scan) {
        SaveSlots = {};
        SaveSlotSetPendingSpawn(std::nullopt); // No retained import association or menu state.
        manager.InitForMC();
        auto list = SaveSlotScan();
        ASSERT_EQ(list.saves.size(), collision ? 3 : 2);
        EXPECT_EQ(Counter(flat), 42);
        EXPECT_EQ(Bytes(Legacy(card, 0)), original);
        EXPECT_EQ(list.saves.back().path, Legacy(card, 0));
        EXPECT_EQ(SaveSlotRead(list.saves.back().path, *document), SaveSlotState::Ready);
    }
    EXPECT_EQ(publications, 1);
    SaveSlotSetImportHook({});
    SaveSlots = {};
    ASSERT_EQ(SaveSlotScan().saves.size(), collision ? 2 : 1);
    EXPECT_EQ(Bytes(Archived(card, 0)), original);
    EXPECT_FALSE(fs::exists(Legacy(card, 0).parent_path()));
    fs::remove(flat); // User deletion cannot re-import an archived entry.
    EXPECT_EQ(SaveSlotScan().saves.size(), collision ? 1 : 0);
}

TEST_F(SaveSlotTest, ConcurrentDistinctFileWritesPreserveEveryPayloadAndUnrelatedFile) {
    constexpr std::size_t writer_count = 8;
    constexpr std::size_t writes_per_thread = 8;
    const auto            directory = root / "concurrent-files";
    fs::create_directories(directory);
    const auto sentinel = directory / "unrelated.tmp";
    WriteText(sentinel, "preserve unrelated file");
    std::vector<FilesResult>  results(writer_count * writes_per_thread, FilesResult::kFailed);
    std::barrier              start{static_cast<std::ptrdiff_t>(writer_count)};
    std::vector<std::jthread> writers;
    writers.reserve(writer_count);
    for (std::size_t writer = 0; writer < writer_count; ++writer) {
        writers.emplace_back([&, writer] {
            start.arrive_and_wait();
            for (std::size_t index = 0; index < writes_per_thread; ++index) {
                const auto id = writer * writes_per_thread + index;
                const auto payload = "payload-" + std::to_string(id);
                results[id] = FilesWrite(directory / (std::to_string(id) + ".bin"), payload.data(), payload.size(), false);
            }
        });
    }
    writers.clear();
    for (std::size_t id = 0; id < results.size(); ++id) {
        SCOPED_TRACE(id);
        ASSERT_EQ(results[id], FilesResult::kWritten);
        const auto expected = "payload-" + std::to_string(id);
        EXPECT_EQ(Bytes(directory / (std::to_string(id) + ".bin")), (std::vector<char>{expected.begin(), expected.end()}));
    }
    const std::string expected_sentinel = "preserve unrelated file";
    EXPECT_EQ(Bytes(sentinel), (std::vector<char>{expected_sentinel.begin(), expected_sentinel.end()}));
    EXPECT_EQ(static_cast<std::size_t>(std::distance(fs::directory_iterator{directory}, fs::directory_iterator{})),
              results.size() + 1);
}

TEST_F(SaveSlotTest, PublishedCopySurvivesReportedSyncFailureAndRecovery) {
    Write(Legacy(0, 0));
    const auto original = Bytes(Legacy(0, 0));
    SaveSlotSetImportHook([](auto stage, const auto &, const auto &) {
        return stage != SaveSlotImportStage::Published;
    });
    auto list = SaveSlotScan();
    ASSERT_EQ(list.saves.size(), 2);
    EXPECT_EQ(Counter(SaveSlotPath(0)), 1);
    EXPECT_EQ(Bytes(Legacy(0, 0)), original);
    EXPECT_FALSE(fs::exists(root / "imported"));
    SaveSlotSetImportHook({});
    SaveSlots = {};
    ASSERT_EQ(SaveSlotScan().saves.size(), 1);
    EXPECT_EQ(Bytes(Archived(0, 0)), original);
    EXPECT_FALSE(fs::exists(SaveSlotPath(1)));
}

TEST_F(SaveSlotTest, CompetitorReplacingPublishedCopyCannotLoseOriginal) {
    Write(Legacy(1, 0));
    const auto original = Bytes(Legacy(1, 0));
    image->unique_counter = 99;
    fs::path          flat;
    std::vector<char> competing;
    SaveSlotSetImportHook([&](auto stage, const auto &, const auto &to) {
        if (stage == SaveSlotImportStage::Published) {
            flat = to;
        } else if (stage == SaveSlotImportStage::BeforeArchive) {
            const auto text = SaveJsonWrite(Document());
            EXPECT_EQ(FilesWrite(flat, text.data(), text.size(), true), FilesResult::kWritten);
            competing = Bytes(flat);
        }
        return true;
    });
    auto list = SaveSlotScan();
    ASSERT_EQ(list.saves.size(), 1);
    EXPECT_EQ(Bytes(flat), competing);
    EXPECT_EQ(Counter(flat), 99);
    EXPECT_EQ(Bytes(Archived(1, 0)), original);
    SaveSlotSetImportHook({});
    EXPECT_EQ(SaveSlotScan().saves.size(), 1);
}

TEST_F(SaveSlotTest, ArchivePublicationRemainsConsistentAfterReportedSyncFailure) {
    Write(Legacy(0, 3));
    const auto original = Bytes(Legacy(0, 3));
    SaveSlotSetImportHook([](auto stage, const auto &, const auto &) {
        return stage != SaveSlotImportStage::Archived;
    });
    auto list = SaveSlotScan();
    ASSERT_EQ(list.saves.size(), 1);
    EXPECT_EQ(list.saves[0].path, SaveSlotPath(3));
    EXPECT_FALSE(fs::exists(Legacy(0, 3).parent_path()));
    EXPECT_EQ(Bytes(Archived(0, 3)), original);
    const auto converted = Bytes(SaveSlotPath(3));
    SaveSlotSetImportHook({});
    SaveSlots = {};
    EXPECT_EQ(SaveSlotScan().saves.size(), 1);
    EXPECT_EQ(Bytes(SaveSlotPath(3)), converted);
}

TEST_F(SaveSlotTest, ConcurrentArchiveNamePublicationIsPreserved) {
    Write(Legacy(0, 0));
    const auto original = Bytes(Legacy(0, 0));
    bool       competed = false;
    SaveSlotSetImportHook([&](auto stage, const auto &, const auto &to) {
        if (stage == SaveSlotImportStage::BeforeArchive && !competed) {
            fs::create_directory(to);
            std::ofstream(to / "keep") << "competing archive";
            competed = true;
        }
        return true;
    });
    ASSERT_EQ(SaveSlotScan().saves.size(), 1);
    const auto first = Archived(0, 0).parent_path();
    EXPECT_EQ(Bytes(first / "keep"), std::vector<char>({'c', 'o', 'm', 'p', 'e', 't', 'i', 'n', 'g', ' ', 'a', 'r', 'c', 'h', 'i', 'v', 'e'}));
    EXPECT_EQ(Bytes(fs::path(first.string() + ".1") / Legacy(0, 0).filename()), original);
}

TEST_F(SaveSlotTest, UnreadableLegacyPayloadsRemainReservedAndAreNotArchived) {
    for (int card : {0, 1}) {
        fs::create_directories(Legacy(card, card));
    }
    auto list = SaveSlotScan();
    EXPECT_TRUE(list.saves.empty());
    EXPECT_EQ(list.first_free, 2);
    EXPECT_TRUE(fs::exists(Legacy(0, 0)));
    EXPECT_TRUE(fs::exists(Legacy(1, 1)));
    EXPECT_FALSE(fs::exists(root / "imported"));
    EXPECT_TRUE(fs::is_empty(root / "saves"));
}

TEST_F(SaveSlotTest, StillListedLegacyReplacementKeepsNewSaveWhenArchiveFails) {
    Write(Legacy(1, 0));
    const auto original = Bytes(Legacy(1, 0));
    std::ofstream(root / "imported") << "blocked";
    auto list = SaveSlotScan();
    ASSERT_EQ(list.saves.size(), 2);
    ASSERT_EQ(list.saves.back().path, Legacy(1, 0));
    const auto selected = list.saves.back();
    image->unique_counter = 99;
    EXPECT_EQ(SaveSlotWrite(selected, Document()), FilesResult::kWritten);
    const auto replacement = SaveSlotPath(selected.number, true);
    EXPECT_EQ(Counter(replacement), 99);
    EXPECT_EQ(Bytes(Legacy(1, 0)), original);
    EXPECT_EQ(SaveSlotScan().saves.size(), 3);
    EXPECT_EQ(SaveSlotScan().saves.size(), 3);
    // Ordinary flat replacements and unrelated new saves remain available.
    image->unique_counter = 100;
    EXPECT_EQ(SaveSlotWrite(list.saves.front(), Document()), FilesResult::kWritten);
    image->unique_counter = 101;
    manager.GetAllSaveFileInfo();
    SaveSlotNew = true;
    EXPECT_EQ(manager.SaveToMc(0), MC_STEP_DONE);
    EXPECT_EQ(manager.error.code, MC_ERROR_NONE);
    fs::remove(root / "imported");
    SaveSlots = {};
    manager.InitForMC();
    auto recovered = SaveSlotScan();
    EXPECT_EQ(recovered.saves.size(), 4);
    EXPECT_EQ(Bytes(Archived(1, 0)), original);
    EXPECT_FALSE(fs::exists(Legacy(1, 0).parent_path()));
    EXPECT_EQ(Counter(replacement), 99);
}

TEST_F(SaveSlotTest, LegacyReplacementNeverRemovesCompetitorPublishedAfterSelection) {
    Write(Legacy(1, 0));
    const auto original = Bytes(Legacy(1, 0));
    std::ofstream(root / "imported") << "blocked";
    auto list = SaveSlotScan();
    ASSERT_EQ(list.saves.size(), 2);
    const auto selected = list.saves.back();
    image->unique_counter = 99;
    const auto target = SaveSlotPath(selected.number, true);
    Write(target);
    const auto competing = Bytes(target);
    EXPECT_EQ(SaveSlotWrite(selected, Document()), FilesResult::kExists);
    EXPECT_EQ(Bytes(target), competing);
    EXPECT_EQ(Bytes(Legacy(1, 0)), original);
    EXPECT_EQ(Bytes(root / "imported"), std::vector<char>({'b', 'l', 'o', 'c', 'k', 'e', 'd'}));
}

TEST_F(SaveSlotTest, UnavailableSourceAfterFailedMoveCannotTriggerAnotherCopy) {
    Write(Legacy(0, 0));
    const auto original = Bytes(Legacy(0, 0));
    SaveSlotSetImportHook([](auto stage, const auto &, const auto &) {
        return stage != SaveSlotImportStage::BeforeArchive;
    });
    ASSERT_EQ(SaveSlotScan().saves.size(), 2);
    const auto converted = Bytes(SaveSlotPath(0));
    const auto hidden = root / "unavailable";
    fs::rename(Legacy(0, 0), hidden);
    SaveSlots = {};
    auto list = SaveSlotScan();
    ASSERT_EQ(list.saves.size(), 1);
    EXPECT_TRUE(list.occupied.contains(0));
    EXPECT_EQ(Bytes(SaveSlotPath(0)), converted);
    EXPECT_FALSE(fs::exists(SaveSlotPath(1)));
    fs::rename(hidden, Legacy(0, 0));
    SaveSlotSetImportHook({});
    ASSERT_EQ(SaveSlotScan().saves.size(), 1);
    EXPECT_EQ(Bytes(Archived(0, 0)), original);
    EXPECT_FALSE(fs::exists(SaveSlotPath(1)));
}

TEST_F(SaveSlotTest, RecoveryUsesOnlyPublishedFilesInFreshProcess) {
    constexpr auto variable = "DC2_IMPORT_RECOVERY_ROOT";
    auto *const    inherited = std::getenv(variable);
    const auto     recovery = inherited ? fs::path(inherited) : root;
    if (!inherited) {
        Write(Legacy(1, 0));
        SaveSlotSetImportHook([](auto stage, const auto &, const auto &) {
            return stage != SaveSlotImportStage::BeforeArchive;
        });
        ASSERT_EQ(SaveSlotScan().saves.size(), 2);
        ASSERT_EQ(_putenv_s(variable, recovery.string().c_str()), 0);
    }
    EXPECT_EXIT(([&] {
                    PathsSetSaveRoot(recovery);
                    SaveSlots = {};
                    SaveSlotSetPendingSpawn(std::nullopt);
                    SaveSlotSetImportHook({});
                    const auto name = SaveSlotPath(0).filename().replace_extension();
                    const auto source = recovery / "mc1" / name / name;
                    const auto original = Bytes(source);
                    const auto list = SaveSlotScan();
                    const auto archive = recovery / "imported" / "mc1" / source.parent_path().filename() / source.filename();
                    const bool recovered = list.saves.size() == 1 && !original.empty() &&
                                           Bytes(archive) == original && Counter(SaveSlotPath(0, true)) == 1 &&
                                           !fs::exists(source.parent_path()) && !fs::exists(SaveSlotPath(1, true));
                    if (root != recovery) {
                        fs::remove_all(root);
                    }
                    std::exit(recovered ? 0 : 1);
                }()),
                testing::ExitedWithCode(0), "");
    EXPECT_EQ(_putenv_s(variable, ""), 0);
    EXPECT_EQ(Counter(Archived(1, 0)), Counter(SaveSlotPath(0, true)));
}

TEST_P(SaveSlotImportTest, OverwriteBetweenUnavailableSourceRescansPreservesNewProgressAndBoundsPublication) {
    const auto [card, collision] = GetParam();
    fs::remove_all(root);
    fs::create_directories(SaveSlotsRoot());
    image->unique_counter = 1;
    if (collision) {
        Write(SaveSlotPath(0, card != 0));
    }
    image->unique_counter = 42;
    Write(Legacy(card, 0));
    const auto original = Bytes(Legacy(card, 0));
    std::ofstream(root / "imported") << "blocked";
    ASSERT_EQ(SaveSlotScan().saves.size(), collision ? 3 : 2);
    const auto flat = SaveSlotPath(collision ? 1 : 0, card != 0);
    const auto hidden = root / "unavailable";
    fs::rename(Legacy(card, 0), hidden);
    SaveSlots = {};
    const auto unavailable = SaveSlotScan();
    const auto selected = std::ranges::find_if(unavailable.saves, [&](const auto &slot) { return slot.path == flat; });
    ASSERT_NE(selected, unavailable.saves.end());
    image->unique_counter = 99;
    ASSERT_EQ(SaveSlotWrite(*selected, Document()), FilesResult::kWritten);
    const auto newer = Bytes(flat);
    const auto initial_count = FlatCount();
    for (int scan = 0; scan < 3; ++scan) {
        SaveSlots = {};
        SaveSlotSetPendingSpawn(std::nullopt);
        EXPECT_EQ(SaveSlotScan().saves.size(), initial_count);
        EXPECT_EQ(FlatCount(), initial_count);
        EXPECT_EQ(Bytes(flat), newer);
    }
    fs::rename(hidden, Legacy(card, 0));
    int      publications = 0;
    fs::path republished;
    SaveSlotSetImportHook([&](auto stage, const auto &, const auto &to) {
        if (stage == SaveSlotImportStage::Published) {
            ++publications;
            republished = to;
        }
        return true;
    });
    for (int scan = 0; scan < 4; ++scan) {
        SaveSlots = {};
        SaveSlotSetPendingSpawn(std::nullopt);
        EXPECT_EQ(SaveSlotScan().saves.size(), initial_count + 2);
        EXPECT_EQ(FlatCount(), initial_count + 1);
        EXPECT_EQ(Bytes(flat), newer);
        EXPECT_EQ(Bytes(Legacy(card, 0)), original);
    }
    EXPECT_EQ(publications, 1);
    EXPECT_EQ(Counter(republished), 42);
    fs::remove(root / "imported");
    SaveSlots = {};
    EXPECT_EQ(SaveSlotScan().saves.size(), initial_count + 1);
    EXPECT_EQ(FlatCount(), initial_count + 1);
    EXPECT_EQ(publications, 1);
    EXPECT_EQ(Bytes(flat), newer);
    EXPECT_EQ(Bytes(Archived(card, 0)), original);
    SaveSlotSetImportHook({});
}

TEST_F(SaveSlotTest, SaveAdoptionDiscardsPlayTimeFraction) {
    const auto old_rate = ClockTickRate();
    const auto old_flag = PortPlayTimeCountFlag;
    ClockSetTickRate(60);
    PortPlayTimeCountFlag = true;
    PlayTimeReset();
    PortPlayTimeVSyncCallback(0);
    Write(SaveSlotPath(0));
    manager.GetAllSaveFileInfo();
    EXPECT_EQ(manager.LoadFromMc(0), MC_STEP_DONE);
    EXPECT_EQ(manager.error.code, MC_ERROR_NONE);
    PortPlayTimeVSyncCallback(0);
    EXPECT_EQ(live->play_time, image->save_data.play_time);
    for (int tick = 0; tick < 5; ++tick) {
        PortPlayTimeVSyncCallback(0);
    }
    EXPECT_EQ(live->play_time, image->save_data.play_time + 5);
    PlayTimeReset();
    PortPlayTimeCountFlag = old_flag;
    ClockSetTickRate(old_rate);
}

TEST_F(SaveSlotTest, FailedSaveAdoptionKeepsPlayTimeFraction) {
    const auto old_rate = ClockTickRate();
    const auto old_flag = PortPlayTimeCountFlag;
    ClockSetTickRate(60);
    PortPlayTimeCountFlag = true;
    PlayTimeReset();
    live->play_time = 0;
    PortPlayTimeVSyncCallback(0);
    EXPECT_EQ(manager.LoadFromMc(-1), MC_STEP_DONE);
    EXPECT_EQ(manager.error.code, MC_ERROR_LOAD);
    for (int tick = 0; tick < 5; ++tick) {
        PortPlayTimeVSyncCallback(0);
    }
    EXPECT_EQ(live->play_time, 5);
    PlayTimeReset();
    PortPlayTimeCountFlag = old_flag;
    ClockSetTickRate(old_rate);
}

TEST(SessionControl, FirstStopWinsAndCancelsPendingLoad) {
    using namespace dc2::session;
    for (auto reason : {Outcome::ReturnHome, Outcome::Restart, Outcome::Quit, Outcome::LoadFailed}) {
        Control control;
        control.Select({"pending.json"});
        control.Stop(reason);
        control.Stop(Outcome::Quit);
        control.Select({"late.json"});
        EXPECT_TRUE(control.stopping);
        EXPECT_FALSE(control.pending);
        EXPECT_EQ(control.outcome, reason);
    }
}

TEST(SessionControl, FirstTerminalStopOverridesHomeDuringCleanup) {
    using namespace dc2::session;
    for (auto reason : {Outcome::ReturnHome, Outcome::LoadFailed}) {
        for (auto terminal : {Outcome::Quit, Outcome::Restart}) {
            Control control;
            control.home = true;
            control.Select({"pending.json"});
            control.Stop(reason);
            ASSERT_TRUE(control.ReturningHome());
            EXPECT_FALSE(control.pending);
            control.Stop(terminal);
            control.Stop(terminal == Outcome::Quit ? Outcome::Restart : Outcome::Quit);
            control.Select({"late.json"});
            EXPECT_TRUE(control.stopping);
            EXPECT_FALSE(control.ReturningHome());
            EXPECT_FALSE(control.pending);
            EXPECT_EQ(control.outcome, terminal);
        }
    }
}

TEST_F(SaveSlotTest, SessionRequestsRescanAndConsumeOnlyTheSelectedSlot) {
    dc2::session::Control control;
    campaign::Destination target{};
    const auto a = SaveSlotPath(0), b = SaveSlotPath(1);
    Write(a);
    control.Select({a.filename().string()});
    ASSERT_TRUE(control.Continue(target));
    EXPECT_EQ(target.map, 10);
    EXPECT_EQ(live->play_time, 123456);
    EXPECT_FALSE(control.Continue(target));

    WriteText(b, "{}");
    for (const auto &bad : {a.string(), "../" + a.filename().string(), b.filename().string(), SaveSlotPath(2).filename().string()}) {
        control.Select({bad});
        EXPECT_FALSE(control.Continue(target));
        EXPECT_EQ(control.outcome, dc2::session::Outcome::LoadFailed);
        EXPECT_FALSE(control.pending);
        EXPECT_EQ(live->play_time, 123456);
    }
    ASSERT_TRUE(fs::remove(b)); // The fixture writer only creates new files.
    image->save_data.map_no = image->map_no = 11;
    image->save_data.play_time = 456789;
    Write(b);
    control.Select({b.filename().string()});
    ASSERT_TRUE(control.Continue(target));
    EXPECT_FALSE(control.outcome);
    EXPECT_EQ(target.map, 11);
    EXPECT_EQ(live->play_time, 456789);
    EXPECT_FALSE(control.Continue(target));
}

TEST_F(SaveSlotTest, CampaignReplacementRetiresSameFloorSnapshotOnlyOnSuccess) {
    live->save_dungeon.stage_id = 3;
    live->save_dungeon.floor_id[3] = 7;
    SaveSlotRecordFloorEntry();
    ASSERT_TRUE(SaveSlotHasFloorEntry());
    ASSERT_TRUE(SaveSlotWriteAutosave(LOOP_DUNGEON));
    manager.GetAllSaveFileInfo();
    campaign::Destination destination{};
    EXPECT_FALSE(campaign::Load(-1, destination));
    EXPECT_TRUE(SaveSlotHasFloorEntry());
    ASSERT_TRUE(campaign::Load(0, destination));
    EXPECT_EQ(destination.floor, 7);
    EXPECT_FALSE(SaveSlotHasFloorEntry());
    SaveSlotRecordFloorEntry();
    ASSERT_TRUE(SaveSlotHasFloorEntry());
    campaign::ResetProgress();
    EXPECT_FALSE(SaveSlotHasFloorEntry());
}

TEST_F(SaveSlotTest, LegacySectionsUpgradeInMemoryAndKeepOfflineModState) {
    const auto path = SaveSlotPath(1);
    auto legacy = nlohmann::json::parse(SaveJsonWrite(Document()));
    legacy.erase("checksum");
    legacy.erase("section_versions");
    const auto mods = nlohmann::json::parse(R"({"absent":{"version":37,"data":{"score":14,"extra":[1,3]}}})");
    legacy["pc"]["progression"]["data"]["mods"] = mods;
    WriteText(path, legacy.dump());
    const auto original = Bytes(path);
    SaveSlots = SaveSlotScan();
    campaign::Destination dest{};
    int row = 0;
    ASSERT_TRUE(campaign::Load(row, dest));
    EXPECT_EQ(Bytes(path), original);
    ASSERT_TRUE(campaign::Save(row, false, LOOP_EDIT));
    const auto published = Bytes(path);
    auto updated = nlohmann::json::parse(published);
    EXPECT_EQ(updated.at("section_versions").at("towns"), 1);
    EXPECT_EQ(updated.at("pc").at("progression").at("data").at("mods"), mods);
    EXPECT_EQ(Bytes(root / "before-progress-v1" / path.filename()), original);
    for (const auto *key : {"header", "save", "towns", "spawn", "unknown"}) {
        auto future = updated;
        future["section_versions"][key] = 999;
        WriteText(path, future.dump());
        const auto untouched = Bytes(path);
        EXPECT_EQ(SaveSlotRead(path, *document), SaveSlotState::WrongVersion);
        EXPECT_EQ(SaveSlotWrite(path, Document(), true), FilesResult::kFailed);
        EXPECT_EQ(Bytes(path), untouched);
    }
}

TEST_F(SaveSlotTest, TornPrimaryFallsBackWithoutMixingGenerationsOrRewritingFiles) {
    for (const auto &path : {SaveSlotPath(0), SaveSlotPath(1, true), SaveSlotAutosavePath()}) {
        const auto previous = root / "save-recovery" / path.filename();
        for (int i = 1; i <= 3; ++i) {
            image->unique_counter = i;
            image->save_data.user_data.money = 100 * i;
            Document();
            document->progress = nlohmann::json{{"reward", i}}.dump();
            ASSERT_EQ(SaveSlotWrite(path, *document, true), FilesResult::kWritten);
        }
        ASSERT_EQ(Counter(previous), 2u);
        Corrupt(path);
        const auto damaged = Bytes(path);
        ASSERT_EQ(SaveSlotRead(path, *document), SaveSlotState::Ready);
        EXPECT_EQ(document->image.unique_counter, 2u);
        EXPECT_EQ(document->image.save_data.user_data.money, 200);
        EXPECT_EQ(nlohmann::json::parse(document->progress).at("reward"), 2);
        EXPECT_EQ(Bytes(path), damaged);
        WriteText(path, "{");
        const auto list = SaveSlotScan(true);
        auto found = std::ranges::find(list.saves, path, &SaveSlot::path);
        ASSERT_NE(found, list.saves.end());
        EXPECT_EQ(found->info.unique_counter, 2u);
        EXPECT_EQ(Counter(path), 2u);
        image->unique_counter = 4;
        ASSERT_EQ(SaveSlotWrite(path, Document(), true), FilesResult::kWritten);
        EXPECT_EQ(Counter(previous), 2u);
        EXPECT_EQ(Counter(path), 4u);
        WriteText(previous, "{");
        WriteText(path, "{");
        EXPECT_EQ(SaveSlotRead(path, *document), SaveSlotState::Invalid);
    }
}

TEST_F(SaveSlotTest, DeletedSlotDoesNotResurfaceAndRecreationDropsItsHistory) {
    const auto path = SaveSlotPath(0);
    ASSERT_EQ(SaveSlotWrite(path, Document(), false), FilesResult::kWritten);
    fs::remove(path);
    EXPECT_TRUE(SaveSlotScan().saves.empty());
    image->unique_counter = 55;
    ASSERT_EQ(SaveSlotWrite(path, Document(), false), FilesResult::kWritten);
    WriteText(path, "");
    EXPECT_EQ(Counter(path), 55u);
}

TEST_F(SaveSlotTest, BlockedRecoveryOrStageLeavesCommittedSaveAlone) {
    const auto path = SaveSlotPath(0);
    Write(path);
    const auto original = Bytes(path);
    const auto backup = root / "save-recovery" / path.filename();
    fs::create_directories(backup);
    image->unique_counter = 9;
    EXPECT_EQ(SaveSlotWrite(path, Document(), true), FilesResult::kFailed);
    EXPECT_EQ(Bytes(path), original);
    fs::remove(backup);
    fs::create_directory(backup.wstring() + L".pending");
    EXPECT_EQ(SaveSlotWrite(path, Document(), true), FilesResult::kFailed);
    EXPECT_EQ(Bytes(path), original);
}

// The external test harness terminates this process while it holds the
// writer lock. A different process then scans the exact same scratch profile.
TEST_F(SaveSlotTest, DISABLED_InterruptedWriteWorker) {
    const char *action = std::getenv("DC2_TEST_WRITE_ACTION");
    ASSERT_NE(action, nullptr);
    const auto scratch = fs::temp_directory_path() / "power-test";
    fs::create_directories(scratch / "saves");
    PathsSetSaveRoot(scratch);
    const auto path = std::getenv("DC2_TEST_AUTO") ? SaveSlotAutosavePath() : SaveSlotPath(0);
    if (std::string_view(action) == "restart") {
        const auto list = SaveSlotScan(true);
        ASSERT_FALSE(list.read_failed);
        ASSERT_EQ(list.saves.size(), 1u);
        ASSERT_EQ(list.saves[0].path, path);
        const int expected = std::getenv("DC2_TEST_NEW") ? 2 : 1;
        EXPECT_EQ(list.saves[0].info.unique_counter, static_cast<u64>(expected));
        ASSERT_EQ(SaveSlotRead(path, *document), SaveSlotState::Ready);
        EXPECT_EQ(document->image.save_data.user_data.money, expected * 100);
        EXPECT_EQ(nlohmann::json::parse(document->progress).at("floor"), expected);
        EXPECT_EQ(document->image.unique_counter, static_cast<u64>(expected));
        image->unique_counter = 3;
        ASSERT_EQ(SaveSlotWrite(path, Document(), true), FilesResult::kWritten);
        EXPECT_EQ(Counter(path), 3u);
        return;
    }
    if (!std::getenv("DC2_TEST_FIRST")) {
        image->save_data.user_data.money = 100;
        Document();
        document->progress = R"({"floor":1})";
        ASSERT_EQ(SaveSlotWrite(path, *document, false), FilesResult::kWritten);
    }
    dc2::save::SetWriteObserver([](dc2::save::WriteStage stage) {
        using enum dc2::save::WriteStage;
        const std::string_view target = std::getenv("DC2_TEST_WRITE_ACTION");
        if (target != (stage == Protected ? "protected" : stage == Prepared ? "prepared" : "published")) return;
        std::ofstream(fs::temp_directory_path() / "checkpoint") << target;
        std::this_thread::sleep_for(std::chrono::seconds(45));
    });
    image->unique_counter = 2;
    image->save_data.user_data.money = 200;
    Document();
    document->progress = R"({"floor":2})";
    SaveSlotWrite(path, *document, true);
    dc2::save::SetWriteObserver(nullptr);
    FAIL() << "Worker was not terminated at the selected checkpoint";
}

TEST_F(SaveSlotTest, UntrustedRecoveryFilesCannotReplaceOrBlockOtherSlots) {
    const auto path = SaveSlotPath(0);
    const auto backup = root / "save-recovery" / path.filename();
    const fs::path pending = backup.wstring() + L".pending";
    auto data = nlohmann::json::parse(SaveJsonWrite(Document()));
    data.erase("checksum");
    WriteText(pending, data.dump());
    auto slots = SaveSlotScan();
    EXPECT_FALSE(slots.read_failed);
    EXPECT_TRUE(slots.saves.empty());
    EXPECT_EQ(slots.first_free, 1);
    EXPECT_TRUE(fs::exists(pending));
    EXPECT_FALSE(fs::exists(path));
    ASSERT_EQ(SaveSlotWrite(SaveSlotPath(1), Document(), false), FilesResult::kWritten);
    WriteText(path, "{");
    WriteText(backup, data.dump());
    EXPECT_EQ(SaveSlotRead(path, *document), SaveSlotState::Invalid);
    EXPECT_EQ(Counter(SaveSlotPath(1)), 1u);
}

TEST_F(SaveSlotTest, RecoveryOfHandEditedGenerationRequiresANewChecksum) {
    const auto path = SaveSlotPath(0);
    auto old = nlohmann::json::parse(SaveJsonWrite(Document()));
    old.erase("checksum");
    old.erase("section_versions");
    WriteText(path, old.dump());
    image->unique_counter = 2;
    ASSERT_EQ(SaveSlotWrite(path, Document(), true), FilesResult::kWritten);
    WriteText(path, "{");
    EXPECT_EQ(Counter(path), 1u);
    Corrupt(root / "save-recovery" / path.filename());
    EXPECT_EQ(SaveSlotRead(path, *document), SaveSlotState::Invalid);
}

TEST_F(SaveSlotTest, CopiedCampaignsSurvivePublicationAndTornWrite) {
    const char *folder = std::getenv("DC2_TEST_SAVE_COPIES");
    if (!folder) GTEST_SKIP() << "Optional read-only copied campaigns";
    int count = 0;
    for (const auto &entry : fs::directory_iterator(folder)) {
        if (entry.path().extension() != ".json") continue;
        SCOPED_TRACE(entry.path().filename().string());
        campaign::ResetProgress();
        const auto scratch = root / std::to_string(++count);
        PathsSetSaveRoot(scratch);
        fs::create_directories(SaveSlotsRoot());
        const bool automatic = entry.path().filename().string().ends_with("autosave.json");
        const auto slot = automatic ? SaveSlotAutosavePath() : SaveSlotPath(0);
        fs::copy_file(entry.path(), slot);
        const auto original = Bytes(slot);
        ASSERT_EQ(SaveSlotRead(slot, *document), SaveSlotState::Ready);
        const auto canonical = SaveJsonWrite(*document);
        const auto &saved = document->image.save_data;
        const auto check_load = [&] {
            SaveSlots = SaveSlotScan(true);
            ASSERT_EQ(SaveSlots.saves.size(), 1u);
            EXPECT_EQ(SaveSlots.saves[0].autosave, automatic);
            campaign::Destination target{};
            ASSERT_TRUE(campaign::Load(0, target));
            EXPECT_EQ(target.map, document->image.map_no);
            EXPECT_EQ(live->user_data.money, saved.user_data.money);
            EXPECT_EQ(live->game_progress, saved.game_progress);
            EXPECT_EQ(live->play_time, saved.play_time);
        };
        check_load();
        EXPECT_EQ(Bytes(slot), original);
        ASSERT_EQ(SaveSlotWrite(slot, *document, true), FilesResult::kWritten);
        check_load();
        EXPECT_EQ(Bytes(scratch / "before-progress-v1" / slot.filename()), original);
        WriteText(slot, std::string_view(canonical).substr(0, canonical.size() / 2));
        check_load();
        auto recovered = std::make_unique<SaveDocument>();
        ASSERT_EQ(SaveSlotRead(slot, *recovered), SaveSlotState::Ready);
        EXPECT_TRUE(SaveJsonWrite(*recovered) == canonical);
        EXPECT_TRUE(original == Bytes(entry.path()));
    }
    EXPECT_GT(count, 0);
}

TEST_F(SaveSlotTest, PhotographyModsCanOperateIndependently) {
    struct Reset { ~Reset() { balance::PublishRules({},false); } } reset;
    auto &user = live->user_data;
    auto &book = user.invent_data;
    const auto scoop = GetScoopDataTableIndex(0)->scoop_id;
    char name[] = "Photo";
    PIC_NAME_INFO catalog[]{{42, 0, name}, {static_cast<u16>(scoop), 0, name}};
    balance::PublishRules({{"complete_scoops",{false,"off"}}},false);
    ASSERT_TRUE(idea_book::FillAndCompleteScoops(catalog));
    EXPECT_EQ(book.neta_id[0],42);
    EXPECT_EQ(book.neta_id[1],0);
    EXPECT_EQ(book.scoop.GetScoopTotal(nullptr),0);
    catalog[0].neta_id = 43;
    balance::PublishRules({{"fill_ideas",{false,"off"}}},false);
    ASSERT_TRUE(idea_book::FillAndCompleteScoops(catalog));
    EXPECT_EQ(book.scoop.GetScoopTotal(nullptr),INVENT_SCOOP_TABLE_NUM);
    EXPECT_EQ(std::ranges::count(book.neta_id,43),0);
    EXPECT_EQ(std::ranges::count(user.photo_subject,43),0);
    balance::PublishRules({},true);
    EXPECT_FALSE(idea_book::FillAndCompleteScoops(catalog));
}

TEST_F(SaveSlotTest, FullIdeaBookRepairsHiddenScoopsAndPreservesDonnyClaims) {
    auto &user = live->user_data;
    auto &book = user.invent_data;
    char name[] = "Scoop";
    PIC_NAME_INFO catalog[]{{1000, 0, name}};
    for (int i = 0; i < INVENT_SCOOP_TABLE_NUM; ++i) {
        const auto *entry = GetScoopDataTableIndex(i);
        book.neta_id[i] = entry->scoop_id;
        auto *row = book.scoop.GetScoopInfo(entry->scoop_id);
        ASSERT_NE(row, nullptr);
        row->obtained = 1;
        row->known = i < 30;
    }
    for (int i = INVENT_SCOOP_TABLE_NUM; i < 512; ++i) book.neta_id[i] = i;
    user.photo_subject[0] = 1000;
    user.photo_subject[1] = 42;
    book.shutter_num = 59;
    const auto original = std::to_array(book.neta_id);
    live->menu_system_data.GetGhobi(0xBD);
    ASSERT_TRUE(idea_book::FillAndCompleteScoops(catalog));
    ASSERT_TRUE(idea_book::FillAndCompleteScoops(catalog));
    EXPECT_EQ(std::to_array(book.neta_id), original);
    EXPECT_EQ(book.shutter_num, 59);
    EXPECT_EQ(book.GetNowHavePictureNum(), 0);
    EXPECT_EQ(book.CalcPhotoExp(), 2 + 5 * INVENT_SCOOP_TABLE_NUM);
    EXPECT_EQ(book.GetLevel(), 3);
    EXPECT_EQ(book.scoop.GetScoopTotal(nullptr), INVENT_SCOOP_TABLE_NUM);
    for (int i = 0; i < INVENT_SCOOP_TABLE_NUM; ++i)
        EXPECT_TRUE(book.scoop.GetScoopInfo(GetScoopDataTableIndex(i)->scoop_id)->known);
    int items[8]{};
    ASSERT_EQ(GetDonyShopLineUp(items, nullptr), 1);
    EXPECT_EQ(items[0], 0x73);
    EXPECT_TRUE(live->menu_system_data.CheckGetAlready(0xBD));
    EXPECT_FALSE(live->menu_system_data.CheckGetAlready(0x73));
    SaveSlots = SaveSlotScan(false);
    int row = 0;
    ASSERT_TRUE(campaign::Save(row, true, LOOP_EDIT));
    book.scoop = {};
    campaign::Destination dest{};
    ASSERT_TRUE(campaign::Load(row, dest));
    EXPECT_EQ(book.scoop.GetScoopTotal(nullptr), INVENT_SCOOP_TABLE_NUM);
    EXPECT_TRUE(book.scoop.GetScoopInfo(1015)->known);
    EXPECT_EQ(GetDonyShopLineUp(items, nullptr), 1);
    EXPECT_EQ(items[0], 0x73);
}

TEST_F(SaveSlotTest, FillIdeaBookIsAtomicAndCreditsIdeasAndScoops) {
    auto &user = live->user_data;
    auto &book = user.invent_data;
    char name[] = "Idea";
    PIC_NAME_INFO catalog[]{{42, 0, name}, {1000, 0, name}};
    std::ranges::fill(user.photo_subject, 1);
    EXPECT_FALSE(idea_book::FillAndCompleteScoops(catalog));
    EXPECT_EQ(book.neta_id[0], 0);
    EXPECT_EQ(book.scoop.GetScoopTotal(nullptr), 0);
    std::ranges::fill(user.photo_subject, 0);
    ASSERT_TRUE(idea_book::FillAndCompleteScoops(catalog));
    EXPECT_EQ(book.neta_id[0], 42);
    EXPECT_EQ(book.CalcPhotoExp(), 2 + 5 * INVENT_SCOOP_TABLE_NUM);
    EXPECT_EQ(book.scoop.GetScoopTotal(nullptr), INVENT_SCOOP_TABLE_NUM);
}

TEST_F(SaveSlotTest, RefillCreditsMissingPhotoSubjectsWithoutResettingDonnyRewards) {
    auto &user = live->user_data;
    auto &book = user.invent_data;
    char name[] = "Idea";
    PIC_NAME_INFO catalog[241]{};
    for (int i = 0; i < 241; ++i) {
        catalog[i].name = name;
        catalog[i].neta_id = static_cast<short>(i + 1);
        book.neta_id[i] = catalog[i].neta_id;
        if (i < 25) user.photo_subject[i] = catalog[i].neta_id;
    }
    for (int i = 0; i < INVENT_SCOOP_TABLE_NUM; ++i) {
        const auto id = GetScoopDataTableIndex(i)->scoop_id;
        book.neta_id[241 + i] = user.photo_subject[25 + i] = id;
    }
    book.level = book.CalcPhotoExp() / 100;
    ASSERT_EQ(book.GetLevel(), 4);
    int items[8]{};
    ASSERT_EQ(GetDonyShopLineUp(items, nullptr), 3);
    for (int i = 0; i < 3; ++i) live->menu_system_data.GetGhobi(items[i]);
    ASSERT_TRUE(idea_book::FillAndCompleteScoops(catalog));
    ASSERT_TRUE(idea_book::FillAndCompleteScoops(catalog));
    EXPECT_EQ(book.CalcPhotoExp(), 747);
    EXPECT_EQ(book.GetLevel(), 8);
    ASSERT_EQ(GetDonyShopLineUp(items, nullptr), 4);
    EXPECT_EQ(items[0], 0x7A);
    EXPECT_EQ(items[1], 0x105);
    EXPECT_EQ(items[2], 0x1AC);
    EXPECT_EQ(items[3], 0x1AB);
}
