#include "common.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <string>

#include "assets/data_registry.hpp"
#include "audio/spatial.hpp"
#include "audio/acoustics.hpp"
#include "automap.hpp"
#include "mainloop.hpp"
#include "mg_memory.hpp"
#include "platform/datapacks.hpp"
#include "scenesnd.hpp"
#include "texture_source.hpp"

namespace {
using Json = nlohmann::json;

/**
 * Supplies scene sound tables without loading game state or proprietary resources.
 */
class SceneAudio : public testing::Test {
protected:
    std::unique_ptr<CScene> scene = std::make_unique<CScene>();

    static Json Reverbs() {
        return {
            {"schema_version", 1                                                     },
            {"kind",           "scene_reverb"                                        },
            {"rows",           Json::array({{{"id", 7}, {"type", 4}, {"depth", 23}}})}
        };
    }

    static Json Routes() {
        return {
            {"schema_version", 1                                                                                                                                                                                                                      },
            {"kind",           "scene_sound_routes"                                                                                                                                                                                                   },
            {"rows",           Json::array({{{"id", 1000}, {"bgm_no", 12}, {"se_base", -2}, {"se_battle", 3}, {"se_env", 8}, {"env_bgm", -1}, {"env_vol", 91}, {"se_src", {-2, -1, -1, -1, -1, -1, -1, -1}}, {"event_se", {4, 9}}, {"reverb_id", 7}}})}
        };
    }

    void Reverb(const Json &document) {
        auto text = document.dump(2);
        TextureSourceForget(text.data());
        scene->LoadSndRevInfo(text.data(), static_cast<int>(text.size()));
    }

    void Route(const Json &document) {
        auto text = document.dump(2);
        TextureSourceForget(text.data());
        scene->LoadSndFileInfo(text.data(), static_cast<int>(text.size()));
    }
};
} // namespace

TEST(SceneAudioSpatial, StereoFollowsYawAndKeepsDistanceIndependentOfSide) {
    game_audio::Listener listener;
    const float eye[]{2, 1, 4}, forward[]{0, 0, -2}, backward[]{0, 0, 1}, up[]{0, 1, 0};
    const float left[]{-4, 1, 4}, right[]{8, 1, 4}, front[]{2, 1, -2};
    listener.Set(eye, forward);
    const auto mix = listener.At(right, 2, 10);
    EXPECT_FLOAT_EQ(mix.volume, .5f);
    EXPECT_FLOAT_EQ(mix.pan, .85f);
    EXPECT_FLOAT_EQ(mix.direction.x, 1);
    EXPECT_FLOAT_EQ(listener.At(front, 2, 10).direction.z, -1);
    EXPECT_FLOAT_EQ(listener.At(left, 2, 10).pan, -mix.pan);
    EXPECT_FLOAT_EQ(listener.At(front, 2, 10).pan, 0);
    EXPECT_FLOAT_EQ(listener.At(front, 2, 10).volume, mix.volume);
    listener.Set(eye, backward);
    EXPECT_FLOAT_EQ(listener.At(front, 2, 10).direction.z, 1);
    EXPECT_FALSE(listener.At(eye, 2, 10).direction.Positioned());
    EXPECT_FLOAT_EQ(listener.At(right, 2, 10).pan, -mix.pan);
    listener.Set(eye, up);
    EXPECT_FLOAT_EQ(listener.At(right, 2, 10).pan, -mix.pan);
    listener.Set(nullptr, nullptr);
    EXPECT_FLOAT_EQ(listener.At(right, 2, 10).pan, 0);
    EXPECT_FLOAT_EQ(listener.At(right, 2, 10).volume, 1);
}

