#include "platform/georamod_rules.hpp"
#include "platform/gameplay_balance.hpp"
#include "platform/gameplay_events.hpp"
#include "platform/native_plugins.hpp"
#include <optional>
#include <algorithm>
#include <random>
#include <thread>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <array>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

#include "assets/data_registry.hpp"
#include "charasetup.hpp"
#include "config_bridges.hpp"
#include "dataread.hpp"
#include "dng_effect.hpp"
#include "dng_main.hpp"
#include "dng_object.hpp"
#include "gamedata.hpp"
#include "party_specialist.hpp"
#include "platform/party_affinity.hpp"
#include "log_capture.hpp"
#include "mainloop.hpp"
#include "mapselect.hpp"
#include "platform/datapacks.hpp"
#include "platform/game_loop_state.hpp"
#include "platform/weapon_abs.hpp"
#include "object/subgame/fishing_points.hpp"
#include "object/menu/weapon_build_up_plan.hpp"
#include "savedata.hpp"
#include "platform/content_registry.hpp"
#include "platform/item_definitions.hpp"
#include "platform/pack_manager.hpp"
#include "campaign_save.hpp"
#include "platform/world_packs.hpp"
#include "platform/mod_api.hpp"
#include "save_slots.hpp"
#include "platform/gameplay_services.hpp"
#include "scenesnd.hpp"
#include "save_json.hpp"
#include "menusys.hpp"
#include "menushop.hpp"
#include "inventmn.hpp"
#include "platform/crafting.hpp"
#include "ui/bulk_sale.hpp"
#include "userdata.hpp"

int LoadGameDataAnalyze(char *name);

/** Debug menu row values of mainloop.cpp, which MAP_NO sets. */
extern int SelectArg[32] asm("MainLoop_SelectArg");

namespace {
using Json = nlohmann::json;

/**
 * Makes a fresh save the active save data for one test.
 */
struct ScopedGameSave {
    CSaveData                 *previous = PortActiveSaveData;          /**< Save data restored afterwards. */
    std::unique_ptr<CSaveData> active = std::make_unique<CSaveData>(); /**< Save data the test changes. */

    ScopedGameSave() { PortActiveSaveData = active.get(); }

    ~ScopedGameSave() { PortActiveSaveData = previous; }

    ScopedGameSave(const ScopedGameSave &) = delete;
    ScopedGameSave &operator=(const ScopedGameSave &) = delete;
};

/**
 * Publishes native game, item, map-name and movie documents in an isolated data root.
 */
class NativeGame : public testing::Test {
protected:
    std::filesystem::path previous_root = datapacks::Root(); /**< Data root restored after the fixture. */
    std::string           previous_directory;                /**< Current resource directory restored after the fixture. */
    std::filesystem::path directory;                         /**< Fixture root holding the unified data tree. */

