#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "actionchara.hpp"
#include "assets/data_registry.hpp"
#include "dataread.hpp"
#include "inventmn.hpp"
#include "ui/idea_book.hpp"
#include "menuchr.hpp"
#include "menucls1.hpp"
#include "menucommon.hpp"
#include "menudraw.hpp"
#include "menumain.hpp"
#include "menusys.hpp"
#include "mg_memory.hpp"
#include "mg_texture.hpp"
#include "mglib.hpp"
#include "platform/datapacks.hpp"
#include "platform/native_60.hpp"
#include "platform/paths.hpp"
#include "scoped_global_object.hpp"
#include "stubs/inventmn.hpp"
#include "texture_source.hpp"

namespace {
/**
 * Supplies actual native menu documents and a versioned directory marker.
 */
struct MenuDirectory {
    std::filesystem::path root;               /**< Temporary native data directory. */
    std::filesystem::path previous;           /**< Datapack root restored after the fixture. */
    std::string           previous_directory; /**< Asset directory restored after the fixture. */
    std::string           metadata;           /**< Actual pack.json bytes supplied to the game. */
    std::size_t           script_size;        /**< Actual native inventory script byte count. */

    MenuDirectory() : previous(datapacks::Root()), previous_directory(GetCurrentDir()) {
        using Json = nlohmann::json;
        if (previous.empty()) {
            previous = PathsDataRoot();
        }

        root = std::filesystem::temp_directory_path() / ("chronicle_menu_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        const auto directory = root / "data/menu/fixture.pak";
        std::filesystem::create_directories(directory);
        const Json forms = {
            {"schema_version", 2                                                                                                                                                                                                                        },
            {"kind",           "menu_layout"                                                                                                                                                                                                            },
            {"operations",     Json::array({{{"op", "allocate_forms"}, {"count", 1}}, {{"op", "form_offset"}, {"index", 0}}, {{"op", "form"}, {"name", "poly_chr0"}, {"settings", Json::array()}, {"parts", Json::array()}}, {{"op", "init_drawlist"}}})}
        };
        const Json script = {
            {"schema_version", 2              },
            {"kind",           "menu_commands"},
            {"blocks",         Json::array()  }
        };
        metadata = Json({
                            {"schema_version", 1                },
                            {"kind",           "asset_directory"}
        })
                       .dump(2);
        std::ofstream(directory / "pack.json") << metadata;
        std::ofstream(directory / "inv_bg.json") << Json({
                                                             {"schema_version", 3            },
                                                             {"groups",         {0}          },
                                                             {"entries",        Json::array()}
        })
                                                        .dump(2);
        std::ofstream(directory / "invent.cfg.json") << forms.dump(2);
        std::ofstream(directory / "inv_com.cfg.json") << script.dump(2);
        std::ofstream(directory / "inv6.lst") << "DATATABLESET 1; DATASET 42,1,2,3,210,5,0,1.0,2.0,3.0,4.0;";
        for (const auto *name : {"dc2album.gltf", "dc2album_c.gltf", "dc2album_d.gltf"}) {
            std::ofstream(directory / name, std::ios::binary) << "icon";
        }
        script_size = std::filesystem::file_size(directory / "inv_com.cfg.json");
        DataReadIndex(root / "data");
        SetCurrentDir(nullptr);
        DataReadRegisterAsset(metadata.data(), "menu/fixture.pak/pack.json", metadata.size());
    }

    ~MenuDirectory() {
        TextureSourceForget(metadata.data());
        DataReadRegisterBuffer(metadata.data(), 0);
        if (previous.empty()) {
            DataReadIndex(root / "absent");
            datapacks::Clear();
        } else {
            DataReadIndex(previous);
        }
        SetCurrentDir(previous_directory.data());
        std::filesystem::remove_all(root);
    }
};

TEST(InventMenu, PendingPhotoPageDoesNotFinishCharacterLoadingBeforeItsFormsExist) {
    auto         menu = std::make_unique<CMenuInvent>();
    CActionChara character;
    character.Initialize(nullptr);
    MenuActionChara[0] = &character;
    MenuActionChara[3] = nullptr;
    menu->photo_only = 1;
    menu->opened = false;
    menu->chara_load_step = INVENT_CHARA_LOAD_WAIT;
    menu->poly_chr_form[0] = nullptr;
    menu->script = nullptr;
    menu->script_size = 0;
    menu->tex_block[1] = -1;
    StartReadBG();

    menu->LoadCharaCheck();

    EXPECT_EQ(menu->chara_load_step, INVENT_CHARA_LOAD_WAIT);
    EXPECT_EQ(menu->poly_chr_form[0], nullptr);
    MenuActionChara[0] = nullptr;
}
} // namespace

TEST(InventMenu, ThinkingAndJingleUseElapsedTime) {
    dc2::test::ScopedGlobalObject<MenuCommonInfo> keys;
    auto menu = std::make_unique<CMenuInvent>();
    menu->mode = MENU_ASK_MODE_CREATE;
    menu->step = INVENT_CREATE_STEP_WAIT_START;
    menu->create_wait_time = 124.0f;
    menu->create_load_state = INVENT_CREATE_LOAD_DONE;
    const int updates_per_step = native60::Enabled() ? native60::authored_fields : 1;
    for (int i = 1; i < 124 * updates_per_step; ++i) {
        menu->IsCreateObject(menu->mode, 0);
        ASSERT_EQ(menu->step, INVENT_CREATE_STEP_WAIT_START);
    }
    menu->IsCreateObject(menu->mode, 0);
    EXPECT_EQ(menu->step, INVENT_CREATE_STEP_SHOW_READY);

    menu->step = INVENT_CREATE_STEP_SHOW;
    menu->create_partial_match = 0;
    menu->create_success = false;
    menu->jingle_state = true;
    menu->jingle_pending = false;
    for (int i = 1; i < 211 * updates_per_step; ++i) {
        menu->IsCreateObject(menu->mode, 0);
        ASSERT_TRUE(menu->jingle_state);
    }
    menu->IsCreateObject(menu->mode, 0);
    EXPECT_FALSE(menu->jingle_state);
}

TEST(InventMenu, ScrollCoversTheSameDistanceAcrossCadences) {
    float position = 0.0f;
    const int updates_per_step = native60::Enabled() ? native60::authored_fields : 1;
    for (int i = 0; i < updates_per_step; ++i) {
        const float previous = position;
        CalcMenu1(100.0f, &position, 4.0f, 0.0f, 0);
        EXPECT_GT(position, previous);
    }
    EXPECT_NEAR(position, 25.0f, 0.0001f);
}

TEST(InventMenu, InventionModelGrowsToItsConfiguredScale) {
    auto menu = std::make_unique<CMenuInvent>();
    CActionChara model;
    model.Initialize(nullptr);
    menu->mode = MENU_ASK_MODE_CREATE;
    menu->step = INVENT_CREATE_STEP_SHOW;
    menu->create_load_state = INVENT_CREATE_LOAD_DONE;
    menu->create_success = true;
    menu->create_partial_match = 0;
    menu->create_chara = &model;
    menu->create_scale = 1.2f;
    const int updates_per_step = native60::Enabled() ? native60::authored_fields : 1;

    for (int i = 1; i <= 3 * updates_per_step; ++i) {
        menu->IsCreateObject(menu->mode, 0);
        EXPECT_NEAR(menu->create_scale_in, 0.4f * i / updates_per_step, 0.0001f);
    }
    EXPECT_EQ(menu->create_show_phase, 1);
}

TEST(InventMenu, LoadsNativeFolderFormsAndRecipesBeforeAttachingThePhotoCharacter) {
    std::vector<u_long128> storage(4096);
    std::vector<u_long128> texture_storage(4096);
    mgCMemory              textures;
    textures.stSetBuffer(texture_storage.data(), texture_storage.size());
    mgTexManager.SetTableBuffer(64, 8, &textures);
    mgTexManager.Initialize(0x1000, -1);
    dc2::test::ScopedGlobalObject<MenuPosData> positions_owner;
    auto                                      &positions = positions_owner.Get();
    positions.Initialize();
    dc2::test::ScopedGlobalObject<MenuMoveItemPtr> move_owner;
    auto                                          &move = move_owner.Get();
    dc2::test::ScopedGlobalObject<InventManagePt>  recipes_owner;
    auto                                          &recipes = recipes_owner.Get();
    auto                                           photos = dc2::test::BindGlobalOwner<InventUserDataPtr>(std::make_unique<CInventUserData>());
    photos->ResetAddress();
    auto menu = std::make_unique<CMenuInvent>();
    menu->data_stack.stSetBuffer(storage.data(), storage.size());
    menu->tex_block[3] = 1;
    MenuDirectory directory;
    const auto    document = dc2::io::ReadFile("menu/fixture.pak/pack.json");
    ASSERT_TRUE(document);
    menu->EnterDataMenu(document);

    EXPECT_NE(menu->poly_chr_form[0], nullptr);
    EXPECT_EQ(positions.form_num, 1);
    ASSERT_EQ(recipes.num, 1);
    EXPECT_EQ(recipes.table[0].item_id, 42);
    EXPECT_EQ(recipes.table[0].materials.material[0].num, 5);
    EXPECT_EQ(menu->script_size, static_cast<int>(directory.script_size));
    CMemoryCardManager manager;
    manager.SetIconData(menu->icon_data, 1);
    menu.reset();
    datapacks::Clear();
    for (const auto &icon : manager.icon) {
        const auto bytes = icon.resource.Bytes();
        ASSERT_EQ(bytes.size(), 4u);
        EXPECT_EQ(std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size()), "icon");
    }
    mgTexManager.Initialize(0x1000, -1);
}

TEST(IdeaBook, PreservesExistingSlotsAndLearnsEachNamedIdeaOnce) {
    short known[512]{42, 0, 9};
    char name[] = "Idea";
    PIC_NAME_INFO entries[]{{9,0,name}, {1,0,name}, {1,0,name}, {2028,0,name},
                            {0,0,name}, {INVENT_NETA_ID_DUMMY,0,name}, {3,0,nullptr}};
    EXPECT_EQ(idea_book::Fill(known, entries), 2);
    EXPECT_EQ(known[0], 42);
    EXPECT_EQ(known[1], 1);
    EXPECT_EQ(known[2], 9);
    EXPECT_EQ(known[3], 2028);
    EXPECT_EQ(idea_book::Fill(known, entries), 0);
    EXPECT_EQ(known[4], 0);
}

TEST(IdeaBook, LeavesBookUntouchedWhenOnlySomeEntriesWouldFit) {
    short known[512]{};
    for (int i = 0; i < 511; ++i) known[i] = i + 1;
    char name[] = "Idea";
    PIC_NAME_INFO entries[]{{2027,0,name}, {2028,0,name}};
    EXPECT_EQ(idea_book::Fill(known, entries), -1);
    EXPECT_EQ(known[511], 0);
}