TEST(SceneAudioSpatial, LineUsesClosestPointAndHandlesInvalidOrCoincidentSources) {
    game_audio::Listener listener;
    const float eye[]{0, 0, 0}, forward[]{0, 0, -1};
    const float a[]{-3, 0, -4}, b[]{3, 0, -4}, c[]{6, 0, -4};
    const float invalid[]{0, std::numeric_limits<float>::quiet_NaN(), 0};
    listener.Set(eye, forward);
    EXPECT_FLOAT_EQ(listener.Along(a, b, 2, 6).volume, .5f);
    EXPECT_FLOAT_EQ(listener.Along(a, b, 2, 6).pan, 0);
    EXPECT_FLOAT_EQ(listener.Along(c, b, 2, 6).volume, .25f);
    EXPECT_FLOAT_EQ(listener.Along(b, b, 2, 6).pan, listener.At(b, 2, 6).pan);
    EXPECT_FLOAT_EQ(listener.At(eye, 0, 0).volume, 1);
    EXPECT_FLOAT_EQ(listener.At(eye, 0, 0).pan, 0);
    EXPECT_FLOAT_EQ(listener.At(a, 2, 5).volume, 0);
    EXPECT_FLOAT_EQ(listener.At(a, 2, 1).volume, 0);
    EXPECT_FLOAT_EQ(listener.At(invalid, 0, 8).volume, 0);
    EXPECT_FLOAT_EQ(listener.At(nullptr, 0, 8).volume, 1);
}

TEST(SceneAudioSpatial, AcousticProfilesAndLoopAggregation) {
    using namespace game_audio;
    const auto outside = TownRoom(false, false, 4, 90);
    const auto inside = TownRoom(true, false, 2, 40);
    EXPECT_GT(inside.gain, outside.gain);
    EXPECT_GT(TownRoom(true, false, 4, 40).decay, inside.decay);
    EXPECT_NE(TownRoom(false, true, 0, 0), outside);
    for (int i = 0; i < 7; ++i) {
        EXPECT_GT(DungeonRoom(i).gain, 0);
        for (int j = 0; j < i; ++j) EXPECT_NE(DungeonRoom(i), DungeonRoom(j));
    }
    EXPECT_EQ(DungeonRoom(-1), DungeonRoom(7));
    MapSource loop;
    loop.Add(.75f, 0, {0, 0, -1, 100, 0});
    loop.Add(.25f, 0, {0, 0, -1, 900, 1});
    EXPECT_FLOAT_EQ(loop.Mix().direction.distance, 300);
    EXPECT_FLOAT_EQ(loop.Mix().direction.occlusion, .25f);
}

TEST(SceneAudioSpatial, WallRayIsTwoSidedAndExcludesEmitterSurface) {
    CCPoly wall{};
    wall.vertex[0][1] = -50;
    wall.vertex[0][2] = -50;
    wall.vertex[1][1] = 50;
    wall.vertex[1][2] = -50;
    wall.vertex[2][2] = 50;
    wall.normal[0] = 1;
    const float a[]{-100, 0, 0}, b[]{100, 0, 0}, edge[]{0, 0, 0}, miss[]{100, 0, 200};
    EXPECT_TRUE(game_audio::WallBlocks(&wall, 1, a, b));
    EXPECT_TRUE(game_audio::WallBlocks(&wall, 1, b, a));
    EXPECT_FALSE(game_audio::WallBlocks(&wall, 1, a, edge));
    EXPECT_FALSE(game_audio::WallBlocks(&wall, 1, a, miss));
}

TEST(SceneAudioSpatial, OpeningDungeonDoorOnlyClearsTheLinkedEdge) {
    struct Edge { unsigned link, wall; float source[3]; };
    const Edge edges[] = {
        {AUTOMAP_LINK_POS_X, AUTOMAP_WALL_POS_X, {150, 0, 0}},
        {AUTOMAP_LINK_NEG_X, AUTOMAP_WALL_NEG_X, {-150, 0, 0}},
        {AUTOMAP_LINK_POS_Z, AUTOMAP_WALL_POS_Z, {0, 0, 150}},
        {AUTOMAP_LINK_NEG_Z, AUTOMAP_WALL_NEG_Z, {0, 0, -150}},
    };
    const float eye[]{0, 0, 0};
    for (auto &e : edges) {
        EXPECT_TRUE(game_audio::DoorBlocks(eye, e.source, 0, 0, 100, 120, e.link, 15));
        EXPECT_FALSE(game_audio::DoorBlocks(eye, e.source, 0, 0, 100, 120, e.link, 15 & ~e.wall));
        EXPECT_FALSE(game_audio::DoorBlocks(eye, e.source, 500, 500, 100, 120, e.link, 15));
    }
}