    void SetUp() override {
        previous_directory = GetCurrentDir();
        SetCurrentDir(nullptr);
        directory = std::filesystem::temp_directory_path() /
                    ("chronicle_native_game_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(directory / "data/menu/cfg7");
        std::filesystem::create_directories(directory / "data/map");
        std::filesystem::create_directories(directory / "data/dbg");
        std::filesystem::create_directories(directory / "data");
    }

    void TearDown() override {
        GameItemDataManage.Initialize();
        if (previous_root.empty()) {
            DataReadIndex(directory / "empty/data");
            datapacks::Clear();
        } else {
            DataReadIndex(previous_root.parent_path() / "data");
        }
        SetCurrentDir(previous_directory.data());
        std::filesystem::remove_all(directory);
    }

    /**
     * Writes one native document of a kind under the fixture's data tree.
     */
    void Write(const std::string &name, const char *kind, Json body) const {
        body["schema_version"] = 2;
        body["kind"] = kind;
        std::ofstream(directory / "data" / name, std::ios::binary) << body.dump(2);
    }

    /**
     * Indexes the fixture's data root after its documents are written.
     */
    void Index() const { DataReadIndex(directory / "data"); }

    /**
     * Writes every item table LoadData reads, with one record each.
     */
    void WriteItemTables() const {
        auto common = [](int item_no, int type, int list_no, const char *file_name, int max_num) {
            return Json{
                {"item_no",         item_no  },
                {"type",            type     },
                {"list_no",         list_no  },
                {"active_set",      1        },
                {"stack_num",       3        },
                {"max_num",         max_num  },
                {"icon_texture_no", 4        },
                {"icon_no",         5        },
                {"message_no",      6        },
                {"file_name",       file_name},
                {"attribute",       7        }
            };
        };
        Write("menu/cfg7/comdat.cfg.json", "item_common",
              {
                  {"records",
                   Json::array({common(11, ITEM_DATA_MAX_MELEE, 0, "dagger", 200), common(172, ITEM_DATA_RECOVERY, 0, "bread", 9),
                                common(250, ITEM_DATA_ROBO_ARM, 0, "arm", 1), common(300, ITEM_DATA_FISH, 0, "fish", 1),
                                common(130, ITEM_DATA_CRYSTAL, 0, "gem", 1)})}
        });
        Write("menu/cfg7/wepdat.cfg.json", "weapons",
              {
                  {"count",   1                                     },
                  {"weapons",
                   Json::array({{{"durability", 36},
                                 {"levelup_exp", 32},
                                 {"status", {8, 10}},
                                 {"status_max", {20, 19}},
                                 {"attribute", {1, 2, 3, 4, 5, 6, 7, 8}},
                                 {"attribute_max", {9, 9, 9, 9, 9, 9, 9, 9}},
                                 {"special",
                                  {{"initial_fusion_point", 2.75}, {"pallet_color", 1}, {"unk_47", 2}, {"fusion_point", 3}, {"special", 0x40}}},
                                 {"buildup_weapon", {12, 13, 14}},
                                 {"buildup_monster", {-1, 5, -1}}}})}
        });
        Write("menu/cfg7/itemdat.cfg.json", "items",
              {
                  {"count", 1                                                                                                                      },
                  {"items",
                   Json::array(
                       {{{"item_no", 172}, {"use_flags", ITEM_USE_FLAG_CURE_ALL}, {"action_flags", 2}, {"target_flags", 3}, {"value", {4, 5, 6}}}})}
        });
        Write("menu/cfg7/atdat.cfg.json", "attachments",
              {
                  {"count",       1                                                                                                  },
                  {"attachments", Json::array({{{"status", {17, 23}}, {"attribute", {1, 2, 3, 4, 5, 6, 7, 8}}, {"special", 0x1234}}})}
        });
        Write("menu/cfg7/robodat.cfg.json", "ridepod_parts",
              {
                  {"count", 1                       },
                  {"parts",
                   Json::array({{{"item_no", 250},
                                 {"type", 1},
                                 {"use_capacity", 2},
                                 {"offset_no", 3},
                                 {"durability", 10},
                                 {"attack", 11},
                                 {"durable", 12},
                                 {"attribute", {1, 2, 3, 4, 5, 6, 7, 8}},
                                 {"attack_type", 9},
                                 {"label", "arm"}}})}
        });
        Write("menu/cfg7/fishdat.cfg.json", "fish",
              {
                  {"count", 1                     },
                  {"fish",
                   Json::array({{{"item_no", 300},
                                 {"size", 1450},
                                 {"unk_4", 54},
                                 {"battle", 6},
                                 {"boost", 12},
                                 {"endurance", 8},
                                 {"tenacity", 8},
                                 {"stamina", 7}}})}
        });
        Write("menu/cfg7/grddat.cfg.json", "guards",
              {
                  {"count",  1                                             },
                  {"guards", Json::array({{{"item_no", 11}, {"value", 3}}})}
        });
    }
};

} // namespace

TEST_F(NativeGame, EssentialsRepairRequiresMatchingPowderAndLowDurability) {
    WriteItemTables();
    const auto path = directory / "data/menu/cfg7";
    auto common = Json::parse(std::ifstream(path / "comdat.cfg.json"));
    auto items = Json::parse(std::ifstream(path / "itemdat.cfg.json"));
    common["records"][1]["item_no"] = ITEM_ID_MELEE_REPAIR;
    items["items"][0]["item_no"] = ITEM_ID_MELEE_REPAIR;
    Write("menu/cfg7/comdat.cfg.json", "item_common", common);
    Write("menu/cfg7/itemdat.cfg.json", "items", items);
    Index();
    GameItemDataManage.LoadData();
    ASSERT_NE(GetCommonItemData(ITEM_ID_MELEE_REPAIR), nullptr);
    auto user = std::make_unique<CUserDataManager>();
    CGameDataUsed weapon{};
    weapon.used_type = USED_ITEM_TYPE_WEAPON;
    weapon.item_no = 11;
    weapon.item_type = ITEM_DATA_MAX_MELEE;
    auto &whp = weapon.data.weapon.whp;
    whp.max = 100;
    whp.now = 15;
    auto &bag = user->used_data[0];
    bag.item_no = ITEM_ID_GUN_REPAIR;
    bag.used_type = USED_ITEM_TYPE_ITEM;
    bag.data.item.num = 2;
    EXPECT_FALSE(dc2::gameplay::AutoRepair(*user, weapon, 15));
    bag.item_no = ITEM_ID_MELEE_REPAIR;
    EXPECT_FALSE(dc2::gameplay::AutoRepair(*user, weapon, 0));
    EXPECT_FALSE(dc2::gameplay::AutoRepair(*user, weapon, 10));
    EXPECT_TRUE(dc2::gameplay::AutoRepair(*user, weapon, 15));
    EXPECT_EQ(whp.now, whp.max);
    EXPECT_FALSE(dc2::gameplay::AutoRepair(*user, weapon, 15));
    EXPECT_EQ(bag.GetNum(), 1);
}

TEST_F(NativeGame, RidepodCharacterSoundUsesConvertedArmAsset) {
    WriteItemTables();
    Index();
    GameItemDataManage.LoadData();
    auto user = std::make_unique<CUserDataManager>();
    user->robo_data.parts[ROBO_PART_ARM].item_no = 250;
    user->robo_data.parts[ROBO_PART_ARM].item_type = ITEM_DATA_ROBO_ARM;
    EXPECT_EQ(dc2::character::SoundAssetPath(user.get(), USER_CHARA_ROBO), "snd2/chara/CH_042.sound.json");
}

TEST_F(NativeGame, OwnedItemPathsStayValidAfterAnotherLookup) {
    WriteItemTables();
    Index();
    GameItemDataManage.LoadData();
    EXPECT_EQ(GameItemDataManage.GetDataTypeStartListNo(ITEM_DATA_MAX_MELEE), 11);
    EXPECT_EQ(GameItemDataManage.GetDataTypeStartListNo(ITEM_DATA_CRYSTAL), 130);
    EXPECT_EQ(GameItemDataManage.GetDataTypeStartListNo(-1), 0);
    const auto first = ItemFilePath(11, 0);
    const auto second = ItemFilePath(172, 0);
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    EXPECT_EQ(*first, "mainchr/dagger.gltf");
    EXPECT_EQ(*second, "item/bread.gltf");
    EXPECT_EQ(*first, "mainchr/dagger.gltf");
    EXPECT_FALSE(ItemFilePath(-1, 0));

    auto user = std::make_unique<CUserDataManager>();
    user->chara_data[USER_CHARA_MAX].equip[0].item_no = 11;
    user->chara_data[USER_CHARA_MAX].equip[1].item_no = 172;
    const auto first_equip = user->CharaEquipDataPath(USER_CHARA_MAX, 0);
    const auto second_equip = user->CharaEquipDataPath(USER_CHARA_MAX, 1);
    ASSERT_TRUE(first_equip);
    ASSERT_TRUE(second_equip);
    EXPECT_EQ(*first_equip, "mainchr/dagger.gltf");
    EXPECT_EQ(*second_equip, "item/bread.gltf");
    EXPECT_EQ(*first_equip, "mainchr/dagger.gltf");
    EXPECT_FALSE(user->CharaEquipDataPath(USER_CHARA_MAX, -1));
    EXPECT_FALSE(user->CharaEquipDataPath(USER_CHARA_ROBO, 4));
}

TEST_F(NativeGame, OwnedCharacterAndRidepodNamesStayValid) {
    ScopedGameSave save;
    WriteItemTables();
    Index();
    GameItemDataManage.LoadData();

    const auto first_model = MainCharaModelName(USER_CHARA_MAX, 0);
    const auto second_model = MainCharaModelName(USER_CHARA_MONICA, 1);
    ASSERT_TRUE(first_model);
    ASSERT_TRUE(second_model);
    EXPECT_EQ(*first_model, "c01_base2.gltf");
    EXPECT_EQ(*second_model, "c02_base.gltf");
    EXPECT_EQ(*first_model, "c01_base2.gltf");
    EXPECT_FALSE(MainCharaModelName(USER_CHARA_ROBO, 0));

    auto &arm = save.active->user_data.robo_data.parts[ROBO_PART_ARM];
    arm.item_no = 250;
    arm.item_type = ITEM_DATA_ROBO_ARM;
    const auto joint = arm.RoboJointName();
    const auto sound = arm.RoboSoundFileName();
    ASSERT_TRUE(joint);
    ASSERT_TRUE(sound);
    EXPECT_EQ(*joint, "body3");
    EXPECT_EQ(*sound, "CH_042");
    EXPECT_EQ(*joint, "body3");
}

TEST_F(NativeGame, RidepodPartNamesAndHatPathKeepOwnedStorageAndValidateBodyType) {
    ScopedGameSave save;
    WriteItemTables();
    Index();
    GameItemDataManage.LoadData();
    auto user = std::make_unique<CUserDataManager>();
    user->robo_data.parts[ROBO_PART_BODY].item_no = 250;
    user->chara_data[USER_CHARA_MAX].equip[CHARA_EQUIP_HEAD].item_no = 11;

    CDataRoboPart *body = GetRoboPartInfoData(250);
    ASSERT_NE(body, nullptr);
    const int previous_offset = body->offset_no;
    body->offset_no = 0;
    ROBO_INFO_DATA *parts = GetRoboPartsInfo(user.get());
    ASSERT_NE(parts, nullptr);
    EXPECT_EQ(parts->arm_name, nullptr);
    EXPECT_STREQ(parts->model_name[ROBO_MODEL_BODY], "arm");
    ASSERT_NE(parts->hat_file, nullptr);
    EXPECT_STREQ(parts->hat_file, "mainchr/dagger.gltf");

    const auto other_path = ItemFilePath(172, 0);
    EXPECT_EQ(other_path, "item/bread.gltf");
    EXPECT_STREQ(parts->hat_file, "mainchr/dagger.gltf");
    body->offset_no = 99;
    parts = GetRoboPartsInfo(user.get());
    EXPECT_EQ(parts->arm_name, nullptr);
    body->offset_no = previous_offset;
}

TEST_F(NativeGame, RejectsDuplicateItemsAndInvalidBuildUpIds) {
    WriteItemTables();
    const auto path = directory / "data/menu/cfg7";
    auto common = Json::parse(std::ifstream(path / "comdat.cfg.json"));
    auto weapons = Json::parse(std::ifstream(path / "wepdat.cfg.json"));
    Json duplicate = common["records"][0];
    common["records"].push_back(duplicate);
    weapons["weapons"][0]["buildup_weapon"][0] = MaxSavedItemId + 1;
    Write("menu/cfg7/comdat.cfg.json", "item_common", common);
    Write("menu/cfg7/wepdat.cfg.json", "weapons", weapons);
    Index();
    char items[] = "comdat.cfg.json", stats[] = "wepdat.cfg.json";
    EXPECT_EQ(LoadGameDataAnalyze(items), 0);
    EXPECT_EQ(LoadGameDataAnalyze(stats), 0);
}

TEST_F(NativeGame, ExtendedWeaponIdsAcrossPresetsAndSaves) {
    const char *src = std::getenv("DC2_GAME_SRC");
    if (!src || !*src) GTEST_SKIP() << "Set DC2_GAME_SRC to game/src for the campaign tables";
    const auto tables = std::filesystem::path(src).parent_path() / "gameplay/menu/cfg7";
    std::filesystem::copy(tables, directory / "data/menu/cfg7", std::filesystem::copy_options::recursive);
    auto common = Json::parse(std::ifstream(tables / "comdat.cfg.json"));
    auto stats = Json::parse(std::ifstream(tables / "wepdat.cfg.json"));
    auto names = Json::parse(std::ifstream(tables / "comdatmes1.cfg.json"));
    const auto originals = common["records"];
    constexpr int firstSyntheticId = 431;
    const std::string largeName(80, 'W');
    constexpr int lastSyntheticId = 1031;
    constexpr int firstCarriedId = lastSyntheticId - 100;
    const auto firstSlot = stats["weapons"].size();
    const std::array<int,4> prototypes{1, 22, 41, 91};
    for (int id = firstSyntheticId; id <= lastSyntheticId; ++id) {
        const int prototype = prototypes[(id - ITEM_EXTENSION_FIRST) % prototypes.size()];
        auto found = std::find_if(originals.begin(), originals.end(), [=](const auto &r) { return r.at("item_no") == prototype; });
        ASSERT_NE(found, originals.end());
        auto entry = *found;
        Json weapon = stats["weapons"].at(entry["list_no"].get<int>());
        weapon["buildup_weapon"] = {id + 4 <= lastSyntheticId ? id + 4 : (id == lastSyntheticId ? MaxSavedItemId : 0), 0, 0};
        entry["list_no"] = stats["weapons"].size();
        entry["item_no"] = entry["message_no"] = id;
        common["records"].push_back(entry);
        stats["weapons"].push_back(weapon);
        names["messages"].push_back({{"item_no", id}, {"name", largeName}});
    }
    auto boundary = common["records"].back();
    boundary["item_no"] = MaxSavedItemId;
    boundary["list_no"] = stats["weapons"].size();
    common["records"].push_back(boundary);
    auto finalWeapon = stats["weapons"].back();
    finalWeapon["buildup_weapon"] = {0, 0, 0};
    stats["weapons"].push_back(finalWeapon);
    names["messages"].push_back({{"item_no", MaxSavedItemId}, {"name", "Final test gun"}});
    stats["count"] = stats["weapons"].size();
    Json goods = Json::array();
    for (int id = firstSyntheticId; id < firstSyntheticId + 100; ++id) goods.push_back(id);
    goods.push_back(MaxSavedItemId);
    Json shopDocument = {
        {"shops", Json::array({Json{{"id", 1}, {"items", goods}}})},
        {"prices", Json::array({Json{{"item", MaxSavedItemId}, {"buy", 1234}, {"sell", 456}}})}
    };
    Write("menu/cfg7/shop.cfg.json", "shop_lists", shopDocument);
    Write("menu/cfg7/comdat.cfg.json", "item_common", common);
    Write("menu/cfg7/wepdat.cfg.json", "weapons", stats);
    Write("menu/cfg7/comdatmes1.cfg.json", "item_messages", names);
    Index();
    GameItemDataManage.LoadData();
    ASSERT_TRUE(GameItemDataManage.LoadItemSystemMes(1));
    ASSERT_NE(GetCommonItemData(ITEM_ID_BACK_ROOM_KEY), nullptr);
    EXPECT_EQ(GetWeaponInfoData(ITEM_ID_BACK_ROOM_KEY), nullptr);
    EXPECT_EQ(GetCommonItemData(MaxSavedItemId + 1), nullptr);
    EXPECT_EQ(GetCommonItemData(lastSyntheticId + 1), nullptr);
    EXPECT_EQ(GameItemDataManage.max_item_no, MaxSavedItemId);
    ASSERT_GT(GameItemDataManage.weapon_num, 512);
    ASSERT_NE(GetWeaponInfoData(MaxSavedItemId), nullptr);
    EXPECT_STREQ(GetItemMessage(MaxSavedItemId), "Final test gun");
    for (const auto &original : originals) {
        const auto *row = GetCommonItemData(original["item_no"].get<int>());
        ASSERT_NE(row, nullptr);
        EXPECT_EQ(row->list_no, original["list_no"].get<int>());
        EXPECT_EQ(row->type, original["type"].get<int>());
    }
    ScopedGameSave save;
    static CShop shop;
    shop = CShop{};
    shop.shop_id = 1;
    auto bytes = shopDocument.dump();
    DataReadRegisterAsset(bytes.data(), "menu/cfg7/shop.cfg.json", bytes.size());
    shop.AnalyzeShopList(bytes.data(), static_cast<int>(bytes.size()));
    ASSERT_EQ(shop.item_num, 101);
    EXPECT_EQ(shop.GetItemNo(100), MaxSavedItemId);
    EXPECT_EQ(shop.PriceFor(MaxSavedItemId).buy, 1234);
    EXPECT_EQ(shop.PriceFor(MaxSavedItemId).sell, 456);
    EXPECT_EQ(shop.PriceFor(2000).buy, 0);
    for (auto preset : {"Original", "Enhanced", "Hardcore", "Custom"}) {
        SCOPED_TRACE(preset);
        std::ofstream(directory / "balance.json") << Json{{"preset", preset}};
        balance::Load(directory);
        ASSERT_EQ(balance::Get().preset, preset);
        auto doc = std::make_unique<SaveDocument>();
        auto &user = doc->image.save_data.user_data;
        for (int id = firstSyntheticId; id <= lastSyntheticId; ++id) {
            const int offset = id - firstSyntheticId;
            ASSERT_NE(GetWeaponInfoData(id), nullptr);
            ASSERT_EQ(GetCommonItemData(id)->list_no, firstSlot + offset);
            EXPECT_STREQ(GetItemMessage(id), largeName.c_str());
            if (id >= firstCarriedId) ASSERT_TRUE(user.used_data[id - firstCarriedId].CopyDataWeapon(id));
        }
        EXPECT_STREQ(GetItemMessage(430), "Aga's Sword");
        ASSERT_EQ(GetWeaponInfoData(75)->buildup_weapon[0], 430);
        auto *aga = GetWeaponInfoData(430);
        ASSERT_NE(aga, nullptr);
        EXPECT_EQ(aga->buildup_weapon[0], 78);
        EXPECT_EQ(aga->buildup_weapon[1], 83);
        EXPECT_EQ(aga->buildup_weapon[2], 57);
        auto &gun = user.chara_data[0].equip[CHARA_EQUIP_SUB];
        ASSERT_TRUE(gun.CopyDataWeapon(lastSyntheticId));
        ASSERT_TRUE(BuildUpWeaponTrans(&gun, MaxSavedItemId));
        ASSERT_EQ(gun.item_no, MaxSavedItemId);
        ATTACH_USED attachment{};
        attachment.attribute[0] = 7;
        SetItemSpectolPoint(MaxSavedItemId, &attachment, 1);
        EXPECT_EQ(attachment.attribute[0], 7);
        ASSERT_TRUE(dc2::gameplay::GrantReward(user, MaxSavedItemId, 1));
        EXPECT_EQ(dc2::gameplay::CarriedCounts(user).at(MaxSavedItemId), 1);
        EXPECT_EQ(user.CheckItemLimmitOver(), 0);
        auto restored = std::make_unique<SaveDocument>();
        ASSERT_EQ(SaveJsonRead(SaveJsonWrite(*doc), *restored), SaveJsonError::None);
        const auto &loaded = restored->image.save_data.user_data;
        EXPECT_EQ(loaded.chara_data[0].equip[CHARA_EQUIP_SUB].item_no, MaxSavedItemId);
        for (int id = firstCarriedId; id <= lastSyntheticId; ++id)
            EXPECT_EQ(loaded.used_data[id - firstCarriedId].item_no, id);
    }
    auto *previous = GetCommonItemData(MaxSavedItemId);
    common["records"].back()["item_no"] = MaxSavedItemId + 1;
    Write("menu/cfg7/comdat.cfg.json", "item_common", common);
    Index();
    EXPECT_EQ(GameItemDataManage.LoadData(), -1);
    EXPECT_EQ(GetCommonItemData(MaxSavedItemId), previous);
    EXPECT_STREQ(GetItemMessage(MaxSavedItemId), "Final test gun");
    balance::Load(directory / "defaults");
}

TEST_F(NativeGame, CatalogGrowsAttachmentStorageAndRollsBackBadFamily) {
    WriteItemTables();
    auto path = directory / "data/menu/cfg7";
    auto common = Json::parse(std::ifstream(path / "comdat.cfg.json"));
    auto attachments = Json::parse(std::ifstream(path / "atdat.cfg.json"));
    for (int i = 1; i <= 40; ++i) {
        auto record = common["records"][4];
        record["item_no"] = 430 + i;
        record["list_no"] = i;
        common["records"].push_back(record);
        auto stat = attachments["attachments"][0];
        stat["status"][0] = 100 + i;
        attachments["attachments"].push_back(stat);
    }
    attachments["count"] = 41;
    Write("menu/cfg7/comdat.cfg.json", "item_common", common);
    Write("menu/cfg7/atdat.cfg.json", "attachments", attachments);
    Index();
    ASSERT_NE(GameItemDataManage.LoadData(), -1);
    auto *original = GameItemDataManage.GetAttachData(470);
    ASSERT_NE(original, nullptr);
    EXPECT_EQ(original->status[0], 140);
    EXPECT_EQ(dc2::catalog::ItemIds().size(), 45u);
    EXPECT_EQ(dc2::catalog::ItemIds().back(), 470);
    attachments["count"] = 40;
    Write("menu/cfg7/atdat.cfg.json", "attachments", attachments);
    Index();
    EXPECT_EQ(GameItemDataManage.LoadData(), -1);
    ASSERT_EQ(original, GameItemDataManage.GetAttachData(470));
    EXPECT_EQ(original->status[0], 140);
}

TEST_F(NativeGame, CampaignRejectsReassignedIdsAndBrokenBuildUpLinks) {
    const char *src = std::getenv("DC2_GAME_SRC");
    if (!src) GTEST_SKIP();
    const auto path = directory / "data/menu/cfg7";
    std::filesystem::copy(std::filesystem::path(src).parent_path() / "gameplay/menu/cfg7", path,
                          std::filesystem::copy_options::recursive);
    Index();
    ASSERT_TRUE(dc2::catalog::LoadCampaign());
    auto *old = GetCommonItemData(1);
    ASSERT_NE(old, nullptr);
    auto common = Json::parse(std::ifstream(path / "comdat.cfg.json"));
    auto stats = Json::parse(std::ifstream(path / "wepdat.cfg.json"));
    auto invalid = common;
    invalid["records"][0]["type"] = 2;
    Write("menu/cfg7/comdat.cfg.json", "item_common", invalid);
    Index();
    EXPECT_FALSE(dc2::catalog::LoadCampaign());
    EXPECT_EQ(old, GetCommonItemData(1));
    Write("menu/cfg7/comdat.cfg.json", "item_common", common);
    stats["weapons"][0]["buildup_weapon"][0] = 500;
    Write("menu/cfg7/wepdat.cfg.json", "weapons", stats);
    Index();
    EXPECT_FALSE(dc2::catalog::LoadCampaign());
    EXPECT_EQ(old, GetCommonItemData(1));
}

TEST_F(NativeGame, SaveRejectsUnknownOrMismatchedItemsWithoutReplacingFile) {
    WriteItemTables();
    Index();
    ASSERT_NE(GameItemDataManage.LoadData(), -1);
    auto doc = std::make_unique<SaveDocument>();
    auto loaded = std::make_unique<SaveDocument>();
    auto &user = doc->image.save_data.user_data;
    auto &item = user.used_data[149];
    ASSERT_TRUE(item.CopyDataWeapon(11));
    const auto path = directory / "data/test.json";
    ASSERT_EQ(SaveSlotWrite(path, *doc, false), FilesResult::kWritten);
    ASSERT_EQ(SaveSlotRead(path, *loaded), SaveSlotState::Ready);
    item.item_no = 499;
    EXPECT_EQ(SaveSlotWrite(path, *doc, true), FilesResult::kFailed);
    EXPECT_EQ(SaveJsonRead(SaveJsonWrite(*doc), *loaded), SaveJsonError::BadValue);
    ASSERT_EQ(SaveSlotRead(path, *loaded), SaveSlotState::Ready);
    EXPECT_EQ(loaded->image.save_data.user_data.used_data[149].item_no, 11);
    const auto missing = SaveJsonWrite(*doc);
    std::ofstream(path, std::ios::binary) << missing;
    item.item_no = 11;
    EXPECT_EQ(SaveSlotWrite(path, *doc, true), FilesResult::kFailed);
    EXPECT_EQ(std::filesystem::file_size(path), missing.size());
    item.item_type = ITEM_DATA_MAX_GUN;
    EXPECT_FALSE(dc2::catalog::ValidInventory(*doc));
    item.item_type = ITEM_DATA_MAX_MELEE;
    item.item_no = 172;
    EXPECT_FALSE(dc2::catalog::ValidInventory(*doc));
    item.item_no = 11;
    user.aquarium.breed_tank[1] = item;
    EXPECT_FALSE(dc2::catalog::ValidInventory(*doc));
}


TEST_F(NativeGame, GameplayEventsRespectListenerScopeAndThread) {
    using namespace dc2::events;
    int calls = 0;
    auto count = [&](const Event &) noexcept { ++calls; };
    {
        Subscription listener(count);
        {
            LoadoutSetup startup;
            {
                LoadoutSetup defaults;
                Publish({.kind = Kind::EquipmentChanged});
            }
            Publish({.kind = Kind::ItemAcquired});
        }
        std::thread worker([] { Publish({.kind = Kind::FloorClear}); });
        worker.join();
        EXPECT_EQ(calls, 0);
        Publish({.kind = Kind::FloorClear});
        EXPECT_EQ(calls, 1);
    }
    Publish({.kind = Kind::FloorClear});
    EXPECT_EQ(calls, 1);
}

TEST_F(NativeGame, GameplayEventsAllowNestedRemovalAndRegistration) {
    using namespace dc2::events;
    std::optional<Subscription> pending, first, replacement;
    int removed = 0, added = 0, entered = 0;
    auto old = [&](const Event &) noexcept { ++removed; };
    auto later = [&](const Event &) noexcept { ++added; };
    auto callback = [&](const Event &event) noexcept {
        ++entered;
        if (event.kind == Kind::FloorEnter) {
            replacement.emplace(later);
            Publish({.kind = Kind::FloorClear});
        } else {
            pending.reset();
            first.reset();
        }
    };
    pending.emplace(old);
    first.emplace(callback);
    Publish({.kind = Kind::FloorEnter});
    EXPECT_EQ(entered, 2);
    EXPECT_EQ(removed, 0);
    EXPECT_EQ(added, 1);
    Publish({.kind = Kind::FloorExit});
    EXPECT_EQ(added, 2);
    replacement.reset();
}

TEST_F(NativeGame, GeoraModRegisteredEquipmentRoundTrip) {
    const char *src = std::getenv("DC2_GAME_SRC");
    if (!src) GTEST_SKIP() << "Set DC2_GAME_SRC";
    std::filesystem::copy(std::filesystem::path(src).parent_path() / "gameplay/menu/cfg7",
                          directory / "data/menu/cfg7", std::filesystem::copy_options::recursive);
    const auto root = directory / "GeoraMod";
    auto pack = [&](const char *name, const char *rows) {
        std::filesystem::create_directories(root / name);
        Json doc = {{"schema_version",1},{"metadata",{{"name",name},{"id",name},{"version","1"},
                    {"author","test"},{"description","registration"}}},{"items",Json::parse(rows)}};
        std::ofstream(root / name / "chronicle.gameplay.json") << doc;
    };
    pack("a", R"([
        {"id":32767,"key":"final","name":"Final","base":2,"attack":55,"whp":85,"abs":71},
        {"id":5001,"key":"arm","name":"Arm","base":145,"attack":72,"whp":88},
        {"id":5002,"key":"hat","name":"Hat","base":113,"defense":14},
        {"id":5003,"key":"bread","name":"Roll","base":268,"value":65,"starter":3}
    ])");
    pack("b", R"([
        {"id":5004,"key":"first","name":"First","base":1,"build_up":["a:final","b:other"]},
        {"id":5005,"key":"other","name":"Other","base":3}
    ])");
    pack("reuse", R"([{"id":32767,"key":"final","name":"Impostor","base":2}])");
    pack("invalid", R"([{"id":5010,"key":"bad","name":"Bad","base":113,"attack":9}])");
    auto mount = [&](Json order) {
        std::ofstream(root / "mods.json") << Json{{"schema_version",1},{"load_order",order}};
        Index();
        ASSERT_TRUE(dc2::catalog::LoadCampaign());
        ASSERT_TRUE(GameItemDataManage.LoadItemSystemMes(1));
    };
    balance::Load(directory);
    mount({"b","a","invalid","reuse"});
    ASSERT_EQ(dc2::catalog::RegisteredItems().size(), 6u);
    EXPECT_FALSE(GetCommonItemData(5010));
    EXPECT_STREQ(GetItemMessage(32767), "Final");
    ASSERT_NE(GetWeaponInfoData(5004), nullptr);
    EXPECT_EQ(GetWeaponInfoData(5004)->buildup_weapon[0], 32767);
    EXPECT_NE(GetWeaponInfoData(32767), GetWeaponInfoData(2));
    EXPECT_EQ(GetWeaponInfoData(32767)->status[0], 55);
    EXPECT_EQ(*GameItemDataManage.GetGuardData(5002), 14);
    EXPECT_EQ(GetItemInfoData(5003)->value[0], 65);
    EXPECT_EQ(GetRoboPartInfoData(5001)->attack, 72);
    ScopedGameSave save;
    auto &user = save.active->user_data;
    campaign::ResetProgress();
    campaign::GrantStarterItems(user);
    campaign::BindPlugins();
    campaign::GrantStarterItems(user);
    EXPECT_EQ(user.GetNumSameItem(5003), 3);
    auto &max = user.chara_data[0];
    auto &weapon = max.equip[CHARA_EQUIP_MELEE];
    ASSERT_TRUE(weapon.CopyDataWeapon(5004));
    ASSERT_TRUE(BuildUpWeaponTrans(&weapon, 32767));
    weapon.data.weapon.level = 7;
    weapon.data.weapon.abs.now = 22.5f;
    weapon.data.weapon.whp.now = 39;
    weapon.data.weapon.status[0] = 68;
    weapon.data.weapon.fusion_point = 13;
    auto &arm = user.robo_data.parts[ROBO_PART_ARM];
    ASSERT_TRUE(user.CopyGameData(&arm, 5001));
    arm.data.robopart.whp.now = 17;
    ASSERT_TRUE(user.CopyGameData(&max.equip[CHARA_EQUIP_HEAD], 5002));
    EXPECT_EQ(user.GetDefenceVol(0), max.defence + 14);
    ASSERT_TRUE(user.used_data[5].CopyDataWeapon(5004));
    auto doc = std::make_unique<SaveDocument>();
    doc->image.save_data.user_data = user;
    ASSERT_TRUE(dc2::catalog::ValidInventory(*doc));
    const auto original = SaveJsonWrite(*doc);
    mount({"b"});
    ASSERT_NE(GetWeaponInfoData(5004), nullptr);
    const std::atomic_bool cancel = false;
    auto review = datapacks::manager::Validate({.directory=root, .priority={"b"}}, datapacks::Base(), cancel);
    EXPECT_TRUE(review.complete && review.errors.empty());
    EXPECT_EQ(review.items.size(), 2u);
    EXPECT_TRUE(std::ranges::any_of(review.warnings, [](const auto &s){ return s.find("a:final") != s.npos; }));
    EXPECT_FALSE(GetWeaponInfoData(32767));
    EXPECT_EQ(GetWeaponInfoData(5004)->buildup_weapon[0], 5005);
    EXPECT_LE(GetWeaponInfoData(5004)->buildup_weapon[1], 0);
    ASSERT_EQ(SaveJsonRead(original, *doc), SaveJsonError::None);
    auto &loaded = doc->image.save_data.user_data;
    auto &equip = loaded.chara_data[0].equip;
    auto &part = loaded.robo_data.parts[ROBO_PART_ARM];
    EXPECT_EQ(equip[0].used_type, 0);
    EXPECT_EQ(part.used_type, 0);
    EXPECT_FALSE(BuildUpWeaponTrans(&loaded.used_data[5], 32767));
    EXPECT_EQ(loaded.used_data[5].item_no, 5004);
    EXPECT_EQ(Json::parse(doc->progress).at("georamod_held").size(), 4u);
    auto disabled = SaveJsonWrite(*doc);
    mount({"reuse","b"});
    ASSERT_EQ(SaveJsonRead(disabled, *doc), SaveJsonError::None);
    EXPECT_EQ(equip[0].used_type, 0);
    EXPECT_FALSE(BuildUpWeaponTrans(&loaded.used_data[5], 32767));
    EXPECT_EQ(loaded.used_data[5].item_no, 5004);
    ASSERT_TRUE(user.CopyGameData(&equip[CHARA_EQUIP_HEAD], 114));
    auto occupied = SaveJsonWrite(*doc);
    for (auto &item : loaded.used_data) ASSERT_TRUE(item.CopyDataWeapon(1));
    const auto full = SaveJsonWrite(*doc);
    mount({"a","b"});
    ASSERT_EQ(SaveJsonRead(full, *doc), SaveJsonError::None);
    EXPECT_EQ(Json::parse(doc->progress).at("georamod_held").size(), 2u);
    EXPECT_EQ(equip[0].item_no, 32767);
    EXPECT_EQ(part.item_no, 5001);
    EXPECT_EQ(equip[CHARA_EQUIP_HEAD].item_no, 114);
    for (auto &item : loaded.used_data) EXPECT_EQ(item.item_no, 1);
    ASSERT_EQ(SaveJsonRead(occupied, *doc), SaveJsonError::None);
    EXPECT_EQ(loaded.GetNumSameItem(5002), 1);
    EXPECT_EQ(loaded.GetNumSameItem(5003), 3);
    EXPECT_EQ(equip[CHARA_EQUIP_HEAD].item_no, 114);
    EXPECT_FALSE(Json::parse(doc->progress).contains("georamod_held"));
    ASSERT_EQ(SaveJsonRead(disabled, *doc), SaveJsonError::None);
    EXPECT_EQ(equip[CHARA_EQUIP_HEAD].item_no, 5002);
    EXPECT_EQ(equip[0].data.weapon.level, 7);
    EXPECT_EQ(equip[0].data.weapon.abs.now, 22.5f);
    EXPECT_EQ(equip[0].data.weapon.whp.now, 39);
    EXPECT_EQ(equip[0].data.weapon.status[0], 68);
    EXPECT_EQ(equip[0].data.weapon.fusion_point, 13);
    EXPECT_EQ(part.data.robopart.whp.now, 17);
    EXPECT_EQ(GetWeaponInfoData(5004)->buildup_weapon[0], 32767);
    EXPECT_EQ(SaveJsonWrite(*doc), original);
    ASSERT_TRUE(loaded.used_data[12].CopyDataGiftBox(304));
    loaded.used_data[12].data.giftbox.item_no[0] = 5003;
    ASSERT_TRUE(loaded.used_data[13].CopyDataAttach(ITEM_ID_SPECTOL));
    loaded.used_data[13].data.attach.spectol_item_no = 32767;
    ASSERT_TRUE(user.CopyGameData(&loaded.chara_data[0].active_item[0], 5003));
    const auto nested = SaveJsonWrite(*doc);
    mount(Json::array());
    ASSERT_EQ(SaveJsonRead(nested, *doc), SaveJsonError::None);
    EXPECT_FALSE(loaded.used_data[12].used_type);
    EXPECT_FALSE(loaded.used_data[13].used_type);
    EXPECT_FALSE(loaded.chara_data[0].active_item[0].used_type);
    const auto no_mods = SaveJsonWrite(*doc);
    mount({"b","a"});
    ASSERT_EQ(SaveJsonRead(no_mods, *doc), SaveJsonError::None);
    EXPECT_EQ(SaveJsonWrite(*doc), nested);
    campaign::ResetProgress();
}

