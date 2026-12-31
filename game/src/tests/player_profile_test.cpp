#include "platform/georamod_rules.hpp"
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <cstdlib>
#include <fstream>
#include "platform_fixture.hpp"
#include "platform/player_profile.hpp"
#include "platform/profile_document.hpp"
#include "platform/gameplay_balance.hpp"
#include "platform/paths.hpp"
#include "platform/config.hpp"
#include "options/rows.hpp"
#include "save_slots.hpp"
#include "platform/archive_mount.hpp"

namespace {
namespace fs = std::filesystem;
using namespace dc2::profile;
using Json = nlohmann::json;

class PlayerProfile : public testing::Test {
protected:
    fs::path root;
    bool owned = false;
    void SetUp() override {
        root = fs::temp_directory_path() / ("ct_r4_" + std::to_string(dc::test::ProcessId()));
        owned = fs::create_directory(root);
        ASSERT_TRUE(owned);
        PathsSetSaveRoot(root / "saves" / "");
        fs::create_directories(SaveSlotsRoot());
    }
    void TearDown() override {
        if (!owned) return;
        std::error_code ec;
        fs::remove_all(root, ec);
        balance::Load(root);
    }
};

TEST_F(PlayerProfile, OfficialOverridesFollowPlaysetWithoutRewritingLegacySettings) {
    const auto path = root / "balance.json";
    const std::string legacy = R"({"preset":"Custom","future":99,"custom":{"fp_percent":1000,"abs_growth_percent":35},"fast_fishing":true,"guaranteed_spheda":true})";
    std::ofstream(path) << legacy;
    balance::Load(root);
    std::string original;
    std::getline(std::ifstream(path), original);
    EXPECT_EQ(original,legacy);
    EXPECT_EQ(balance::Get().fp_percent,1000);
    EXPECT_EQ(balance::Get().abs_growth_percent,35);
    EXPECT_TRUE(balance::Get().fast_fishing);
    EXPECT_TRUE(balance::Get().guaranteed_spheda);
    EXPECT_FALSE(balance::Get().guns);
    ASSERT_TRUE(balance::StepOption(0,1));
    ASSERT_TRUE(balance::StepOption(3,1));
    balance::Load(root);
    EXPECT_EQ(balance::Get().town_run_percent,50);
    EXPECT_FALSE(balance::Get().fast_fishing);
    ASSERT_TRUE(StepBalance(BalanceField::Preset,1));
    EXPECT_EQ(balance::Get().town_run_percent,45);
    EXPECT_TRUE(balance::Get().fast_fishing);
    ASSERT_TRUE(StepBalance(BalanceField::Preset,-1));
    EXPECT_EQ(balance::Get().town_run_percent,50);
    ASSERT_TRUE(StepBalance(BalanceField::FastFishing,1));
    EXPECT_TRUE(balance::Get().fast_fishing);
    ASSERT_TRUE(balance::StepOption(balance::Options().size(),1));
    EXPECT_EQ(balance::Get().town_run_percent,45);
    EXPECT_EQ(Json::parse(std::ifstream(path)).at("future"),99);
    balance::PublishRules({},true);
    EXPECT_EQ(balance::Get().town_run_percent,0);
    EXPECT_FALSE(balance::Get().auto_fishing);
    EXPECT_FALSE(balance::Get().guaranteed_spheda);
    EXPECT_FALSE(balance::StepOption(0,1));
    balance::PublishRules({},false);
    EXPECT_EQ(balance::Get().fp_percent,1000);
}

TEST_F(PlayerProfile, SharedConfigRoundTrip) {
    EXPECT_EQ(Timing("video.dlss"), Apply::Restart);
    EXPECT_EQ(Timing("video.render_thread"), Apply::Restart);
    EXPECT_EQ(Timing("audio.master_volume"), Apply::Live);
    EXPECT_EQ(Timing("game.monster_density"), Apply::NextFloor);
    EXPECT_EQ(Timing("audio.soundtrack"), Apply::NextTrack);
    EXPECT_EQ(Timing("balance.preset"), Apply::NextSession);
    const auto file = root / "config.json";
    std::ofstream(file) << R"({"future":{"n":2},"audio":{"future":7},"input":{"bindings":{"unknown":["K"]}}})";
    ASSERT_TRUE(ConfigLoad());
    Config updated = ConfigGet();
    updated.master_volume = 0.5f;
    updated.show_fps = !updated.show_fps;
    ASSERT_TRUE(options::SetBinding(updated, "cross", "Mouse3"));
    options::ClearPadBinding(updated, "circle");
    ASSERT_TRUE(ConfigChange(updated));
    const auto expected = ConfigGet();
    ASSERT_TRUE(ConfigLoad());
    EXPECT_EQ(expected, ConfigGet());
    auto data = ReadObject(file);
    ASSERT_TRUE(data);
    EXPECT_EQ((*data)["future"]["n"], 2);
    EXPECT_EQ((*data)["audio"]["future"], 7);
    EXPECT_EQ((*data)["input"]["bindings"]["unknown"][0], "K");
    EXPECT_EQ((*data)["input"]["gamepad_bindings"]["circle"], Json::array());
}

TEST_F(PlayerProfile, PresetSwitchRetainsCustomValuesAndUnknownFields) {
    const auto file = root / "balance.json";
    std::ofstream(file) << R"({"preset":"Custom","custom":{"fp_percent":1000,"abs_growth_percent":0,"lure_multiplier":3,"abs_overflow":true,"unknown":42},"fast_fishing":true,"guaranteed_spheda":true})";
    ASSERT_TRUE(StepBalance(BalanceField::Preset, 1));
    EXPECT_EQ(balance::Get().preset, "Enhanced");
    ASSERT_TRUE(StepBalance(BalanceField::Preset, -1));
    ASSERT_TRUE(StepBalance(BalanceField::FishingPoints, 1));
    EXPECT_EQ(balance::Get().fp_percent, 50);
    ASSERT_TRUE(StepBalance(BalanceField::FishingPoints, -1));
    balance::Load(root);
    const auto &rules = balance::Get();
    EXPECT_EQ(rules.fp_percent, 1000);
    EXPECT_EQ(rules.abs_growth_percent, 0);
    EXPECT_EQ(rules.lure_multiplier, 3);
    EXPECT_TRUE(rules.abs_overflow && rules.fast_fishing && rules.guaranteed_spheda);
    const auto reread = ReadObject(file);
    ASSERT_TRUE(reread);
    EXPECT_EQ(reread->at("custom").at("unknown"), 42);
}

TEST_F(PlayerProfile, PreferencesAndInvalidFileProtection) {
    EXPECT_EQ(Language(), 1);
    const auto file = root / "launcher.json";
    std::ofstream(file) << R"({"slot":"autosave.json","discord_enabled":true,"future":1})";
    ASSERT_TRUE(SetLanguage(0));
    EXPECT_EQ(Language(), 0);
    EXPECT_FALSE(SetLanguage(6));
    auto doc = ReadObject(file);
    ASSERT_TRUE(doc);
    EXPECT_EQ((*doc)["slot"], "autosave.json");
    EXPECT_EQ((*doc)["discord_enabled"], true);
    EXPECT_EQ((*doc)["future"], 1);
    std::ofstream(file) << "{";
    std::ofstream(root / "balance.json") << "[";
    EXPECT_FALSE(SetLanguage(3));
    EXPECT_FALSE(StepBalance(BalanceField::Preset, 1));
    EXPECT_EQ(fs::file_size(file), 1u);
    EXPECT_EQ(fs::file_size(root / "balance.json"), 1u);
}

TEST_F(PlayerProfile, BackUpWholeCatalogWithoutProfileSettings) {
    EXPECT_FALSE(BackupSaves());
    std::ofstream(root / "launcher.json") << "{}";
    std::ofstream(SaveSlotPath(0)) << "manual";
    std::ofstream(SaveSlotPath(0, true)) << "second";
    std::ofstream(SaveSlotAutosavePath()) << "auto";
    auto archive = BackupSaves();
    ASSERT_TRUE(archive);
    auto mount = ArchiveMountOpen(*archive);
    ASSERT_EQ(mount->Count(), 3u);
    EXPECT_TRUE(vfs::Find(mount, "BESCES-51190dkcl0.card2.json"));
    EXPECT_TRUE(vfs::Find(mount, "autosave.json"));
}

TEST_F(PlayerProfile, ExistingProfileCopy) {
    // Only read the caller's fixture. Scan, migrate and edit inside this test's disposable root.
    const char *path = std::getenv("DC2_R4_PROFILE_COPY");
    if (!path) GTEST_SKIP();
    const auto source = PathsFromUtf8(path);
    for (auto name : {"config.json", "launcher.json", "balance.json"})
        fs::copy_file(source / name, root / name);
    for (const auto &entry : fs::directory_iterator(source / "saves/saves"))
        if (entry.is_regular_file() && entry.path().extension() == ".json")
            fs::copy_file(entry.path(), SaveSlotsRoot() / entry.path().filename());
    ASSERT_TRUE(ConfigLoad());
    const auto config = ConfigGet();
    auto edit = config;
    edit.show_fps = !edit.show_fps;
    ASSERT_TRUE(ConfigChange(edit));
    ASSERT_TRUE(ConfigChange(config));
    ASSERT_TRUE(ConfigLoad());
    EXPECT_EQ(ConfigGet(), config);
    const auto original = ReadObject(root / "balance.json");
    ASSERT_TRUE(original);
    ASSERT_TRUE(StepBalance(BalanceField::Preset, 1));
    ASSERT_TRUE(StepBalance(BalanceField::Preset, -1));
    const auto after = ReadObject(root / "balance.json");
    ASSERT_TRUE(after);
    EXPECT_EQ(after->at("preset"), original->at("preset"));
    if (original->contains("custom")) EXPECT_EQ(after->at("custom"), original->at("custom"));
    const auto catalog = SaveSlotScan(true);
    ASSERT_FALSE(catalog.read_failed);
    ASSERT_FALSE(catalog.saves.empty());
    auto backup = BackupSaves();
    ASSERT_TRUE(backup);
    auto mount = ArchiveMountOpen(*backup);
    for (const auto &slot : catalog.saves) {
        const auto name = slot.path.filename().string();
        ASSERT_EQ(slot.state, SaveSlotState::Ready) << name;
        auto document = std::make_unique<SaveDocument>();
        ASSERT_EQ(SaveSlotRead(slot.path, *document), SaveSlotState::Ready) << name;
        std::ifstream input(source / "saves/saves" / name, std::ios::binary);
        const std::string original_bytes{std::istreambuf_iterator<char>(input), {}};
        std::vector<uint8_t> bytes;
        ASSERT_TRUE(vfs::Read(vfs::Find(mount, name), bytes));
        EXPECT_TRUE(std::string(bytes.begin(), bytes.end()) == original_bytes) << name;
        std::fprintf(stderr, "verified slot %s (%zu bytes)\n", name.c_str(), bytes.size());
    }
}
} // namespace
