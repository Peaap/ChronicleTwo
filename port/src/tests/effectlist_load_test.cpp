#include "common.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <limits>
#include <span>

#include "assets/data_registry.hpp"
#include "dataread.hpp"
#include "effect.hpp"
#include "effectlist.hpp"
#include "mg_memory.hpp"
#include "mglib.hpp"
#include "platform/datapacks.hpp"
#include "platform/native_60.hpp"
#include "platform/paths.hpp"
#include "platform/texture_catalog.hpp"

namespace {
/**
 * Retains the global texture table storage after this fixture has completed.
 */
alignas(16) std::array<u_long128, 1024> texture_storage;
} // namespace

TEST(EffectListLoad, EntersDirectTextureDocumentsWithoutRetailImageMembers) {
    namespace fs = std::filesystem;
    const auto base = fs::temp_directory_path() / ("effectlist_native_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto previous = PathsDataRoot();
    fs::create_directories(base / "data/effect");
    fs::create_directories(base / "data/effect/map.efp/nested");
    std::ofstream(base / "data/effect/map.efp/pack.json")
        << R"({"schema_version":1,"kind":"asset_directory","texture_members":[{"name":"mist.json","path":"textures/effect/mist-variant.json"}]})";
    const nlohmann::json texture = {
        {"schema_version", 3                                                                                         },
        {"groups",         {0}                                                                                       },
        {"entries",        {{{"name", "effect_native"}, {"pictures", {{{"canvas", {{"width", 2}, {"height", 2}}}}}}}}}
    };
    std::ofstream(base / "data/effect/map.efp/spark.json") << texture.dump(2);
    fs::create_directories(base / "data/textures/effect");
    auto relocated = texture;
    relocated["entries"][0]["name"] = "effect_relocated";
    std::ofstream(base / "data/textures/effect/mist-variant.json") << relocated.dump(2);
    std::ofstream(base / "data/effect/map.efp/unrelated.json") << nlohmann::json({
                                                                                     {"schema_version", 1             },
                                                                                     {"kind",           "sound_bundle"}
    })
                                                                      .dump(2);
    auto nested = texture;
    nested["entries"][0]["name"] = "nested_texture";
    std::ofstream(base / "data/effect/map.efp/nested/other.json") << nested.dump(2);
    DataReadIndex(base / "data");
    mgCMemory textures;
    textures.SetHeapMem(texture_storage.data(), texture_storage.size());
    textures.StartStackMode(MG_STACK_MODE_FIT, texture_storage.size());
    mgTexManager.SetTableBuffer(16, 4, &textures);
    mgTexManager.Initialize(0x1000, -1);
    alignas(16) std::array<u_long128, 256> work{};
    mgCMemory                              memory;
    memory.SetHeapMem(work.data(), work.size());
    memory.StartStackMode(MG_STACK_MODE_FIT, work.size());
    char path[] = "effect/map.efp";
    auto directory = dc2::io::ReadResourceFile(path);
    ASSERT_TRUE(directory);
    CEffectList list;
    list.LoadEFPFile(directory, 0, &memory);
    EXPECT_EQ(list.effect_num, 0);
    char texture_name[] = "effect_native";
    char relocated_name[] = "effect_relocated";
    char nested_name[] = "nested_texture";
    EXPECT_NE(mgTexManager.GetTexture(texture_name, 0), nullptr);
    EXPECT_NE(mgTexManager.GetTexture(relocated_name, 0), nullptr);
    EXPECT_EQ(mgTexManager.GetTexture(nested_name, 0), nullptr);
    mgTexManager.Initialize(0x1000, -1);
    DataReadIndex(previous);
    std::error_code error;
    fs::remove_all(base, error);
}

TEST(EffectListLoad, RejectsEmitterScriptsWhoseParticlePoolExceedsTheArena) {
    namespace fs = std::filesystem;
    const auto base = fs::temp_directory_path() / ("effectlist_overflow_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto previous = PathsDataRoot();
    fs::create_directories(base / "data/effect/overflow.efp");
    std::ofstream(base / "data/effect/overflow.efp/pack.json") << R"({"schema_version":1,"kind":"asset_directory"})";
    nlohmann::json arguments = nlohmann::json::array();
    arguments.push_back({
        {"type",  "int"                          },
        {"value", std::numeric_limits<int>::max()}
    });
    arguments.push_back({
        {"type",  "int"},
        {"value", 8    }
    });
    const nlohmann::json script = {
        {"commands", nlohmann::json::array({{{"command", "BUFFER_SIZE"}, {"args", arguments}}})}
    };
    std::ofstream(base / "data/effect/overflow.efp/huge.em") << script.dump();
    DataReadIndex(base / "data");

    alignas(16) std::array<u_long128, 256> storage{};
    mgCMemory                              memory;
    memory.SetHeapMem(storage.data(), static_cast<int>(storage.size()));
    ASSERT_NE(memory.StartStackMode(MG_STACK_MODE_FIT, static_cast<int>(storage.size())), nullptr);
    char path[] = "effect/overflow.efp";
    auto directory = dc2::io::ReadResourceFile(path);
    ASSERT_TRUE(directory);
    const int   before = memory.stack_used;
    CEffectList list;
    list.LoadEFPFile(directory, 0, &memory);
    EXPECT_EQ(list.effect_num, 0);
    EXPECT_EQ(list.managers, nullptr);
    EXPECT_EQ(memory.stack_used, before);

    DataReadIndex(previous);
    std::error_code error;
    fs::remove_all(base, error);
}

TEST(NativeEffectTiming, ParticleMotionAndAtlasFramesUseElapsedTime) {
    mgCTexture texture;
    EFFECT_PARAM initial;
    InitEffectParam(&initial);
    initial.texture = &texture;
    initial.life = 4;
    initial.pos[0] = 3.0f;
    initial.velo[0] = 6.0f;
    initial.velo_mul[0] = 0.81f;
    initial.acc[0] = 2.0f;
    initial.acc_mul[0] = 0.64f;
    initial.svelo[1] = 0.5f;
    initial.tex_get_type = 1;
    initial.tex_frame = 1;

    CEffect authored;
    CEffect native;
    CEffect menu;
    authored.SetEffect(&initial);
    native.SetEffect(&initial);
    menu.SetEffect(&initial);
    const auto advance = [](CEffect &effect, float elapsed) {
        const native60::ScopedSimulationScale scale(elapsed / native60::StepFraction());
        effect.Step(1);
    };
    advance(authored, 1.0f);
    advance(native, 0.5f);
    advance(menu, 0.25f);
    EXPECT_GT(menu.pos[0], initial.pos[0]);
    EXPECT_LT(menu.pos[0], native.pos[0]);
    EXPECT_LT(native.pos[0], authored.pos[0]);
    advance(native, 0.5f);
    for (int field = 1; field < 4; ++field) advance(menu, 0.25f);
    for (const auto *particle : {&native, &menu}) {
        EXPECT_NEAR(particle->pos[0], authored.pos[0], 0.0001f);
        EXPECT_NEAR(particle->param.velo[0], authored.param.velo[0], 0.0001f);
        EXPECT_NEAR(particle->param.acc[0], authored.param.acc[0], 0.0001f);
        EXPECT_FLOAT_EQ(particle->scale[1], authored.scale[1]);
        EXPECT_EQ(particle->tex_index, 0);
    }

    advance(native, 0.5f);
    EXPECT_EQ(native.tex_index, 0);
    advance(native, 0.5f);
    EXPECT_EQ(native.tex_index, 1);
}

TEST(NativeEffectTiming, ParticleEmitterSpawnsOncePerAuthoredRepeatInterval) {
    mgCTexture texture;
    std::array<CEffect, 4> particles;
    CEffectCtrl emitter;
    emitter.texture = &texture;
    emitter.entry = 1;
    emitter.num = 1;
    emitter.count = 8;
    emitter.repeat = 1;
    emitter.repeat_wait = emitter.repeat_wait_now = 1;
    emitter.tex_get_type = 1;
    emitter.Run();

    const native60::ScopedSimulationScale half_step(0.5f / native60::StepFraction());
    for (int field = 1; field <= 4; ++field) {
        emitter.Ctrl(particles.data(), static_cast<int>(particles.size()));
        EXPECT_EQ(emitter.repeat_cnt, field / 2);
    }
    EXPECT_NE(particles[0].active, 0);
    EXPECT_NE(particles[1].active, 0);
    EXPECT_EQ(particles[2].active, 0);
}