// The offscreen harness supplies an actual newly created slot in a temporary
// stage. Use the native serializer for every change, including the disabled save.
TEST_F(NativeGame, GeoraModForgeCampaign) {
    const char *path = std::getenv("DC2_TEST_FORGE_SEED");
    const char *src = std::getenv("DC2_GAME_SRC");
    if (!path || !src) GTEST_SKIP() << "Run test_registered_items.py";
    const std::filesystem::path seed(path);
    const auto fixture = seed.parent_path();
    std::filesystem::copy(std::filesystem::path(src).parent_path() / "gameplay/menu/cfg7",
                          directory / "data/menu/cfg7", std::filesystem::copy_options::recursive);
    std::filesystem::copy(fixture / "GeoraMod", directory / "GeoraMod", std::filesystem::copy_options::recursive);
    auto mount = [&](bool enabled) {
        Json order = Json::array();
        if (enabled) order.push_back("forge");
        std::ofstream(directory / "GeoraMod/mods.json") << Json{{"schema_version",1},{"load_order",order}};
        Index();
        ASSERT_TRUE(dc2::catalog::LoadCampaign());
        ASSERT_TRUE(GameItemDataManage.LoadItemSystemMes(1));
    };
    balance::Load(directory);
    mount(true);
    ScopedGameSave save;
    auto doc = std::make_unique<SaveDocument>();
    ASSERT_EQ(SaveSlotRead(seed,*doc), SaveSlotState::Ready);
    auto &user = doc->image.save_data.user_data;
    for (auto &item : user.used_data) {
        if (item.item_no == 5100 || item.item_no == 5102) ASSERT_TRUE(dc2::gameplay::Equip(user,0,item));
        else if (item.item_no == 5103) ASSERT_TRUE(dc2::gameplay::Equip(user,USER_CHARA_ROBO,item));
    }
    auto &weapon = user.chara_data[0].equip[0];
    ASSERT_EQ(weapon.item_no,5100);
    ASSERT_EQ(user.chara_data[0].equip[2].item_no,5102);
    ASSERT_EQ(user.robo_data.parts[0].item_no,5103);
    weapon.data.weapon.level = 5;
    weapon.data.weapon.abs.now = 17.5f;
    auto cycle = [&](const char *name, bool enabled) {
        auto file = fixture / name;
        ASSERT_EQ(SaveSlotWrite(file,*doc,false), FilesResult::kWritten);
        mount(enabled);
        ASSERT_EQ(SaveSlotRead(file,*doc), SaveSlotState::Ready);
    };
    cycle("equipped.json",false);
    EXPECT_EQ(weapon.item_no,0);
    EXPECT_EQ(user.chara_data[0].equip[2].item_no,0);
    EXPECT_EQ(user.robo_data.parts[0].item_no,0);
    cycle("disabled.json",true);
    EXPECT_EQ(weapon.item_no,5100);
    EXPECT_EQ(weapon.data.weapon.level,5);
    EXPECT_EQ(weapon.data.weapon.abs.now,17.5f);
    EXPECT_EQ(user.chara_data[0].equip[2].item_no,5102);
    EXPECT_EQ(user.robo_data.parts[0].item_no,5103);
    EXPECT_EQ(user.GetNumSameItem(5104),3);
    cycle("restored.json",true);
}

TEST_F(NativeGame, GeoraModTransactions) {
    const char *profile = std::getenv("DC2_TEST_CAMPAIGN_PLUGINS");
    const char *src = std::getenv("DC2_GAME_SRC");
    if (!profile || !src) GTEST_SKIP() << "Run test_plugin_campaign.py";
    const auto mods = directory / "GeoraMod";
    for (const char *id : {"transaction_probe", "other"}) {
        std::filesystem::create_directories(mods / id);
        const int number = std::string_view(id) == "other" ? 5112 : 5111;
        std::ofstream(mods / id / "chronicle.gameplay.json")
            << Json{{"schema_version",1},{"metadata",{{"id",id},{"name",id},{"version","1"},
                    {"author","test"},{"description","commands"}}},{"items",Json::array({
                        {{"id",number},{"key","roll"},{"name","Roll"},{"base",268}}})}};
    }
    std::ofstream(mods / "mods.json") << R"({"schema_version":1,"load_order":["transaction_probe","other"]})";
    std::filesystem::copy(std::filesystem::path(src).parent_path() / "gameplay/menu/cfg7",
                          directory / "data/menu/cfg7", std::filesystem::copy_options::recursive);
    Index();
    balance::Load(directory);
    ASSERT_TRUE(dc2::catalog::LoadCampaign());
    ASSERT_TRUE(GameItemDataManage.LoadItemSystemMes(1));
    ScopedGameSave save;
    auto &user = save.active->user_data;
    namespace p = dc2::plugins;
    using Kind = dc2::events::Kind;
    struct Cleanup { ~Cleanup() { p::Shutdown(); } } cleanup;
    auto relay = [](const dc2::events::Event &ev) noexcept { p::Observe(ev); };
    dc2::events::Subscription forward(relay);
    for (auto pack : {"denied", "dll", "wasm"}) {
        SCOPED_TRACE(pack);
        p::Start(std::filesystem::path(profile) / pack);
        ASSERT_EQ(p::Report().size(), 1u);
        ASSERT_TRUE(p::Report().front().loaded) << p::Report().front().detail;
        p::RestoreCampaign("{}");
        ASSERT_TRUE(user.CopyGameData(&user.used_data[0], 2));
        auto &equipped = user.chara_data[0].equip[0];
        ASSERT_TRUE(user.CopyGameData(&equipped, 1));
        const int before = user.GetNumSameItem(ITEM_ID_GUN_REPAIR);
        p::Enter(true);
        auto send = [](int n) { p::Observe({.kind = Kind::FloorClear, .level = n}); };
        send(1);
        if (std::string_view(pack) == "denied") {
            send(5);
            send(10);
            EXPECT_FALSE(p::PendingRewards());
            p::Leave();
            auto record = Json::parse(p::SnapshotCampaign("{}"));
            EXPECT_EQ(record["georamod"]["transaction_probe"]["words"][1], 3);
            continue;
        }
        ASSERT_TRUE(p::PendingRewards());
        send(2); // duplicate
        EXPECT_EQ(user.GetNumSameItem(ITEM_ID_GUN_REPAIR), before);
        p::Flush(user);
        p::Flush(user);
        EXPECT_EQ(user.GetNumSameItem(ITEM_ID_GUN_REPAIR), before + 2);
        send(3); // insufficient quantity, no partial payment
        p::Flush(user);
        EXPECT_EQ(user.GetNumSameItem(ITEM_ID_GUN_REPAIR), before + 2);
        send(4);
        send(5);
        p::Flush(user);
        EXPECT_EQ(user.GetNumSameItem(ITEM_ID_GUN_REPAIR), before + 1);
        EXPECT_EQ(equipped.item_no, 2);
        EXPECT_EQ(user.used_data[0].item_no, 1);
        send(6); // wrong character
        send(7); // malformed slot
        send(8); // unsupported item
        send(9); // bag changed while queued
        ASSERT_TRUE(user.CopyGameData(&user.used_data[0], 3));
        p::Flush(user);
        EXPECT_EQ(equipped.item_no, 2);
        EXPECT_EQ(user.used_data[0].item_no, 3);
        const int rolls = user.GetNumSameItem(5111);
        send(10);
        send(11);
        p::Flush(user);
        EXPECT_EQ(user.GetNumSameItem(5111), rolls + 1);
        EXPECT_EQ(user.GetNumSameItem(5112), 0);
        send(12);
        EXPECT_TRUE(p::PendingRewards());
        p::Retire();
        p::Leave();
        p::Flush(user);
        EXPECT_FALSE(p::PendingRewards());
        EXPECT_EQ(user.GetNumSameItem(ITEM_ID_GUN_REPAIR), before + 1);
        auto record = Json::parse(p::SnapshotCampaign("{}"));
        const auto results = Json::array({4, 0, 3, 0, 3, 1, 1, 12});
        EXPECT_EQ(record["georamod"]["transaction_probe"]["words"], results);
    }
}