TEST(SceneAudioSpatial, LoudLateSourcesWinAndSimilarLevelsKeepTheCurrentLoop) {
    std::array<game_audio::MapSource, 6> sources{};
    for (int i = 0; i < 6; ++i) sources[i].id = i;
    sources[0].Add(.1f, 0);
    sources[1].Add(.51f, 0);
    sources[2].Add(.5f, 0);
    sources[2].playing = true;
    sources[3].Add(.6f, 0);
    sources[4].Add(.6f, 0);
    sources[5].Add(.5f, -1);
    sources[5].Add(1, 1);
    sources[5].Add(1, std::numeric_limits<float>::quiet_NaN());
    std::ranges::partial_sort(sources, sources.begin() + 4, game_audio::MapSource::Stronger);
    EXPECT_EQ(sources[0].id, 5);
    EXPECT_FLOAT_EQ(sources[0].Mix().volume, 1);
    EXPECT_FLOAT_EQ(sources[0].Mix().pan, 1.f / 3);
    EXPECT_EQ(sources[1].id, 3);
    EXPECT_EQ(sources[2].id, 4);
    EXPECT_EQ(sources[3].id, 2);
}

TEST_F(SceneAudio, UnloadRetiresLoopsEvenAfterTheFrameRequestsWereCleared) {
    scene->se_src_play_no[2] = 7;
    scene->se_src_play_flag[2] = 1;
    scene->PrePlaySeSrc();
    scene->StopSeSrc();
    EXPECT_EQ(scene->se_src_play_no[2], -1);
    EXPECT_EQ(scene->se_src_play_flag[2], 0);
}

TEST_F(SceneAudio, DirectTablesPreserveMapRoutingAndResolveReverbOverrides) {
    Reverb(Reverbs());
    Route(Routes());
    ASSERT_EQ(scene->snd_rev_num, 1);
    ASSERT_EQ(scene->snd_file_num, 1);
    const auto &route = scene->snd_file[0];
    EXPECT_EQ(route.id, 1000);
    EXPECT_EQ(scene->GetDefBgmNo(1000), 12);
    EXPECT_EQ(route.se_base, SND_FILE_NO_KEEP);
    EXPECT_EQ(route.se_battle, 3);
    EXPECT_EQ(route.se_env, 8);
    EXPECT_EQ(route.env_bgm, -1);
    EXPECT_EQ(route.env_vol, 91);
    EXPECT_EQ(route.se_src[0], SND_FILE_NO_KEEP);
    EXPECT_EQ(route.se_src[7], -1);
    EXPECT_EQ(route.reverb_type, 4);
    EXPECT_EQ(route.reverb_depth, 23);
    const auto event_path = scene->GetDefEventSeFile(1000);
    ASSERT_TRUE(event_path);
    EXPECT_EQ(*event_path, "snd2/event/ev_004_009.sound.json");
    auto override = Reverbs();
    override["rows"][0]["depth"] = 77;
    Reverb(override);
    Route(Routes());
    EXPECT_EQ(scene->snd_file[0].reverb_depth, 77);
}