// Only the isolated DLL runner supplies this profile. Never load a user's plugins in tests.
class NativePluginIntegration : public NativeGame {};
TEST_F(NativePluginIntegration, DeferredRewards) {
    const auto *profile = std::getenv("DC2_TEST_NATIVE_PLUGINS");
    const auto *src = std::getenv("DC2_GAME_SRC");
    if (!profile || !src) GTEST_SKIP();
    std::filesystem::copy(std::filesystem::path(src).parent_path() / "gameplay/menu/cfg7",
                          directory / "data/menu/cfg7", std::filesystem::copy_options::recursive);
    Index();
    balance::Load(directory);
    ASSERT_TRUE(dc2::catalog::LoadCampaign());
    ASSERT_TRUE(GameItemDataManage.LoadItemSystemMes(1));
    ScopedGameSave save;
    auto &user = save.active->user_data;
    namespace plugins = dc2::plugins;
    using namespace dc2::events;
    auto forward = [](const Event &event) noexcept { plugins::Observe(event); };
    Subscription listener(forward);
    struct Cleanup { ~Cleanup() { plugins::Shutdown(); } } cleanup;
    const auto count = [&]() { return user.GetNumSameItem(ITEM_ID_GUN_REPAIR); };
    const auto before = count();
    for (auto variant : {"readonly", "writer"}) {
        plugins::Start(std::filesystem::path(profile) / variant);
        ASSERT_EQ(plugins::Report().size(), 1u);
        ASSERT_TRUE(plugins::Report()[0].loaded) << plugins::Report()[0].detail;
        plugins::Enter(true);
        Publish({.kind=Kind::FloorEnter});
        Publish({.kind=Kind::MonsterDefeated});
        Publish({.kind=Kind::FloorClear, .level=1});
        Publish({.kind=Kind::FloorClear, .level=2});
        EXPECT_FALSE(plugins::PendingRewards());
        Publish({.kind=Kind::FloorClear});
        EXPECT_EQ(count(), before);
        if (std::string_view(variant) == "readonly") {
            EXPECT_FALSE(plugins::PendingRewards());
            plugins::Flush(user);
            EXPECT_EQ(count(), before);
        }
    }
    ASSERT_TRUE(plugins::PendingRewards());
    plugins::Flush(user);
    EXPECT_FALSE(plugins::PendingRewards());
    plugins::Flush(user);
    EXPECT_EQ(count(), before + 1);
    Publish({.kind=Kind::MonsterDefeated, .credited=true});
    plugins::Flush(user);
    EXPECT_EQ(count(), before + 2);
    for (int i=0; i<65; ++i) Publish({.kind=Kind::FloorClear});
    plugins::Retire();
    Publish({.kind=Kind::FloorClear});
    plugins::Enter(false);
    plugins::Flush(user);
    EXPECT_EQ(count(), before + 2);
    for (int i=0; i<MainBagSlots; ++i) ASSERT_TRUE(user.CopyGameData(&user.used_data[i], 1));
    const auto full = count();
    Publish({.kind=Kind::FloorClear});
    plugins::Flush(user);
    EXPECT_EQ(count(), full);
    EXPECT_FALSE(plugins::PendingRewards());
}

// Explicit fixtures only. Never look for executable mods in a player's profile.
TEST_F(NativeGame, GeoraModEvaluation) {
    const char *path = std::getenv("DC2_TEST_WASM");
    if (!path) GTEST_SKIP();
    namespace p = dc2::plugins;
    using namespace dc2::events;
    struct Cleanup { ~Cleanup() { p::Shutdown(); } } cleanup;
    p::Start(path);
    const auto &rows = p::Report();
    ASSERT_FALSE(rows.empty());
    ASSERT_TRUE(rows.front().loaded) << rows.front().detail;
    if (!rows.front().settings.empty()) {
        auto edits = rows.front().settings;
        edits.front().Change(1);
        p::SaveSettings(0, edits);
    }
    p::Enter(true);
    static_assert(int(Kind::ActorRetired) + 1 == 38);
    for (int n=0; n<1000; ++n) {
        p::BeginTick();
        for (int k=0; k<=int(Kind::ActorRetired); ++k)
            p::Observe({.kind=Kind(k), .generation=UINT64_C(0x1234567812345678)});
    }
    p::Leave();
    EXPECT_TRUE(rows.front().loaded) << rows.front().detail;
    EXPECT_EQ(rows.front().events, 38002u);
    for (const auto &row : rows)
        std::printf("R13 %s %s active=%d count=%llu ns=%llu peak=%llu\n",
            row.id.c_str(),row.detail.c_str(),int(row.loaded),(unsigned long long)row.events,
            (unsigned long long)row.total_ns,(unsigned long long)row.peak_ns);
}

// Drive only the test harness's approved heatmap observers. Compare every
// persisted word against the copied events after each mode, including reloads.
TEST_F(NativeGame, WasmCampaign) {
    const char *path = std::getenv("DC2_WASM_CAMPAIGN");
    if (!path) GTEST_SKIP();
    namespace p = dc2::plugins;
    using namespace dc2::events;
    using Clock = std::chrono::steady_clock;
    const std::filesystem::path root(path);
    auto read = [&](const char *name) { return nlohmann::json::parse(std::ifstream(root / name)); };
    const auto spec = read("workload.json");
    const unsigned modes = spec.at("modes"), width = spec.at("width"), limit = spec.at("limit");
    std::mt19937 rng(spec.at("seed").get<unsigned>());
    ASSERT_TRUE(modes && modes <= 100 && width && width <= 64 && limit <= 1);
    const auto count = spec.at("count").get<unsigned>();
    ASSERT_TRUE(count && count <= 32);
    auto expected = read("georamod-wasm-state.json");
    std::vector<int64_t> times;
    unsigned events = 0;
    struct Cleanup { ~Cleanup() { p::Shutdown(); } } cleanup;
    for (unsigned mode = 0; mode < modes; ++mode) {
        if (mode % 5 == 0) p::Start(root);
        const auto &rows = p::Report();
        ASSERT_EQ(rows.size(), count);
        for (const auto &r : rows) {
            ASSERT_TRUE(r.loaded && r.wasm) << r.id << " " << r.detail;
            ASSERT_EQ(r.settings.size(), 3u);
            const auto &prefs = spec.at("expected").at(r.id);
            for (unsigned k = 0; k < 3; ++k) ASSERT_EQ(r.settings[k].value, prefs.at(k).get<int>());
        }
        p::Enter(mode % 2 == 0);
        std::array<uint32_t, 8> delta{};
        std::array<unsigned, 3> thresholds{};
        for (unsigned tick = 0; tick < 60; ++tick) {
            std::array<Event, 64> batch{};
            unsigned size = 1 + rng() % width;
            if (!tick) size = width;
            for (unsigned i = 0; i < size; ++i) {
                auto &e = batch[i];
                e.kind = Kind(rng() % 38);
                e.amount = rng() % 4096;
                e.generation = (uint64_t(mode) << 32) | rng();
                e.credited = rng() % 2;
                e.level = int(rng() % 100);
                e.stage = int(rng() % 8);
                e.item = int(rng() % 512);
                const unsigned kind = unsigned(e.kind) + 1;
                ++delta[0];
                delta[1] += uint32_t(e.generation);
                delta[2] += kind + unsigned(e.amount);
                delta[3] += e.stage;
                delta[5] += e.credited;
                delta[7] += e.level;
                for (unsigned k=0; k<3; ++k) thresholds[k] += kind > k*10;
            }
            const auto start = Clock::now();
            p::BeginTick();
            for (unsigned i=0; i<size; ++i) p::Observe(batch[i]);
            times.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count());
            events += size;
            ASSERT_FALSE(p::PendingRewards());
        }
        if (mode == 1 && count == 1) {
            // Simulate a Windows reader that temporarily denies file replacement.
            std::ifstream reader(root / "georamod-wasm-state.json", std::ios::binary);
            ASSERT_TRUE(reader);
            std::jthread release([file=std::move(reader)]() mutable {
                std::this_thread::sleep_for(std::chrono::milliseconds(15));
                file.close();
            });
            p::Leave();
        } else p::Leave();
        delta[4] = 1;
        for (unsigned i=0; i<count; ++i) {
            const auto &r = rows[i];
            if (limit && i == 0) {
                ASSERT_FALSE(r.loaded);
                ASSERT_EQ(r.detail, "Wasm tick limit");
                continue;
            }
            ASSERT_TRUE(r.loaded) << r.id << " " << r.detail;
            auto change = delta;
            change[2] *= r.settings[0].value;
            change[5] *= r.settings[1].value;
            change[6] = thresholds.at(r.settings[2].value);
            auto &words = expected.at(r.id);
            for (unsigned k=0; k<8; ++k) words[k] = words.at(k).get<uint32_t>() + change[k];
        }
        ASSERT_TRUE(read("georamod-wasm-state.json") == expected) << "mode " << mode;
    }
    if (count == 1 && !limit) {
        p::Enter(true);
        auto edited = expected;
        edited["external"] = {1,2,3,4,5,6,7,8};
        std::ofstream(root / "georamod-wasm-state.json") << edited;
        p::Leave();
        ASSERT_TRUE(read("georamod-wasm-state.json") == edited);
    }
    std::sort(times.begin(), times.end());
    std::ofstream(root / "timing.json") << nlohmann::json{
        {"ticks", times.size()}, {"events", events}, {"median_ns", times[times.size()/2]},
        {"p95_ns", times[times.size()*95/100]}, {"p99_ns", times[times.size()*99/100]},
        {"max_ns", times.back()}};
}

TEST_F(NativeGame, GeoraModVisitorCampaign) {
    using namespace dc2::packs;
    const char *src = std::getenv("DC2_GAME_SRC");
    const char *pack = std::getenv("DC2_TEST_VISITORS");
    if (!src || !pack)
        GTEST_SKIP() << "Set DC2_TEST_VISITORS to SDK examples/porters";
    std::filesystem::copy(std::filesystem::path(src).parent_path() / "gameplay/menu/cfg7", directory / "data/menu/cfg7",
                          std::filesystem::copy_options::recursive);
    std::filesystem::create_directories(directory / "GeoraMod");
    std::filesystem::copy(pack, directory / "GeoraMod/porters", std::filesystem::copy_options::recursive);
    auto mount = [&](bool on) {
        std::ofstream(directory / "GeoraMod/mods.json")
            << Json{{"schema_version", 1}, {"load_order", on ? Json::array({"porters"}) : Json::array()}};
        Index();
        ASSERT_TRUE(dc2::catalog::LoadCampaign());
        ASSERT_TRUE(GameItemDataManage.LoadItemSystemMes(1));
    };
    balance::Load(directory);
    mount(true);
    ScopedGameSave save;
    auto doc = std::make_unique<SaveDocument>();
    auto &user = doc->image.save_data.user_data;
    ASSERT_TRUE(Active().npcs.contains("porters:porter"));
    const auto n = Active().npcs.at("porters:porter");
    EXPECT_TRUE(n.places[0].Matches("m01", 2, 23));
    EXPECT_FALSE(n.places[0].Matches("m01", 8, 12));
    EXPECT_TRUE(n.places[1].Matches("s02", 8, 6));
    EXPECT_FALSE(n.places[1].Matches("s02", 8, 20));
    dc2::mods::Restore("{}");
    auto accept = n.pages.at("start").choices[0], claim = n.pages.at("ready").choices[0];
    ASSERT_TRUE(Choose(n, accept, &user));
    EXPECT_FALSE(Choose(n, claim, &user));
    Observe({.kind = dc2::events::Kind::MonsterDefeated, .credited = true});
    Observe({.kind = dc2::events::Kind::FloorClear});
    EXPECT_EQ(Status(n).count, 1);
    doc->progress = dc2::mods::Snapshot("{}");
    auto cycle = [&](bool enabled, const char *name) {
        auto path = directory / name;
        ASSERT_EQ(SaveSlotWrite(path, *doc, false), FilesResult::kWritten);
        mount(enabled);
        ASSERT_EQ(SaveSlotRead(path, *doc), SaveSlotState::Ready);
        dc2::mods::Restore(doc->progress);
        doc->progress = dc2::mods::Snapshot(doc->progress);
    };
    cycle(false, "off.json");
    EXPECT_TRUE(Active().npcs.empty());
    Observe({.kind = dc2::events::Kind::FloorClear});
    cycle(true, "back.json");
    ASSERT_EQ(Status(n).count, 1);
    Observe({.kind = dc2::events::Kind::FloorClear});
    ASSERT_EQ(Status(n).stage, Stage::Ready);
    for (int i = 0; i < MainBagSlots; ++i)
        ASSERT_TRUE(user.CopyGameData(&user.used_data[i], 1));
    EXPECT_FALSE(Choose(n, claim, &user));
    EXPECT_EQ(Status(n).stage, Stage::Ready);
    user.used_data[0].Init();
    ASSERT_TRUE(Choose(n, claim, &user));
    EXPECT_EQ(user.GetNumSameItem(n.reward), n.quantity);
    doc->progress = dc2::mods::Snapshot(doc->progress);
    cycle(true, "paid.json");
    EXPECT_EQ(Status(n).stage, Stage::Claimed);
    EXPECT_FALSE(Choose(n, claim, &user));
    EXPECT_EQ(user.GetNumSameItem(n.reward), n.quantity);
    const std::string future = R"({"georamod_quests":{"porters:porter":{"version":2}}})";
    dc2::mods::Restore(future);
    EXPECT_FALSE(Choose(n, accept, &user));
    EXPECT_EQ(dc2::mods::Snapshot(future), future);
    dc2::mods::Restore("{}");
}

TEST_F(NativeGame, BatchCraftAndBulkSaleUseActualCampaignItems) {
    const char *src = std::getenv("DC2_GAME_SRC");
    if (!src) GTEST_SKIP();
    std::filesystem::copy(std::filesystem::path(src).parent_path() / "gameplay/menu/cfg7",
                          directory / "data/menu/cfg7", std::filesystem::copy_options::recursive);
    Index();
    balance::Load(directory);
    ASSERT_TRUE(dc2::catalog::LoadCampaign());
    ASSERT_TRUE(GameItemDataManage.LoadItemSystemMes(1));
    ScopedGameSave save;
    auto &user = save.active->user_data;
    using namespace dc2::gameplay;
    constexpr int turkey = 10, log = 210, scrap = 224;
    INVENT_MATERIAL materials[] = {{log, 3}, {scrap, 3}};
    INVENT_MATERIAL_LIST recipe{materials, 2};
    ASSERT_EQ(AddToBag(user, log, 12), 12);
    ASSERT_EQ(AddToBag(user, scrap, 10), 10);
    int first = -1;
    EXPECT_EQ(CraftLimit(user, turkey, recipe), 3);
    EXPECT_EQ(Craft(user, turkey, recipe, 4, first), CraftResult::MissingMaterials);
    EXPECT_EQ(user.GetNumSameItem(log), 12);
    EXPECT_EQ(user.GetNumSameItem(scrap), 10);
    EXPECT_EQ(user.GetNumSameItem(turkey), 0);
    ASSERT_EQ(Craft(user, turkey, recipe, 3, first), CraftResult::Made);
    ASSERT_EQ(first, 2);
    for (int i = first; i < first + 3; ++i) {
        EXPECT_EQ(user.used_data[i].item_no, turkey);
        EXPECT_EQ(user.used_data[i].GetNum(), 1);
    }
    EXPECT_EQ(user.GetNumSameItem(log), 3);
    EXPECT_EQ(user.GetNumSameItem(scrap), 1);
    EXPECT_EQ(CraftLimit(user, turkey, recipe), 0);

    CShop shop;
    shop.price[log].sell = 25;
    shop.price[turkey].sell = 100;
    user.money = 200;
    bulk_sale::Cart cart;
    EXPECT_FALSE(cart.Toggle(user, shop, 1)); // Unpriced scrap.
    EXPECT_FALSE(cart.Toggle(user, shop, MainBagSlots));
    ASSERT_TRUE(cart.Toggle(user, shop, 0));
    cart.Adjust(-1);
    ASSERT_TRUE(cart.Toggle(user, shop, first));
    ASSERT_TRUE(cart.Toggle(user, shop, first + 2));
    ASSERT_TRUE(cart.Toggle(user, shop, first + 2)); // Unmark one of two identical weapons.
    EXPECT_EQ(cart.Total(), 150);
    user.money = 999900;
    EXPECT_FALSE(cart.Commit(user, shop));
    EXPECT_EQ(user.money, 999900);
    user.money = 200;
    shop.price[turkey].sell = 50;
    EXPECT_FALSE(cart.Commit(user, shop));
    shop.price[turkey].sell = 100;
    std::swap(user.used_data[1], user.used_data[first]);
    EXPECT_FALSE(cart.Commit(user, shop));
    std::swap(user.used_data[1], user.used_data[first]);
    EXPECT_EQ(user.GetNumSameItem(log), 3);
    EXPECT_EQ(user.GetNumSameItem(turkey), 3);
    ASSERT_TRUE(cart.Commit(user, shop));
    EXPECT_FALSE(cart.Commit(user, shop));
    EXPECT_EQ(user.money, 350);
    EXPECT_EQ(user.GetNumSameItem(log), 1);
    EXPECT_EQ(user.GetNumSameItem(turkey), 2);
    EXPECT_LE(user.used_data[first].item_no, 0);
    EXPECT_EQ(user.used_data[first + 2].item_no, turkey);

    auto doc = std::make_unique<SaveDocument>();
    doc->image.save_data.user_data = user;
    auto loaded = std::make_unique<SaveDocument>();
    ASSERT_EQ(SaveJsonRead(SaveJsonWrite(*doc), *loaded), SaveJsonError::None);
    auto &copy = loaded->image.save_data.user_data;
    EXPECT_EQ(copy.money, 350);
    EXPECT_EQ(copy.GetNumSameItem(turkey), 2);
    EXPECT_EQ(copy.GetNumSameItem(log), 1);

    // A full bag cannot consume ingredients unless every result fits.
    ASSERT_EQ(AddToBag(user, log, 5), 5);
    ASSERT_EQ(AddToBag(user, scrap, 5), 5);
    for (int i = 2; i < MainBagSlots; ++i) ASSERT_TRUE(user.CopyGameData(&user.used_data[i], 1));
    EXPECT_EQ(Craft(user, turkey, recipe, 1, first), CraftResult::NoSpace);
    EXPECT_EQ(user.GetNumSameItem(log), 6);
    EXPECT_EQ(user.GetNumSameItem(scrap), 6);
    EXPECT_EQ(CraftLimit(user, turkey, recipe), 2);
    ASSERT_EQ(Craft(user, turkey, recipe, 2, first), CraftResult::Made);
    EXPECT_EQ(first, 0);
    EXPECT_EQ(user.GetNumSameItem(turkey), 2);
    EXPECT_EQ(user.GetNumSameItem(scrap), 0);
    EXPECT_EQ(user.GetNumSameItem(log), 0);

    // Stackable output merges into a partial stack even with no vacant slot.
    for (int i = 2; i < 5; ++i) user.used_data[i].Init();
    constexpr int flame = 175;
    ASSERT_EQ(AddToBag(user, flame, 2), 2);
    ASSERT_EQ(AddToBag(user, log, 9), 9);
    ASSERT_EQ(AddToBag(user, scrap, 9), 9);
    EXPECT_EQ(Craft(user, flame, recipe, 2, first), CraftResult::Made);
    EXPECT_EQ(first, 2);
    EXPECT_EQ(user.used_data[2].GetNum(), 4);
    EXPECT_EQ(user.GetNumSameItem(log), 3);
    EXPECT_EQ(user.GetNumSameItem(scrap), 3);
}

TEST_F(NativeGame, GameplayServicesBagEquipmentAndClaims) {
    const char *src = std::getenv("DC2_GAME_SRC");
    if (!src) GTEST_SKIP();
    std::filesystem::copy(std::filesystem::path(src).parent_path() / "gameplay/menu/cfg7",
                          directory / "data/menu/cfg7", std::filesystem::copy_options::recursive);
    Index();
    balance::Load(directory);
    ASSERT_TRUE(dc2::catalog::LoadCampaign());
    ASSERT_TRUE(GameItemDataManage.LoadItemSystemMes(1));
    ScopedGameSave save;
    auto &user = save.active->user_data;
    using dc2::events::Kind;
    std::map<Kind, int> seen;
    bool released = false;
    dc2::events::Event equipment{}, acquired{}, collected{};
    auto watch = [&](const dc2::events::Event &event) noexcept {
        ++seen[event.kind];
        if (event.kind == Kind::EquipmentChanged) equipment = event;
        if (event.kind == Kind::ItemAcquired) acquired = event;
        if (event.kind == Kind::ExpeditionCollected) {
            released = party::Role(user.party_chara[3]) == party::Free;
            collected = event;
        }
    };
    dc2::events::Subscription listener(watch);
    for (int flag : {0, 1}) {
        save.active->SetBitFlag(SAVE_FLAG_ITEM_BOARD_EXPANDED, flag);
        EXPECT_EQ(user.GetItemBoardMaxNum(ITEM_BOARD_MAIN), 240);
        EXPECT_EQ(user.GetItemBoardOverNum(), 6);
    }
    EXPECT_EQ(dc2::gameplay::Capacity(user, -1, 1), 0);
    CGameDataUsed weapon;
    ASSERT_TRUE(user.CopyGameData(&weapon, 1));
    ASSERT_FALSE(user.SetChrEquip(USER_CHARA_MONICA, &weapon));
    ASSERT_TRUE(user.SetChrEquip(USER_CHARA_MAX, &weapon));
    ASSERT_TRUE(user.CopyGameData(&weapon, 2));
    ASSERT_TRUE(user.SetChrEquip(USER_CHARA_MAX, &weapon));
    EXPECT_EQ(weapon.item_no, 1);
    ASSERT_TRUE(user.CopyGameData(&weapon, ITEM_ID_LAMBS_SWORD));
    ASSERT_TRUE(user.SetChrEquip(USER_CHARA_MONICA, &weapon));
    ASSERT_TRUE(user.CopyGameData(&weapon, ITEM_ID_DRUM_CAN_BODY));
    ASSERT_TRUE(user.SetChrEquip(USER_CHARA_ROBO, &weapon));
    EXPECT_EQ(seen[Kind::EquipmentChanged], 4);
    EXPECT_EQ(equipment.item, ITEM_ID_DRUM_CAN_BODY);
    EXPECT_EQ(equipment.character, USER_CHARA_ROBO);
    user.SetPartyCharaStatus(1, PARTY_CHARA_STATUS_IN_PARTY);
    user.SetPartyCharaStatus(4, PARTY_CHARA_STATUS_JOINED);
    ASSERT_TRUE(party::Assign(user, 4, party::Treasure));
    for (int i = 1; i <= 3; ++i) {
        auto area = std::make_unique<DNG_BATTLE_AREA>();
        ASSERT_TRUE(dc2::gameplay::CreditFloor(*area, &user));
        EXPECT_FALSE(dc2::gameplay::CreditFloor(*area, &user));
        EXPECT_FLOAT_EQ(dc2::gameplay::PickupAbs(&user, 100), 100 + 2 * i);
    }
    EXPECT_EQ(seen[Kind::FloorClear], 3);
    user.party_chara[3].unk_6[4] = 0;
    for (int i = 0; i < MainBagSlots - 1; ++i) ASSERT_TRUE(user.CopyGameData(&user.used_data[i], 1));
    auto &last = user.used_data[MainBagSlots - 1];
    ASSERT_EQ(dc2::gameplay::Capacity(user, 3, 2), 1);
    EXPECT_FALSE(dc2::gameplay::GrantReward(user, 3, 2));
    EXPECT_LE(last.item_no, 0);
    ASSERT_TRUE(dc2::gameplay::GrantReward(user, 3, 1));
    ASSERT_FALSE(dc2::gameplay::CollectExpedition(user, 4, 0));
    EXPECT_EQ(seen[Kind::RewardGranted], 1);
    EXPECT_EQ(seen[Kind::ExpeditionCollected], 0);
    EXPECT_EQ(last.item_no, 3);
    last.Init();
    ASSERT_TRUE(dc2::gameplay::CollectExpedition(user, 4, 0));
    EXPECT_FALSE(dc2::gameplay::CollectExpedition(user, 4, 0));
    EXPECT_EQ(last.item_no, party::RewardAt(party::Treasure, 0)->item);
    ASSERT_TRUE(user.CopyGameData(&user.used_data[BagSlots - 1], 3));
    auto doc = std::make_unique<SaveDocument>();
    doc->image.save_data.user_data = user;
    auto loaded = std::make_unique<SaveDocument>();
    ASSERT_EQ(SaveJsonRead(SaveJsonWrite(*doc), *loaded), SaveJsonError::None);
    auto &copy = loaded->image.save_data.user_data;
    EXPECT_EQ(copy.used_data[MainBagSlots - 1].item_no, last.item_no);
    EXPECT_EQ(copy.used_data[BagSlots - 1].item_no, 3);
    EXPECT_EQ(copy.chara_data[USER_CHARA_MAX].equip[0].item_no, 2);
    EXPECT_FALSE(dc2::gameplay::CollectExpedition(copy, 4, 0));
    EXPECT_EQ(dc2::gameplay::Remove(user, 3, 1), 1);
    EXPECT_LE(user.used_data[BagSlots - 1].item_no, 0);
    last.Init();
    constexpr int flame = 175;
    ASSERT_EQ(user.GetItemNotOver(flame, 2), 2);
    ASSERT_TRUE(dc2::gameplay::GrantReward(user, flame, 2));
    EXPECT_EQ(last.GetNum(), 4);
    EXPECT_FALSE(dc2::gameplay::GrantReward(user, flame, 9999));
    EXPECT_EQ(last.GetNum(), 4);
    EXPECT_TRUE(released);
    EXPECT_EQ(collected.item, party::RewardAt(party::Treasure, 0)->item);
    EXPECT_EQ(collected.companion, 4);
    EXPECT_EQ(seen[Kind::ExpeditionCollected], 1);
    EXPECT_EQ(seen[Kind::RewardGranted], 3);
    EXPECT_EQ(seen[Kind::ItemAcquired], 1);
    EXPECT_EQ(acquired.item, flame);
    EXPECT_EQ(acquired.amount, 2);
    EXPECT_EQ(seen[Kind::ItemRemoved], 1);
    EXPECT_EQ(dc2::gameplay::Remove(user, -1, 100), 0);
    EXPECT_EQ(seen[Kind::ItemRemoved], 1);
}

TEST_F(NativeGame, ExistingProfileWeaponRoundTrip) {
    const char *folder = std::getenv("DC2_TEST_SAVE_COPIES");
    const char *src = std::getenv("DC2_GAME_SRC");
    if (!folder || !src) GTEST_SKIP() << "Optional read-only check of copied profile saves";
    std::filesystem::copy(std::filesystem::path(src).parent_path() / "gameplay/menu/cfg7",
                          directory / "data/menu/cfg7", std::filesystem::copy_options::recursive);
    Index();
    ASSERT_TRUE(dc2::catalog::LoadCampaign());
    int count = 0;
    for (const auto &file : std::filesystem::directory_iterator(folder)) {
        if (file.path().extension() != ".json") continue;
        SCOPED_TRACE(file.path().filename().string());
        std::ifstream input(file.path(), std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(input)), {});
        auto doc = std::make_unique<SaveDocument>();
        ASSERT_EQ(SaveJsonRead(text, *doc), SaveJsonError::None);
        const auto &user = doc->image.save_data.user_data;
        auto check = [](const CGameDataUsed &item) {
            if (item.used_type == USED_ITEM_TYPE_WEAPON) EXPECT_NE(GetWeaponInfoData(item.item_no), nullptr);
        };
        for (auto &item : user.used_data) check(item);
        for (int i : {0, 1}) for (auto &item : user.chara_data[i].equip) check(item);
        auto canonical = SaveJsonWrite(*doc);
        auto reloaded = std::make_unique<SaveDocument>();
        ASSERT_EQ(SaveJsonRead(canonical, *reloaded), SaveJsonError::None);
        EXPECT_TRUE(canonical == SaveJsonWrite(*reloaded));
        ++count;
    }
    EXPECT_GT(count, 0);
}

TEST_F(NativeGame, OfficialSwordsKeepIdentityAndStatsWhenDisabled) {
    const char *src = std::getenv("DC2_GAME_SRC");
    if (!src || !*src) GTEST_SKIP() << "Set DC2_GAME_SRC to game/src";
    std::filesystem::copy(std::filesystem::path(src).parent_path() / "gameplay/menu/cfg7",
                          directory / "data/menu/cfg7", std::filesystem::copy_options::recursive);
    Index();
    balance::Load(directory);
    ASSERT_TRUE(dc2::catalog::LoadCampaign());
    struct Reset { ~Reset() { balance::PublishRules({},false); } } reset;
    ScopedGameSave save;
    auto doc = std::make_unique<SaveDocument>();
    auto &user = doc->image.save_data.user_data;
    ASSERT_TRUE(user.chara_data[USER_CHARA_MONICA].equip[0].CopyDataWeapon(53));
    ASSERT_TRUE(user.used_data[0].CopyDataWeapon(53));
    ASSERT_TRUE(user.used_data[1].CopyDataWeapon(430));
    const auto original = SaveJsonWrite(*doc);
    auto check = [&](int source, int goal, bool available) {
        CGameDataUsed weapon{};
        ASSERT_TRUE(weapon.CopyDataWeapon(source));
        int count{}, ids[3]{}, flags[3]{};
        weapon.IsBuildUp(&count,ids,flags);
        EXPECT_EQ(std::ranges::count(ids,goal),available ? 1 : 0);
        if (!available) {
            EXPECT_FALSE(BuildUpWeaponTrans(&weapon,goal));
            EXPECT_EQ(weapon.item_no,source);
        }
        ASSERT_NE(GetWeaponInfoData(goal),nullptr);
    };
    for (int mode : {0,1,2,3,0}) {
        balance::PublishRules({{"macho_sword",{mode != 1,"test"}},{"aga_sword",{mode != 2,"test"}}},mode == 3);
        check(67,53,mode != 1 && mode != 3);
        check(69,53,mode != 1 && mode != 3);
        check(75,430,mode != 2 && mode != 3);
        check(53,86,true);
        auto loaded = std::make_unique<SaveDocument>();
        ASSERT_EQ(SaveJsonRead(original,*loaded),SaveJsonError::None);
        EXPECT_TRUE(SaveJsonWrite(*loaded) == original);
    }
}