TEST_F(SceneAudio, GeneratedPathsAreOwnedAndHandleExtremeNumbers) {
    Reverb(Reverbs());
    Route(Routes());
    EXPECT_EQ(scene->GetBgmFile(std::numeric_limits<int>::max()), "snd2/bgm/bg_2147483647.sound.json");
    EXPECT_EQ(scene->GetSeSrcFile(std::numeric_limits<int>::min()), "snd2/ob/ob_00-2147483648.sound.json");
    EXPECT_FALSE(scene->GetDefEventSeFile(999).has_value());

    auto routes = Routes();
    routes["rows"][0]["event_se"] = {std::numeric_limits<std::int16_t>::min(), std::numeric_limits<std::int16_t>::max()};
    Route(routes);
    const auto event_path = scene->GetDefEventSeFile(1000);
    ASSERT_TRUE(event_path);
    EXPECT_EQ(*event_path, "snd2/event/ev_00-32768_32767.sound.json");
}

TEST_F(SceneAudio, MalformedAndOversizedDocumentsDoNotPartiallyReplaceTables) {
    Reverb(Reverbs());
    Route(Routes());
    auto malformed = Routes();
    malformed["rows"][0]["bgm_no"] = 42;
    malformed["rows"].push_back(malformed["rows"][0]);
    malformed["rows"][1]["se_src"] = {1, 2};
    Route(malformed);
    EXPECT_EQ(scene->snd_file_num, 1);
    EXPECT_EQ(scene->snd_file[0].bgm_no, 12);
    auto oversized = Routes();
    oversized["rows"] = Json::array();
    for (int index = 0; index < 513; ++index) {
        oversized["rows"].push_back(Routes()["rows"][0]);
    }
    Route(oversized);
    EXPECT_EQ(scene->snd_file_num, 1);
    auto invalid = Reverbs();
    invalid["rows"][0]["depth"] = std::numeric_limits<std::uint64_t>::max();
    Reverb(invalid);
    EXPECT_EQ(scene->snd_rev_num, 1);
    EXPECT_EQ(scene->snd_rev[0].depth, 23);
}