TEST_F(NativeGame, EveryEnhancedUpgradeSurvivesSaveReload) {
    const char *src = std::getenv("DC2_GAME_SRC");
    if (!src || !*src) GTEST_SKIP() << "Set DC2_GAME_SRC to game/src for the campaign tables";
    const auto tables = std::filesystem::path(src).parent_path() / "gameplay/menu/cfg7";
    std::filesystem::copy(tables, directory / "data/menu/cfg7", std::filesystem::copy_options::recursive);
    Index();
    GameItemDataManage.LoadData();
    ASSERT_TRUE(GameItemDataManage.LoadItemSystemMes(1));
    balance::Load(directory);
    ASSERT_EQ(balance::Get().preset, "Enhanced");
    ScopedGameSave save;
    auto doc = std::make_unique<SaveDocument>();
    auto &bag = doc->image.save_data.user_data.used_data;
    auto *sword = GameItemDataManage.GetWeaponData(53);
    ASSERT_NE(sword, nullptr);
    EXPECT_STREQ(GetItemMessage(53), "Macho Sword");
    EXPECT_EQ(ItemFilePath(53, 0), "mainchr/ws013.gltf");
    EXPECT_EQ(sword->status[0], 56);
    EXPECT_EQ(sword->status[1], 40);
    EXPECT_EQ(sword->durability, 68);
    EXPECT_EQ(sword->levelup_exp, 224);
    EXPECT_EQ(sword->buildup_weapon[0], 86);
    EXPECT_EQ(GameItemDataManage.GetCommonData(54)->list_no, 52);
    int upgrades = 0;
    auto common = Json::parse(std::ifstream(tables / "comdat.cfg.json"));
    for (const auto &record : common.at("records")) {
        const int id = record.at("item_no"), family = record.at("type");
        if (family < 1 || family > 4 || id == 302 || id == 303) continue;
        auto *source = GameItemDataManage.GetWeaponData(id);
        ASSERT_NE(source, nullptr);
        for (int target : source->buildup_weapon) {
            if (target <= 0) continue;
            SCOPED_TRACE(std::to_string(id) + " -> " + std::to_string(target));
            ASSERT_LT(upgrades, std::size(bag));
            auto &item = bag[upgrades++];
            ASSERT_TRUE(item.CopyDataWeapon(id));
            auto *to = GameItemDataManage.GetWeaponData(target);
            ASSERT_NE(to, nullptr);
            const auto required = dc2::weapon_build_up::StatRequirements(*to, target);
            auto &w = item.data.weapon;
            w.status[0] = std::max<int>(w.status[0], required[0]);
            for (int i = 0; i < 8; ++i) w.attribute[i] = std::max<int>(w.attribute[i], required[i + 1]);
            w.abs.now = w.abs.max / 2;
            item.CheckParamLimmit();
            int ids[3]{}, flags[3]{}, count{};
            item.IsBuildUp(&count, ids, flags);
            const auto match = std::ranges::find(ids, target);
            ASSERT_NE(match, std::end(ids));
            ASSERT_TRUE(flags[match - ids]);
            ASSERT_NE(GetItemMessage(id), nullptr);
            ASSERT_NE(GetItemMessage(target), nullptr);
            ASSERT_TRUE(BuildUpWeaponTrans(&item, target));
            ASSERT_EQ(item.item_no, target);
            EXPECT_EQ(w.level, 0);
            EXPECT_FLOAT_EQ(w.abs.now, w.abs.max / 2);
        }
    }
    ASSERT_EQ(upgrades, 136);
    auto restored = std::make_unique<SaveDocument>();
    ASSERT_EQ(SaveJsonRead(SaveJsonWrite(*doc), *restored), SaveJsonError::None);
    for (int i = 0; i < upgrades; ++i) {
        SCOPED_TRACE(i);
        const auto &loaded = restored->image.save_data.user_data.used_data[i];
        EXPECT_EQ(loaded.item_no, bag[i].item_no);
        EXPECT_EQ(std::memcmp(&loaded.data.weapon, &bag[i].data.weapon, sizeof(WEAPON_USED)), 0);
    }
}

TEST_F(NativeGame, EnhancedMaxMeleeBranchesAndSigmaGate) {
    WriteItemTables();
    const auto tables = directory / "data/menu/cfg7";
    auto common = Json::parse(std::ifstream(tables / "comdat.cfg.json"));
    auto weapons = Json::parse(std::ifstream(tables / "wepdat.cfg.json"));
    auto &records = common["records"];
    records[0]["item_no"] = 5;
    auto guards = Json::parse(std::ifstream(tables / "grddat.cfg.json"));
    guards["guards"][0]["item_no"] = 5;
    Write("menu/cfg7/grddat.cfg.json", "guards", guards);
    auto dest = records[0];
    dest["item_no"] = 19;
    dest["list_no"] = 1;
    records.push_back(dest);
    auto &rows = weapons["weapons"];
    rows[0]["buildup_weapon"] = {19, 0, 0};
    auto sigma = rows[0];
    sigma["buildup_weapon"] = {0, 0, 0};
    sigma["attribute"] = {0, 0, 120, 120, 0, 0, 100, 95};
    sigma["status"] = {101, 80};
    sigma["buildup_monster"] = {45, 30, -1};
    rows.push_back(sigma);
    weapons["count"] = 2;
    Write("menu/cfg7/comdat.cfg.json", "item_common", common);
    Write("menu/cfg7/wepdat.cfg.json", "weapons", weapons);
    Index();
    GameItemDataManage.LoadData();
    balance::Load(directory);
    CGameDataUsed item{};
    ASSERT_TRUE(item.CopyDataWeapon(5));
    item.data.weapon.status[0] = 91;
    std::ranges::fill(item.data.weapon.attribute, 108);
    auto &cyclone = item.data.weapon.attribute[3];
    auto eligible = [&] {
        int count = 0, ids[3]{}, flags[3]{};
        item.IsBuildUp(&count, ids, flags);
        EXPECT_EQ(ids[0], 19);
        return flags[0] != 0;
    };
    const auto preview = dc2::weapon_build_up::GetRequirements(19, &item);
    ASSERT_TRUE(preview);
    EXPECT_EQ(preview->required[4], 42);
    EXPECT_EQ(preview->required[3], 108);
    EXPECT_EQ(preview->monsters[0], 45);
    EXPECT_EQ(preview->monsters[1], 30);
    cyclone = 41;
    EXPECT_FALSE(eligible());
    cyclone = 42;
    EXPECT_TRUE(eligible());
    for (auto [wrench, hammer] : {std::pair{4, 6}, {5, 7}, {19, 8}, {20, 21}}) {
        EXPECT_EQ(balance::MeleeFor(wrench).Attack(100), 125);
        EXPECT_EQ(balance::MeleeFor(hammer).Attack(100), 95);
        EXPECT_FLOAT_EQ(balance::MeleeFor(wrench).Wear(0.4f), 0.5f);
        EXPECT_FLOAT_EQ(balance::MeleeFor(hammer).Wear(0.4f), 0.3f);
    }
    EXPECT_GT(balance::MeleeFor(20).Attack(300), balance::MeleeFor(21).Attack(500));
    EXPECT_EQ(balance::BuildUpMinimum(8, 6, 110), 72);
    EXPECT_EQ(balance::BuildUpMinimum(21, 6, 150), 108);
    for (int stat : {4, 7, 8}) EXPECT_EQ(balance::BuildUpMinimum(21, stat, 150), 45);
    EXPECT_EQ(balance::BuildUpMinimum(21, 5, 150), 135);
    for (int id : {1, 3, 16, 22, 41, 91, 302}) {
        EXPECT_EQ(balance::MeleeFor(id).Attack(100), 100);
        EXPECT_FLOAT_EQ(balance::MeleeFor(id).Wear(0.4f), 0.4f);
    }
    for (auto name : {"Original", "Custom", "Hardcore"}) {
        std::ofstream(directory / "balance.json") << Json{{"preset", name}};
        balance::Load(directory);
        EXPECT_EQ(balance::MeleeFor(20).Attack(300), 300);
        EXPECT_EQ(balance::MeleeFor(21).Attack(500), 500);
        EXPECT_FALSE(eligible());
        EXPECT_EQ(cyclone, 42);
        cyclone = 108;
        EXPECT_TRUE(eligible());
        cyclone = 42;
    }
    balance::Load(directory / "defaults");
}

TEST_F(NativeGame, GunSwordAndArmbandRulesStayInEnhanced) {
    balance::Load(directory);
    EXPECT_EQ(balance::GunFor(40).Attack(150), 120);
    EXPECT_FLOAT_EQ(balance::GunFor(40).interval, 2.5f);
    EXPECT_FLOAT_EQ(balance::GunFor(38).interval, 2.75f);
    EXPECT_EQ(balance::GunFor(34).Attack(500), 366);
    EXPECT_EQ(balance::GunFor(34).recovery, 2);
    EXPECT_EQ(balance::GunFor(39).recovery, 10);
    EXPECT_EQ(balance::GunFor(39).Attack(312), 452);
    EXPECT_EQ(balance::MonicaFor(88).Attack(500), 439);
    EXPECT_EQ(balance::MonicaFor(109).Attack(500), 348);
    EXPECT_EQ(balance::MonicaFor(108).Attack(150), 173);
    EXPECT_FLOAT_EQ(balance::MonicaFor(101).Wear(1), 0.7f);
    EXPECT_FLOAT_EQ(balance::MonicaFor(60).Wear(1), 0.7f);
    for (auto name : {"Original", "Custom", "Hardcore"}) {
        std::ofstream(directory / "balance.json") << Json{{"preset", name}};
        balance::Load(directory);
        for (int id = 1; id <= 110; ++id) {
            EXPECT_EQ(balance::GunFor(id).Attack(500), 500);
            EXPECT_EQ(balance::GunFor(id).recovery, -1);
            EXPECT_EQ(balance::GunFor(id).interval, 0);
            EXPECT_EQ(balance::GunFor(id).Wear(1), 1);
            EXPECT_EQ(balance::MonicaFor(id).Attack(500), 500);
            EXPECT_EQ(balance::MonicaFor(id).Wear(1), 1);
        }
    }
    balance::Load(directory / "defaults");
}

TEST_F(NativeGame, AbsPickupGroundTimeByPreset) {
    float position[4] = {0, 0, 0, 1};
    float velocity[4] = {};
    for (const char *name : {"Enhanced", "Custom", "Original", "Hardcore"}) {
        SCOPED_TRACE(name);
        std::ofstream(directory / "balance.json") << Json{{"preset", name}};
        balance::Load(directory);
        CPullItem item{};
        item.exp = 4.5f;
        item.SetItem(position, velocity, PULL_ITEM_WEAPON_EXP);
        const bool extended = std::string_view(name) == "Enhanced" || std::string_view(name) == "Custom";
        EXPECT_FLOAT_EQ(item.wait_time / 30.f, extended ? 30.f : 6.f);
        EXPECT_FLOAT_EQ(item.get_range, 4.5f);
        EXPECT_EQ(item.get_delay, 30);
        EXPECT_FLOAT_EQ(item.exp, 4.5f);
        if (item.wire_index >= 0) afterWire[item.wire_index].SetMode(false);
        item.SetItem(position, velocity, PULL_ITEM_MONEY);
        EXPECT_EQ(item.wait_time, 180);
    }
    balance::Load(directory / "defaults");
}

TEST_F(NativeGame, GameplayBalancePresetsAndCustomValues) {
    WriteItemTables();
    Index();
    GameItemDataManage.LoadData();
    ScopedGameSave save;
    auto &user = save.active->user_data;
    auto &item = user.chara_data[USER_CHARA_MAX].equip[0];
    ASSERT_TRUE(item.CopyDataWeapon(11));
    auto &weapon = item.data.weapon;
    const auto load = [&](const char *text) {
        std::ofstream(directory / "balance.json") << text;
        balance::Load(directory);
        weapon_abs::UpdateLegacyGauges(user);
    };
    balance::Load(directory);
    EXPECT_EQ(balance::Get().preset, "Enhanced");
    EXPECT_EQ(user.AddAbs(USER_CHARA_MAX, 0, 84), 20);
    EXPECT_EQ(weapon.level, 2);
    EXPECT_EQ(weapon.abs.max, 40);
    load(R"({"preset":"Original"})");
    EXPECT_FLOAT_EQ(weapon.abs.now, 24);
    EXPECT_FLOAT_EQ(weapon.abs.max, 48);
    EXPECT_EQ(fishing::CatchPoints(50, 1, 1, true), 100);
    EXPECT_EQ(user.AddAbs(USER_CHARA_MAX, 0, 500), 0);
    EXPECT_EQ(weapon.level, 3);
    EXPECT_EQ(weapon.abs.max, 64);
    load(R"({"preset":"Hardcore"})");
    EXPECT_EQ(weapon.abs.max, 80);
    EXPECT_EQ(fishing::CatchPoints(100, 1, 1, false), 85);
    load(R"({"preset":"Custom","custom":{"abs_growth_percent":0,"abs_overflow":true,"fp_percent":150,"lure_multiplier":3}})");
    EXPECT_EQ(weapon.abs.max, 32);
    EXPECT_EQ(user.AddAbs(USER_CHARA_MAX, 0, 80), 16);
    EXPECT_EQ(weapon.level, 5);
    EXPECT_EQ(fishing::CatchPoints(50, 1, 1, true), 225);
    load(R"({"preset":"Custom","custom":{"fp_percent":-1,"lure_multiplier":0,"abs_overflow":"no","abs_growth_percent":1234}})");
    EXPECT_EQ(weapon.abs.max, 64);
    EXPECT_EQ(weapon.abs.now, 32);
    EXPECT_TRUE(balance::Get().abs_overflow);
    EXPECT_EQ(fishing::CatchPoints(50, 1, 1, true), 116);
    load("bad JSON");
    EXPECT_EQ(balance::Get().preset, "Enhanced");
}

TEST_F(NativeGame, PartyExistingSaveTripsRoundTrip) {
    const char *folder=std::getenv("DC2_TEST_SAVE_COPIES");
    const char *data=std::getenv("DC2_TEST_ASSET_ROOT");
    if (!folder || !data) GTEST_SKIP() << "Supply a disposable campaign catalog and installed pack copy";
    balance::Load(directory);
    datapacks::Load(data);
    ASSERT_TRUE(party::Expeditions());
    int saved=0, trips=0;
    for (const auto &file : std::filesystem::directory_iterator(folder)) {
        if (file.path().extension() != ".json") continue;
        SCOPED_TRACE(file.path().filename().string());
        std::ifstream input(file.path(), std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(input)), {});
        auto doc=std::make_unique<SaveDocument>();
        ASSERT_EQ(SaveJsonRead(text,*doc),SaveJsonError::None);
        ++saved;
        auto &user=doc->image.save_data.user_data;
        const auto board=party::Offers(user);
        auto clone=std::make_unique<SaveDocument>();
        ASSERT_EQ(SaveJsonRead(SaveJsonWrite(*doc),*clone),SaveJsonError::None);
        auto &loaded=clone->image.save_data.user_data;
        EXPECT_EQ(party::Offers(loaded),board);
        EXPECT_EQ(std::memcmp(user.unk_44da2,loaded.unk_44da2,8),0);
        EXPECT_EQ(std::memcmp(user.unk_44dc2,loaded.unk_44dc2,6),0);
        for (int i=0;i<party::count;++i) {
            const auto &old=user.party_chara[i];
            auto &m=loaded.party_chara[i];
            EXPECT_EQ(std::memcmp(old.unk_6,m.unk_6,6),0);
            EXPECT_EQ(old.point,m.point);
        }
        // Crediting any floor advances every traveller and every active trip.
        // Compare all serialized records before simulating those changes.
        for (int i=0;i<party::count;++i) {
            const auto &old=user.party_chara[i];
            auto &m=loaded.party_chara[i];
            if (party::Role(m)<party::Gather || !m.status || party::Active(m)) continue;
            ++trips;
            const auto job=party::Role(old);
            const auto *reward=party::RewardAt(job,0);
            ASSERT_NE(reward,nullptr);
            while (m.unk_6[4]) {
                int left=m.unk_6[4];
                party::CreditClear(loaded);
                ASSERT_EQ(m.unk_6[4],left-1);
            }
            EXPECT_EQ(party::Role(m),job);
            EXPECT_FALSE(party::Claim(m,0,[](int,int){return false;}));
            auto ready=std::make_unique<SaveDocument>();
            ASSERT_EQ(SaveJsonRead(SaveJsonWrite(*clone),*ready),SaveJsonError::None);
            auto &returned=ready->image.save_data.user_data.party_chara[i];
            ASSERT_EQ(party::Role(returned),job);
            EXPECT_TRUE(party::Claim(returned,0,[&](int item,int qty) {
                return item==reward->item && qty==reward->quantity;
            }));
            EXPECT_FALSE(party::Claim(returned,0,[](int,int){return true;}));
        }
    }
    EXPECT_GT(saved,0);
    std::fprintf(stderr,"party migration: %d saves and %d trips verified\n",saved,trips);
}

TEST_F(NativeGame, PartyPassengerReplayFixtures) {
    const char *root = std::getenv("DC2_TEST_PARTY_SCENES");
    const char *folder = std::getenv("DC2_TEST_SAVE_COPIES");
    if (!folder || !root) GTEST_SKIP() << "Optional passenger-car replay export";
    std::ifstream input(std::filesystem::path(folder) / "autosave.json", std::ios::binary);
    ASSERT_TRUE(input);
    std::string text((std::istreambuf_iterator<char>(input)), {});
    auto doc = std::make_unique<SaveDocument>();
    ASSERT_EQ(SaveJsonRead(text, *doc), SaveJsonError::None);
    ASSERT_EQ(doc->image.program_loop_no, 1);
    ASSERT_TRUE(std::filesystem::create_directory(root));
    for (int map : {18, 120}) {
        const float y = map == 18 ? 56.f : 0.f;
        doc->image.map_no = doc->image.save_data.map_no = map;
        doc->image.save_data.short_flag[0] = 1;
        doc->spawn = AutosaveSpawn{doc->image.unique_counter, map, {0,y,60,1},
                                   {0,0,0,1}, {0,y+40,-12,1}, {0,y+20,95,1}};
        const auto bytes = SaveJsonWrite(*doc);
        auto check = std::make_unique<SaveDocument>();
        ASSERT_EQ(SaveJsonRead(bytes, *check), SaveJsonError::None);
        std::ofstream file(std::filesystem::path(root) / (std::to_string(map)+".json"), std::ios::binary);
        ASSERT_TRUE(file << bytes);
    }
}

TEST_F(NativeGame, PartyPackageMigrationAndPause) {
    balance::Load(directory);
    const nlohmann::json doc={{"schema_version",1},{"rules",{{"expeditions",true},{"companions",true}}},
                              {"party",balance::PartyDefinition()}};
    auto pkg=balance::ParsePackage(doc,"Expeditions",{});
    auto bad=doc;
    bad["party"]["jobs"][7]["id"]=9;
    EXPECT_ANY_THROW(balance::ParsePackage(bad,"broken",{}));
    bad=doc;
    bad["party"]["weights"][0]=0;
    EXPECT_ANY_THROW(balance::ParsePackage(bad,"broken",{}));
    auto save=std::make_unique<SaveDocument>();
    auto &u=save->image.save_data.user_data;
    u.SetPartyCharaStatus(1, PARTY_CHARA_STATUS_IN_PARTY);
    for (int id:{2,3,4,5}) u.SetPartyCharaStatus(id,PARTY_CHARA_STATUS_JOINED);
    ASSERT_TRUE(party::Assign(u,2,party::Support));
    ASSERT_TRUE(party::Assign(u,3,party::Reserve));
    party::RefreshBoard(u,17,12);
    ASSERT_TRUE(party::Dispatch(u,4,party::CrystalHunt));
    ASSERT_TRUE(party::Dispatch(u,5,party::Offers(u)[0]));
    auto old=party::Role(u.party_chara[3]);
    party::CreditClear(u);
    auto board=party::Offers(u);
    auto bytes=SaveJsonWrite(*save);
    balance::PublishRules({},false,"Expeditions");
    EXPECT_FALSE(party::Enabled());
    EXPECT_FALSE(party::Expeditions());
    party::CreditClear(u);
    party::RefreshBoard(u,18,6);
    EXPECT_EQ(SaveJsonWrite(*save),bytes);
    balance::PublishRules(pkg.rules,false,"Expeditions");
    EXPECT_EQ(party::Slot(u,party::Support),2);
    EXPECT_EQ(party::Slot(u,party::Reserve),3);
    EXPECT_EQ(party::Offers(u),board);
    EXPECT_EQ(party::Role(u.party_chara[3]),old);
    EXPECT_EQ(u.party_chara[3].unk_6[4],3);
    EXPECT_EQ(party::AbsPercent(&u),2);
    EXPECT_STREQ(party::CoordinatorName(),"Ros[UNI00e9]");
    EXPECT_EQ(party::Query(GM_SPAWN,{1,1,0,0})[0],0u);
    EXPECT_EQ(party::Query(GM_SPAWN,{2,1,0,0})[0],1u);
    EXPECT_EQ(party::Query(GM_SPAWN,{7,2,0,0})[0],0u);
    EXPECT_EQ(party::Query(GM_SPAWN,{8,1,0,0})[0],0u);
    EXPECT_EQ(party::Query(GM_SPAWN,{8,0,1,1})[0],1u);
    for (int i=0;i<3;++i) party::CreditClear(u);
    auto loaded=std::make_unique<SaveDocument>();
    EXPECT_EQ(SaveJsonRead(SaveJsonWrite(*save),*loaded),SaveJsonError::None);
    auto &player=loaded->image.save_data.user_data;
    EXPECT_EQ(party::AbsPercent(&player),6);
    auto &member=player.party_chara[3];
    EXPECT_FALSE(party::Claim(member,0,[](int,int){return false;}));
    EXPECT_EQ(party::Role(member),old);
    EXPECT_TRUE(party::Claim(member,0,[](int,int){return true;}));
    EXPECT_FALSE(party::Claim(member,0,[](int,int){return true;}));
    balance::PublishRules({},false);
}

TEST_F(NativeGame, PartyTrainingRolesAndOldSave) {
    balance::Load(directory);
    auto doc = std::make_unique<SaveDocument>();
    auto &user = doc->image.save_data.user_data;
    user.SetPartyCharaStatus(1, PARTY_CHARA_STATUS_IN_PARTY);
    for (int id : {2, 3, 4}) user.SetPartyCharaStatus(id, PARTY_CHARA_STATUS_JOINED);
    auto &m = user.party_chara[0];
    m.point = 0;
    m.unk_6[0] = 0xA4;
    m.unk_6[1] = 1;
    m.unk_6[2] = 8;
    m.unk_6[3] = 9;
    EXPECT_EQ(party::AbsPercent(&user), 4);
    ASSERT_TRUE(party::Assign(user, 2, party::Support));
    ASSERT_TRUE(party::Assign(user, 3, party::Reserve));
    EXPECT_TRUE(party::Passive(user, 2));
    EXPECT_FALSE(party::Passive(user, 3));
    EXPECT_FALSE(party::Assign(user, 2, party::Treasure));
    EXPECT_FALSE(party::Assign(user, 1, party::Supply));
    party::Restore(m, 20, 2);
    EXPECT_EQ(m.point, 0);
    party::Restore(m, 20, 3);
    EXPECT_EQ(m.point, 1);
    party::Restore(m, 20, 25);
    EXPECT_EQ(m.point, 6);
    party::Restore(m, 20, 100);
    EXPECT_EQ(m.point, 20);
    using Guide = party::Coordinator;
    auto guide = party::CoordinatorState(user);
    EXPECT_EQ(guide.Next(), Guide::Introduction);
    guide.Acknowledge(Guide::Introduction);
    guide.completed = 4;
    ASSERT_TRUE(party::Assign(user, 4, party::Treasure));
    EXPECT_FALSE(party::Promote(user, 4));
    party::CreditClear(user);
    EXPECT_FLOAT_EQ(party::Abs(&user, 100), 106);
    EXPECT_FLOAT_EQ(party::Abs(&user, -10), -10);
    ASSERT_TRUE(party::Promote(user, 3));
    EXPECT_EQ(user.NowPartyCharaID(), 3);
    EXPECT_EQ(party::Slot(user, party::Reserve), 1);
    auto restored = std::make_unique<SaveDocument>();
    ASSERT_EQ(SaveJsonRead(SaveJsonWrite(*doc), *restored), SaveJsonError::None);
    auto &loaded = restored->image.save_data.user_data;
    EXPECT_EQ(party::Slot(loaded, party::Support), 2);
    EXPECT_EQ(party::Slot(loaded, party::Reserve), 1);
    auto &away = loaded.party_chara[3];
    EXPECT_EQ(away.unk_6[4], 4);
    balance::PublishRules({{"expeditions",{false,"test"}}},false);
    party::CreditClear(loaded);
    EXPECT_EQ(away.unk_6[4], 4);
    EXPECT_FALSE(party::CanDispatch(loaded));
    balance::PublishRules({},false);
    auto restoredGuide = party::CoordinatorState(loaded);
    EXPECT_EQ(restoredGuide.Next(), Guide::Regular);
    for (int n = 0; n < 6; ++n) party::CreditClear(loaded);
    EXPECT_EQ(party::AbsPercent(&loaded), 6);
    EXPECT_FALSE(party::Claim(away, 0, [](int, int) { return false; }));
    EXPECT_EQ(party::Role(away), party::Treasure);
    int grants = 0;
    auto grant = [&](int item, int qty) { ++grants; return item == 183 && qty == 1; };
    EXPECT_TRUE(party::Claim(away, 0, grant));
    EXPECT_FALSE(party::Claim(away, 0, grant));
    EXPECT_EQ(grants, 1);
    EXPECT_EQ(restoredGuide.completed, 5);
    EXPECT_EQ(restoredGuide.Next(), Guide::Five);
    restoredGuide.Acknowledge(Guide::Five);
    EXPECT_EQ(restoredGuide.Next(), Guide::Regular);
    restoredGuide.completed = 15;
    EXPECT_EQ(restoredGuide.Next(), Guide::Fifteen);
    restoredGuide.Acknowledge(Guide::Fifteen);
    EXPECT_EQ(restoredGuide.Next(), Guide::Regular);
    ASSERT_TRUE(party::Assign(loaded, 4, party::CrystalHunt));
    for (int n = 0; n < 4; ++n) party::CreditClear(loaded);
    EXPECT_FALSE(party::Claim(away, 1, [](int, int) { return false; }));
    EXPECT_EQ(party::Notes(loaded), 0);
    EXPECT_TRUE(party::Claim(away, 1, [](int id, int qty) { return id == 179 && qty == 2; }));
    EXPECT_EQ(party::Notes(loaded), 0);
    for (int job = party::Gather; job < party::End; ++job) {
        for (int choice = 0; choice < (job >= party::Treasure ? 1 : 3); ++choice) {
            const auto *reward = party::RewardAt(job, choice);
            ASSERT_NE(reward, nullptr);
            ASSERT_TRUE(party::Assign(loaded, 4, static_cast<party::Job>(job)));
            for (int n = 0; n < party::jobs[job].floors; ++n) party::CreditClear(loaded);
            EXPECT_FALSE(party::Claim(away, 3, grant));
            int received = 0;
            auto take = [&](int id, int qty) {
                EXPECT_EQ(id, reward->item);
                received += qty;
                return true;
            };
            EXPECT_FALSE(party::Claim(away, choice, [](int, int) { return false; }));
            EXPECT_TRUE(party::Claim(away, choice, take));
            EXPECT_FALSE(party::Claim(away, choice, take));
            EXPECT_EQ(received, reward->quantity);
        }
    }
    party::StoreRotation(loaded, 0);
    const auto board = party::Offers(loaded);
    ASSERT_EQ(board[3], party::CrystalHunt);
    ASSERT_EQ(board[4], party::Treasure);
    ASSERT_TRUE(party::Dispatch(loaded, 4, board[0]));
    EXPECT_EQ(party::Offers(loaded)[0], party::End);
    EXPECT_FALSE(party::Dispatch(loaded, 7, board[0]));
    loaded.party_chara[6].status = PARTY_CHARA_STATUS_JOINED;
    ASSERT_TRUE(party::Dispatch(loaded, 7, party::CrystalHunt));
    const auto locked = party::Role(loaded.party_chara[6]);
    ASSERT_TRUE(party::HuntResult(locked));
    ASSERT_EQ(SaveJsonRead(SaveJsonWrite(*restored), *doc), SaveJsonError::None);
    EXPECT_EQ(party::Offers(user), party::Offers(loaded));
    user.party_chara[7].status = PARTY_CHARA_STATUS_JOINED;
    EXPECT_FALSE(party::CanDispatch(user));
    EXPECT_FALSE(party::Dispatch(user, 8, party::Treasure));
    party::RefreshBoard(user, 0, 5.999f);
    EXPECT_EQ(party::Offers(user)[0], party::End);
    for (unsigned block = 1; block <= 4; ++block) {
        party::RefreshBoard(user, block / 4, float(block % 4) * 6);
        EXPECT_EQ(party::Rotation(user), block);
        EXPECT_NE(party::Offers(user)[0], party::End);
        EXPECT_FALSE(party::Dispatch(user, 8, party::CrystalHunt));
    }
    party::RefreshBoard(user, 2, 1.5f);
    EXPECT_EQ(party::Rotation(user), 8u);
    EXPECT_EQ(party::Role(user.party_chara[6]), locked);
    for (int n = 0; n < 4; ++n) party::CreditClear(user);
    EXPECT_EQ(party::Rotation(user), 8u);
    EXPECT_TRUE(party::CanDispatch(user));
    EXPECT_TRUE(party::Dispatch(user, 8, party::Treasure));
    EXPECT_FALSE(party::Claim(user.party_chara[6], 0, [](int, int) { return false; }));
    EXPECT_EQ(party::Role(user.party_chara[6]), locked);
    EXPECT_TRUE(party::Claim(user.party_chara[6], 0, [](int item, int qty) {
        return qty == 2 && item >= 175 && item <= 184 && item != 183;
    }));
    std::array<bool, party::End> appeared{};
    for (int roll = 0; roll < 1000; ++roll) {
        party::StoreRotation(user, roll);
        const auto offers = party::Offers(user);
        for (int i = 0; i < 3; ++i) {
            ASSERT_GE(offers[i], party::Stamina);
            ASSERT_LE(offers[i], party::Experience);
            appeared[offers[i]] = true;
            EXPECT_NE(offers[i], offers[(i+1)%3]);
        }
    }
    for (int job = party::Stamina; job <= party::Experience; ++job) EXPECT_TRUE(appeared[job]);
    std::ofstream(directory / "balance.json") << R"({"preset":"Original"})";
    balance::Load(directory);
    EXPECT_EQ(party::AbsPercent(&loaded), 0);
    std::filesystem::remove(directory / "balance.json");
    balance::Load(directory);
}