TEST_F(SceneAudio, MalformedDatapackFallsThroughToValidBaseTable) {
    const auto previous = datapacks::Root();
    const auto root = std::filesystem::temp_directory_path() / ("scene_audio_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root / "data/snd2");
    std::filesystem::create_directories(root / "GeoraMod/test/snd2");
    std::ofstream(root / "data/snd2/rev.json") << Reverbs().dump(2);
    std::ofstream(root / "GeoraMod/test/snd2/rev.json") << "invalid JSON";
    std::ofstream(root / "GeoraMod/mods.json") << Json({
                                                                 {"schema_version", 1       },
                                                                 {"load_order",     {"test"}}
    })
                                                            .dump(2);
    datapacks::Load(root / "data");
    std::string text = "invalid JSON";
    DataReadRegisterAsset(text.data(), "snd2/rev.json", text.size());
    scene->LoadSndRevInfo(text.data(), static_cast<int>(text.size()));
    EXPECT_EQ(scene->snd_rev_num, 1);
    EXPECT_EQ(scene->snd_rev[0].depth, 23);
    DataReadRegisterBuffer(text.data(), 0);
    TextureSourceForget(text.data());
    if (previous.empty()) {
        datapacks::Clear();
    } else {
        datapacks::Load(previous);
    }
    std::error_code error;
    std::filesystem::remove_all(root, error);
}

TEST(SceneReadStorage, ResetAndAddressReuseCannotReviveAnOldSceneWorkspace) {
    std::array<u_long128, 64> storage{};
    mgCMemory                 memory;
    memory.stSetBuffer(storage.data(), static_cast<int>(storage.size()));
    auto *first = memory.Alloc(8);
    ASSERT_NE(first, nullptr);
    CScene scene;
    scene.read_buffer_storage = dc2::memory::ArenaBuffer::Bind(memory, dc2::memory::AllocationBytes(memory, first));
    ASSERT_FALSE(scene.GetReadBufferBytes().empty());
    memory.stReset();
    EXPECT_TRUE(scene.GetReadBufferBytes().empty());
    auto *reused = memory.Alloc(8);
    ASSERT_EQ(reused, first);
    EXPECT_TRUE(scene.GetReadBufferBytes().empty());
    scene.read_buffer_storage = dc2::memory::ArenaBuffer::Bind(memory, dc2::memory::AllocationBytes(memory, reused));
    EXPECT_FALSE(scene.GetReadBufferBytes().empty());
}

TEST(SceneReadStorage, UnalignedWorkspaceIsRejectedBeforeAnyTypedReaderReceivesIt) {
    std::array<u_long128, 64> storage{};
    mgCMemory                 memory;
    memory.stSetBuffer(storage.data(), static_cast<int>(storage.size()));
    auto *data = memory.Alloc(8);
    ASSERT_NE(data, nullptr);
    CScene     scene;
    const auto bytes = dc2::memory::AllocationBytes(memory, data);
    scene.read_buffer_storage = dc2::memory::ArenaBuffer::Bind(memory, bytes.subspan(1));
    EXPECT_TRUE(scene.GetReadBufferBytes().empty());
}

TEST(SceneReadStorage, TitleWorkspaceResetRequiresRenewingTheGlobalAndSceneLeases) {
    std::array<u_long128, 128> storage{};
    mgCMemory                  backing;
    backing.stSetBuffer(storage.data(), static_cast<int>(storage.size()));
    auto *workspace = backing.Alloc(64);
    ASSERT_NE(workspace, nullptr);
    mgCMemory reader;
    reader.stSetChildBuffer(backing, workspace, 64);
    ASSERT_EQ(dc2::memory::RemainingBytes(reader).size(), 64 * sizeof(u_long128));
    auto scene = std::make_unique<CScene>();
    BindReadBuffer(dc2::memory::RemainingBytes(reader), reader, &backing);
    scene->read_buffer_storage = ReadBufferLease();
    const auto previous = scene->read_buffer_storage;
    ASSERT_EQ(scene->GetReadBufferBytes().size(), 64 * sizeof(u_long128));

    reader.stClearUsed();
    EXPECT_TRUE(ReadBufferBytes().empty());
    EXPECT_TRUE(scene->GetReadBufferBytes().empty());
    BindReadBuffer(dc2::memory::RemainingBytes(reader), reader, &backing);
    scene->read_buffer_storage = ReadBufferLease();
    EXPECT_EQ(scene->GetReadBufferBytes().size(), 64 * sizeof(u_long128));
    EXPECT_EQ(scene->GetReadBufferBytes().data(), ReadBufferBytes().data());
    EXPECT_TRUE(previous.Bytes().empty());

    reader.stReset();
    EXPECT_TRUE(scene->GetReadBufferBytes().empty());
    BindReadBuffer({}, reader);
}

TEST(SceneStackStorage, PhysicalBoundsOverrideAForgedDeclaredStackCount) {
    auto      scene = std::make_unique<CScene>();
    mgCMemory memory;
    scene->stack_num = std::numeric_limits<int>::max();
    auto *previous_work = scene->work_stack;
    scene->SetStack(12, &memory);
    EXPECT_EQ(scene->work_stack, previous_work);
    EXPECT_EQ(scene->GetStack(12), nullptr);
    scene->AssignStack(std::numeric_limits<int>::max());
    scene->AssignStack(-1);
}

TEST(SceneStackStorage, AssignedTailDependsOnItsExplicitPrecedingArena) {
    auto                      scene = std::make_unique<CScene>();
    std::array<u_long128, 64> storage{};
    mgCMemory                 parent;
    mgCMemory                 child;
    parent.stSetBuffer(storage.data(), static_cast<int>(storage.size()));
    scene->SetStack(1, &parent);
    scene->SetStack(2, &child);
    scene->AssignStack(2);
    EXPECT_EQ(child.stGetTop(), parent.stGetTop());
    EXPECT_EQ(child.stack_size, parent.stGetRest());
    EXPECT_EQ(scene->stack_no, 2);
    parent.stReset();
    EXPECT_EQ(child.stGetTop(), nullptr);
}