TEST_F(NativeGame, PartySpecialistCreditsOnlyActualGainsAcrossLevelsAndSwitches) {
    WriteItemTables();
    Index();
    GameItemDataManage.LoadData();
    ScopedGameSave save;
    auto &user = save.active->user_data;
    auto &human = user.chara_data[USER_CHARA_MAX];
    auto &item = human.equip[0];
    CBattleCharaInfo battle{};
    battle.chara_type = BATTLE_CHARA_HUMAN;
    battle.chr_no = USER_CHARA_MAX;
    battle.chara_data.human = &human;
    battle.equip = human.equip;
    user.SetPartyCharaStatus(1, PARTY_CHARA_STATUS_IN_HOUSE);
    for (const auto &role : WeaponSpecialists) {
        SCOPED_TRACE(role.npc);
        user.SetPartyCharaStatus(role.npc, PARTY_CHARA_STATUS_IN_PARTY);
        ASSERT_TRUE(item.CopyDataWeapon(11));
        item.item_type = role.weapon_type;
        auto &w = item.data.weapon;
        const int start = w.fusion_point;
        SpecialistAward award{};
        int leveled = 0;
        battle.AddAbs(0, 104, &leveled, &award);
        EXPECT_EQ(leveled, 1);
        EXPECT_EQ(w.level, 3);
        EXPECT_EQ(w.fusion_point, start + 12);
        EXPECT_EQ(award.npc, role.npc);
        EXPECT_EQ(award.synthesis, 3);
        EXPECT_EQ(award.attributes, 3);
        w.fusion_point = 996;
        award = {};
        battle.AddAbs(0, w.abs.max, nullptr, &award);
        EXPECT_EQ(award.synthesis, 0);
        EXPECT_EQ(award.attributes, 1);
        for (auto &value : w.attribute) value = 9;
        award = {};
        battle.AddAbs(0, w.abs.max, nullptr, &award);
        EXPECT_EQ(w.fusion_point, 999);
        EXPECT_EQ(award.npc, 0);
        EXPECT_EQ(award.synthesis, 0);
        EXPECT_EQ(award.attributes, 0);
    }
    EXPECT_EQ(user.GetPartyCharaStatus(1), PARTY_CHARA_STATUS_IN_HOUSE);
    auto doc = std::make_unique<SaveDocument>();
    auto &saved = doc->image.save_data.user_data;
    std::ranges::copy(user.party_chara, saved.party_chara);
    // The specialist loop temporarily borrowed this wrench as each weapon type.
    item.item_type = GameItemDataManage.GetDataType(item.item_no);
    saved.chara_data[USER_CHARA_MAX].equip[0] = item;
    auto restored = std::make_unique<SaveDocument>();
    ASSERT_EQ(SaveJsonRead(SaveJsonWrite(*doc), *restored), SaveJsonError::None);
    auto &loaded = restored->image.save_data.user_data;
    EXPECT_EQ(loaded.NowPartyCharaID(), 26);
    EXPECT_EQ(loaded.GetPartyCharaStatus(1), PARTY_CHARA_STATUS_IN_HOUSE);
    EXPECT_EQ(loaded.chara_data[USER_CHARA_MAX].equip[0].data.weapon.fusion_point, 999);
    ASSERT_TRUE(item.CopyDataWeapon(11));
    SpecialistAward award{};
    item.LevelUp(&award);
    EXPECT_EQ(award.npc, 0);
    user.SetPartyCharaStatus(26, 0);
    EXPECT_EQ(user.NowPartyCharaID(), -1);
    item.LevelUp(&award);
    EXPECT_EQ(award.npc, 0);
}

TEST_F(NativeGame, WeaponAbsOverflowAndLegacyProgress) {
    WriteItemTables();
    Index();
    GameItemDataManage.LoadData();
    ScopedGameSave save;
    auto &user = save.active->user_data;
    auto &human = user.chara_data[USER_CHARA_MAX];
    auto &item = human.equip[0];
    ASSERT_TRUE(item.CopyDataWeapon(11));
    auto &weapon = item.data.weapon;
    ASSERT_EQ(weapon.abs.max, 32);
    CBattleCharaInfo battle{};
    battle.chara_type = BATTLE_CHARA_HUMAN;
    battle.chr_no = USER_CHARA_MAX;
    battle.chara_data.human = &human;
    battle.equip = human.equip;
    int leveled = 0;
    battle.AddAbs(0, 31.5f, &leveled);
    EXPECT_EQ(leveled, 0);
    EXPECT_EQ(weapon.level, 0);
    EXPECT_FLOAT_EQ(battle.AddAbs(0, 4, &leveled), 1);
    EXPECT_EQ(leveled, 1);
    EXPECT_EQ(weapon.level, 1);
    EXPECT_EQ(weapon.abs.now, 3.5f);
    EXPECT_EQ(weapon.abs.max, 32);
    const int points = weapon.fusion_point;
    battle.AddAbs(0, 32 + 40, nullptr);
    EXPECT_EQ(weapon.level, 3);
    EXPECT_EQ(weapon.abs.max, 48);
    EXPECT_EQ(weapon.abs.now, 3.5f);
    EXPECT_EQ(weapon.fusion_point, points + 6);
    battle.AddAbsRate(0, 1, nullptr);
    EXPECT_EQ(weapon.level, 4);
    EXPECT_EQ(weapon.abs.now, 3.5f);
    EXPECT_EQ(weapon.abs.max, 56);
    weapon.abs.now = 40;
    weapon.abs.max = 80;
    user.used_data[0] = item;
    weapon_abs::UpdateLegacyGauges(user);
    weapon_abs::UpdateLegacyGauges(user);
    EXPECT_EQ(weapon.abs.now, 28);
    EXPECT_EQ(weapon.abs.max, 56);
    EXPECT_EQ(user.used_data[0].data.weapon.abs.now, 28);
    EXPECT_EQ(user.AddAbs(USER_CHARA_MAX, 0, 38), 10);
    EXPECT_EQ(weapon.level, 5);
    weapon.level = 98;
    weapon.abs.max = weapon_abs::Requirement(32, 98);
    user.AddAbs(USER_CHARA_MAX, 0, 100000);
    EXPECT_EQ(weapon.level, 99);
    EXPECT_LE(weapon.abs.now, weapon.abs.max);
}

TEST_F(NativeGame, ItemTablesFillEveryRecordFamilyAndTheItemLookup) {
    WriteItemTables();
    Index();
    GameItemDataManage.LoadData();

    EXPECT_EQ(GameItemDataManage.common_num, 5);
    EXPECT_EQ(GameItemDataManage.max_item_no, 300);
    const CDataCommon *dagger = GameItemDataManage.GetCommonData(11);
    ASSERT_NE(dagger, nullptr);
    EXPECT_STREQ(dagger->file_name, "dagger");
    // A weapon's owned count is limited to 0x90 when the record asks for more than 100.
    EXPECT_EQ(dagger->max_num, 0x90);
    EXPECT_EQ(dagger->attribute, 7u);
    EXPECT_EQ(GameItemDataManage.GetCommonData(172)->max_num, 9);

    const CDataWeapon *weapon = GameItemDataManage.GetWeaponData(11);
    ASSERT_NE(weapon, nullptr);
    EXPECT_EQ(weapon->durability, 36);
    EXPECT_EQ(weapon->status_max[1], 19);
    EXPECT_EQ(weapon->attribute[7], 8);
    EXPECT_EQ(weapon->initial_fusion_point, 2);
    EXPECT_EQ(weapon->special, 0x40u);
    EXPECT_EQ(weapon->attack_type, 0);
    EXPECT_EQ(weapon->buildup_weapon[2], 14);
    EXPECT_EQ(weapon->buildup_monster[1], 5);

    const CDataItem *item = GameItemDataManage.GetItemData(172);
    ASSERT_NE(item, nullptr);
    EXPECT_EQ(item->use_flags, static_cast<u32>(ITEM_USE_FLAG_CURE_STOP | ITEM_USE_FLAG_CURE_POISON | ITEM_USE_FLAG_CURE_CURSE |
                                                ITEM_USE_FLAG_CURE_SLOW | ITEM_USE_FLAG_CURE_STONE | ITEM_USE_FLAG_CURE_DRY));
    EXPECT_EQ(item->value[2], 6);

    EXPECT_EQ(GameItemDataManage.attach_num, 1);
    EXPECT_EQ(GameItemDataManage.attach_data[0].status[1], 23);
    EXPECT_EQ(GameItemDataManage.attach_data[0].special, 0x1234u);

    const CDataRoboPart *part = GameItemDataManage.GetRoboData(250);
    ASSERT_NE(part, nullptr);
    EXPECT_EQ(part->offset_no, 3);
    EXPECT_EQ(part->attack, 11);
    EXPECT_EQ(part->attribute[0], 1);
    EXPECT_EQ(part->attack_type, 9);

    const CDataBreedFish *fish = GameItemDataManage.GetFishData(300);
    ASSERT_NE(fish, nullptr);
    EXPECT_FLOAT_EQ(fish->size, 1450.0f);
    EXPECT_EQ(fish->boost, 12);
    EXPECT_EQ(fish->stamina, 7);

    const s16 *guard = GameItemDataManage.GetGuardData(11);
    ASSERT_NE(guard, nullptr);
    EXPECT_EQ(*guard, 3);
}

TEST_F(NativeGame, ItemTableOfAnotherKindOrCommandListIsRefused) {
    Write("menu/cfg7/comdat.cfg.json", "map_names", {
                                                        {"count", 0            },
                                                        {"maps",  Json::array()}
    });
    std::ofstream(directory / "data/menu/cfg7/wepdat.cfg.json") << R"({"schema_version":1,"commands":[]})";
    Index();
    char common[] = "comdat.cfg";
    char weapons[] = "wepdat.cfg";
    CaptureLoggedStderr();
    EXPECT_EQ(LoadGameDataAnalyze(common), 0);
    EXPECT_EQ(LoadGameDataAnalyze(weapons), 0);
    const auto diagnostics = GetLoggedStderr();
    EXPECT_NE(diagnostics.find("item table"), std::string::npos) << diagnostics;
    EXPECT_NE(diagnostics.find("no longer read"), std::string::npos) << diagnostics;
}

TEST_F(NativeGame, GameSetupPerformsItsActionsInOrder) {
    ScopedGameSave restore;
    Write("dbg/game0.cfg.json", "game_setup",
          {
              {"actions",
               Json::array({{{"action", "progress"}, {"value", 4}},
                            {{"action", "progress"}, {"value", 7}},
                            {{"action", "start_event"}, {"event", 123}},
                            {{"action", "map"}, {"map", 12}},
                            {{"action", "param_draw"}, {"show", 0}},
                            {{"action", "georama_debug"}},
                            {{"action", "option"}, {"name", "EnemyHP"}, {"value", 2}},
                            {{"action", "option"}, {"name", "Unknown"}, {"value", 9}},
                            {{"action", "bit_flags_on"}, {"flags", {3, 5}}},
                            {{"action", "bit_flags_off"}, {"flags", {5}}}})}
    });
    Index();
    char directory_name[] = "dbg/";
    SetCurrentDir(directory_name);
    DefStartEventNo = 0;
    DebugInfo.param_off = 0;
    DebugInfo.georama_debug = 0;
    char path[] = "game0.cfg.json";
    LoadGameConfig(path);
    EXPECT_EQ(GetSaveData()->game_progress, 7);
    EXPECT_EQ(DefStartEventNo, 123);
    EXPECT_EQ(SelectArg[LOOP_EDIT], 12);
    EXPECT_NE(DebugInfo.param_off, 0);
    EXPECT_NE(DebugInfo.georama_debug, 0);
    EXPECT_EQ(GetSaveData()->config.enemy_hp, 2);
    EXPECT_NE(GetSaveData()->GetBitFlag(3), 0);
    EXPECT_EQ(GetSaveData()->GetBitFlag(5), 0);
    // An explicit configuration keeps the caller's directory.
    EXPECT_EQ(GetCurrentDir(), directory_name);
}

TEST_F(NativeGame, AbsentRootGameConfigIsSilentAndClearsTheDirectory) {
    ScopedGameSave restore;
    GetSaveData()->game_progress = 1;
    Index();
    char directory_name[] = "dbg/";
    SetCurrentDir(directory_name);
    CaptureLoggedStderr();
    LoadGameConfig(nullptr);
    const auto diagnostic = GetLoggedStderr();
    EXPECT_TRUE(diagnostic.empty()) << diagnostic;
    EXPECT_EQ(GetSaveData()->game_progress, 1);
    EXPECT_TRUE(GetCurrentDir().empty());
}

TEST_F(NativeGame, RootGameConfigLoadsFromTheRootDirectory) {
    ScopedGameSave restore;
    Write("game.cfg.json", "game_setup", {
                                             {"actions", Json::array({{{"action", "progress"}, {"value", 4}}})}
    });
    Write("dbg/game.cfg.json", "game_setup", {
                                                 {"actions", Json::array({{{"action", "progress"}, {"value", 99}}})}
    });
    Index();
    char directory_name[] = "dbg/";
    SetCurrentDir(directory_name);
    LoadGameConfig(nullptr);
    EXPECT_EQ(GetSaveData()->game_progress, 4);
}

TEST_F(NativeGame, MapNamesFillTheTableAndMapActionsFindThemByName) {
    Write("map/map1.cfg.json", "map_names",
          {
              {"count", 2                                                                                                 },
              {"maps",
               Json::array({{{"name", "g01"}, {"title", "Sindain"}, {"add_path", ""}, {"type", 1}, {"sel_type", 1}, {"snd_data_id", 2000}, {"area_no", 2}},
                            {{"name", "s71"}, {"title", "Stop"}, {"add_path", "trn2/s36"}, {"type", 3}, {"sel_type", 6}}})}
    });
    Write("dbg/game1.cfg.json", "game_setup", {
                                                  {"actions", Json::array({{{"action", "map"}, {"map", "s71"}}})}
    });
    Index();
    LoadMapName(1, nullptr);
    char *title = nullptr;
    ASSERT_STREQ(GetMapName(0, &title), "g01");
    EXPECT_STREQ(title, "Sindain");
    EXPECT_STREQ(GetMapName(1, &title), "s71");
    EXPECT_STREQ(title, "Stop");
    EXPECT_EQ(GetMapType(1), 3);

    ScopedGameSave restore;
    char           path[] = "dbg/game1.cfg.json";
    LoadGameConfig(path);
    EXPECT_EQ(SelectArg[LOOP_EDIT], 1);
}

TEST_F(NativeGame, OversizedMapNameTableIsRefused) {
    Write("map/map1.cfg.json", "map_names", {
                                                {"count", 100000       },
                                                {"maps",  Json::array()}
    });
    Index();
    CaptureLoggedStderr();
    LoadMapName(1, nullptr);
    const auto diagnostic = GetLoggedStderr();
    EXPECT_NE(diagnostic.find("map name buffer"), std::string::npos) << diagnostic;
    // With no table loaded, a map has no entry: its title is null and its name the selection fallback.
    char *title = nullptr;
    GetMapName(0, &title);
    EXPECT_EQ(title, nullptr);
}

TEST_F(NativeGame, MovieListGivesTitlesFilesAndDefaultMusic) {
    Write("mv.cfg.json", "movie_list",
          {
              {"movies", Json::array({{{"title", "Opening"}, {"file", "open.mp4"}, {"bgm", 3}}, {{"title", "Ending"}, {"file", "end.mp4"}}})}
    });
    Index();
    const PortMovieEntry *movies = nullptr;
    ASSERT_EQ(PortReadMovieList(&movies), 2);
    EXPECT_STREQ(movies[0].title, "Opening");
    EXPECT_STREQ(movies[0].file, "open.mp4");
    EXPECT_EQ(movies[0].bgm_no, 3);
    EXPECT_STREQ(movies[1].file, "end.mp4");
    EXPECT_EQ(movies[1].bgm_no, -1);
}
