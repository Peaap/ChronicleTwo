#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>

#include "dng_effect.hpp"
#include "dng_object.hpp"
#include "editeff.hpp"
#include "effscript.hpp"
#include "funcpoint.hpp"
#include "mapparts.hpp"
#include "menudraw.hpp"
#include "mg_camera.hpp"
#include "mg_memory.hpp"
#include "native_script_program.hpp"
#include "platform/native_60.hpp"
#include "pot.hpp"
#include "runscript.hpp"

void SetEffectScriptFunc();
int  SetEffectScript(CRunScript *script, std::span<u8> program, mgCMemory *memory);

TEST(DungeonEffectsTiming, PalettePulseChangesOnEachUpdateAndRepeatsAtTheAuthoredRate) {
    const int original_fields = native60::authored_fields;
    const int fields_per_update = native60::FieldsPerFrame(2);
    CPalletAnime palette{};
    palette.SetAnim(128, 0, 0, 1, 2, 1);
    float base[4]{};
    float color[4]{};
    for (int field = fields_per_update; field < 8; field += fields_per_update) {
        palette.Step();
        EXPECT_TRUE(palette.CreatPallet(color, base));
        EXPECT_NEAR(color[0], 128.0f * std::sin(PI * (field % 4) / 4.0f), 0.0001f);
    }
    palette.Step();
    EXPECT_FALSE(palette.CreatPallet(color, base));
    native60::FieldsPerFrame(original_fields);
}

TEST(DungeonEffectMemory, ThunderTravelsTheAuthoredDistanceBeforeExpiring) {
    const int original_fields = native60::authored_fields;
    const int fields_per_frame = native60::FieldsPerFrame(2);
    CThunder thunder{};
    thunder.active = 1;
    thunder.live_num = 1;
    auto &spark = thunder.spark[0];
    spark.life = 2.0f;
    spark.velocity[0] = 4.0f;
    spark.spin = 2.0f;
    spark.scale = 1.0f;
    for (int fields = fields_per_frame; fields <= 4; fields += fields_per_frame) {
        thunder.Step();
        EXPECT_FLOAT_EQ(spark.pos[0], 2.0f * fields);
        EXPECT_FLOAT_EQ(spark.angle, static_cast<float>(fields));
        EXPECT_FLOAT_EQ(spark.life, 2.0f - 0.5f * fields);
        EXPECT_EQ(thunder.active != 0, fields < 4);
    }
    native60::authored_fields = original_fields;
}

TEST(DungeonEffectMemory, IceAndFireMoveEachUpdateAndMatchTheAuthoredFirstStep) {
    const int original_fields = native60::authored_fields;
    const int fields_per_frame = native60::FieldsPerFrame(2);

    CChillAfterHit chill{};
    chill.active = 1;
    chill.piece_num = 1;
    auto &shard = chill.piece[0];
    shard.velocity[0] = 8.0f;
    shard.damping = 0.75f;
    shard.move_time = 20;
    shard.alpha = 100;
    shard.spin = 1.0f;

    CFireAfterHit fire{};
    fire.active = 1;
    fire.flame_num = 1;
    auto &flame = fire.flame[0];
    flame.alpha = 100;
    flame.velocity[0] = 8.0f;
    flame.velocity[1] = 2.0f;
    flame.size = 10.0f;

    for (int fields = fields_per_frame; fields <= 2; fields += fields_per_frame) {
        const float previous_shard_x = shard.pos[0];
        const float previous_flame_x = flame.pos[0];
        chill.Step();
        fire.Step();
        EXPECT_GT(shard.pos[0], previous_shard_x);
        EXPECT_GT(flame.pos[0], previous_flame_x);
    }
    EXPECT_NEAR(shard.pos[0], 6.0f, 0.0001f);
    EXPECT_NEAR(shard.angle, 1.0f, 0.0001f);
    EXPECT_FLOAT_EQ(shard.trail[0], 0.0f);
    EXPECT_NEAR(flame.pos[0], 8.0f * 0.94f, 0.0001f);
    EXPECT_NEAR(flame.pos[1], 1.5f, 0.0001f);
    EXPECT_NEAR(flame.size, 9.4f, 0.0001f);
    native60::authored_fields = original_fields;
}

TEST(DungeonEffectsTiming, IceStartsFadingWhenAnAuthoredStepWouldStopItsTravel) {
    const int original_fields = native60::authored_fields;
    const int fields_per_update = native60::FieldsPerFrame(2);
    CChillAfterHit chill{};
    chill.active = 1;
    chill.piece_num = 1;
    auto &shard = chill.piece[0];
    shard.velocity[0] = 0.85f;
    shard.damping = 0.75f;
    shard.move_time = 10.0f;
    shard.alpha = 100.0f;
    shard.fade_speed = 4.0f;

    for (int field = fields_per_update; field <= 2; field += fields_per_update) {
        chill.Step();
        EXPECT_FLOAT_EQ(shard.pos[0], 0.0f);
        EXPECT_FLOAT_EQ(shard.alpha, 100.0f - 2.0f * field);
    }
    native60::authored_fields = original_fields;
}

TEST(DungeonEffectsTiming, FireTrailStartsAtTheImpactAndSplitsClampedGravity) {
    const int original_fields = native60::authored_fields;
    const int fields_per_update = native60::FieldsPerFrame(2);
    CFireAfterHit fire{};
    fire.active = 1;
    fire.flame_num = 1;
    auto &flame = fire.flame[0];
    flame.alpha = 100.0f;
    flame.pos[0] = 20.0f;
    flame.pos[3] = 1.0f;
    flame.velocity[0] = 8.0f;
    flame.velocity[1] = -4.25f;
    flame.size = 10.0f;

    for (int field = fields_per_update; field <= 2; field += fields_per_update) {
        fire.Step();
        EXPECT_EQ(flame.trail_head, 1);
        EXPECT_FLOAT_EQ(fire.trail[0][0].pos[0], 20.0f);
        EXPECT_FLOAT_EQ(fire.trail[0][0].alpha, 46.0f);
        EXPECT_NEAR(fire.trail[0][0].size, 13.5f, 0.0001f);
    }
    EXPECT_NEAR(flame.pos[1], -4.5f, 0.0001f);
    EXPECT_FLOAT_EQ(flame.velocity[1], -4.5f);
    native60::authored_fields = original_fields;
}

TEST(DungeonEffectsTiming, WeaponElementSparksMatchAuthoredSpawnsAndDrift) {
    const int original_fields = native60::authored_fields;
    sceVu0FVECTOR point = {0.0f, 0.0f, 0.0f, 1.0f};

    for (const int element : {WEAPON_ELEMENT_FIRE, WEAPON_ELEMENT_COLD, WEAPON_ELEMENT_WIND}) {
        SCOPED_TRACE(element);
        constexpr int authored_frames = 18;
        std::array<CWeaponElement, authored_frames> expected{};
        native60::FieldsPerFrame(1);
        std::srand(701);
        CWeaponElement authored{};
        authored.Set(&point, point, 30.0f, element, 10.0f);
        for (auto &frame : expected) {
            authored.Step();
            frame = authored;
        }
        const int expected_random = std::rand();

        const int fields_per_update = native60::FieldsPerFrame(2);
        std::srand(701);
        CWeaponElement native{};
        native.Set(&point, point, 30.0f, element, 10.0f);
        if (fields_per_update == 1) {
            const float old_offset = native.offset[0][1];
            const float old_budget = native.spawn_budget;
            native.Step();
            EXPECT_NE(native.offset[0][1], old_offset);
            EXPECT_FLOAT_EQ(native.spawn_budget, old_budget);
        }
        for (int field = 2; field <= authored_frames * 2; ++field) {
            if (fields_per_update == 2 && field % 2 != 0) {
                continue;
            }
            native.Step();
            if (field % 2 != 0) {
                continue;
            }
            const auto &frame = expected[field / 2 - 1];
            EXPECT_FLOAT_EQ(native.spawn_budget, frame.spawn_budget);
            EXPECT_FLOAT_EQ(native.spawn_delay, frame.spawn_delay);
            for (int i = 0; i < WEAPON_ELEMENT_SPARK_MAX; ++i) {
                EXPECT_NEAR(native.alpha[i], frame.alpha[i], 0.0002f);
                EXPECT_EQ(native.fading[i], frame.fading[i]);
                if (frame.alpha[i] > 0.0f) {
                    EXPECT_NEAR(native.offset[i][1], frame.offset[i][1], 0.0002f);
                    EXPECT_EQ(native.frame[i], frame.frame[i]);
                }
            }
        }
        EXPECT_EQ(std::rand(), expected_random);
    }

    native60::authored_fields = original_fields;
}

TEST(DungeonEffectsTiming, OffscreenMapParticlesRetryOncePerAuthoredStep) {
    const int original_fields = native60::authored_fields;
    const int fields_per_update = native60::FieldsPerFrame(2);
    mgCCamera camera(1.0f);
    camera.SetPos(0.0f, 0.0f, 0.0f);
    camera.SetRef(0.0f, -100.0f, 0.0f);
    std::vector<u_long128> buffer(64);
    mgCMemory memory;
    memory.stSetBuffer(buffer.data(), buffer.size());
    CMapEffectsManeger particles{};
    particles.Init_LightBoll(&memory, 1);

    std::srand(903);
    for (int i = 0; i < 6; ++i) {
        std::rand();
    }
    const int expected_random = std::rand();
    std::srand(903);
    for (int field = fields_per_update; field <= 4; field += fields_per_update) {
        particles.Step(&camera);
        EXPECT_EQ(particles.live_num, 0);
    }
    EXPECT_EQ(std::rand(), expected_random);
    native60::authored_fields = original_fields;
}

TEST(AfterImageMemory, PoisonedConstructionHasNoRibbonOrWireState) {
    alignas(CSWordAfterImage) std::array<std::byte, sizeof(CSWordAfterImage)> bytes{};
    bytes.fill(std::byte{0xA5});
    auto *image = ::new (bytes.data()) CSWordAfterImage;
    EXPECT_EQ(image->edge_point, nullptr);
    EXPECT_EQ(image->smooth_life, nullptr);
    EXPECT_EQ(image->point_num, 0);
    EXPECT_EQ(image->smooth_num, 0);
    EXPECT_EQ(image->active, 0);
    image->Step();
    image->Draw();
    std::destroy_at(image);
    alignas(CAfterWire) std::array<std::byte, sizeof(CAfterWire)> wire_bytes{};
    wire_bytes.fill(std::byte{0xA5});
    auto *wire = ::new (wire_bytes.data()) CAfterWire;
    EXPECT_EQ(wire->mode, 0);
    EXPECT_EQ(wire->point_num, 0);
    EXPECT_EQ(wire->smooth_num, 0);
    EXPECT_EQ(wire->oldest, 0);
    std::destroy_at(wire);
}

TEST(AfterImageMemory, InvalidAndExhaustedRibbonStorageIsRejectedBeforeAllocation) {
    std::vector<u_long128> bytes(1);
    mgCMemory              memory;
    memory.stSetBuffer(bytes.data(), bytes.size());
    CSWordAfterImage image;
    EXPECT_FALSE(image.Initialize(&memory, -1, 4));
    EXPECT_FALSE(image.Initialize(&memory, 4, -1));
    EXPECT_FALSE(image.Initialize(&memory, 4, std::numeric_limits<int>::max()));
    EXPECT_FALSE(image.Initialize(&memory, std::numeric_limits<int>::max(), 4));
    EXPECT_FALSE(image.Initialize(&memory, 4, 4));
    EXPECT_FALSE(image.Initialize(nullptr, 4, 4));
    EXPECT_EQ(memory.stack_used, 0);
    EXPECT_EQ(image.edge_point, nullptr);
    EXPECT_EQ(image.point_max, 0);
    EXPECT_EQ(image.active, 0);
}

TEST(AfterImageMemory, RibbonArraysRejectNonfiniteInputAndRetiredAllocationReuse) {
    std::vector<u_long128> bytes(128);
    mgCMemory              memory;
    memory.stSetBuffer(bytes.data(), bytes.size());
    CSWordAfterImage image;
    ASSERT_TRUE(image.Initialize(&memory, 4, 4));
    float edge[4] = {1.0f, 2.0f, 3.0f, 1.0f};
    float back[4] = {2.0f, 3.0f, 4.0f, 1.0f};
    image.AddPoint(edge, back, std::numeric_limits<float>::quiet_NaN());
    EXPECT_EQ(image.point_num, 0);
    for (int index = 0; index < 3; ++index) {
        image.AddPoint(edge, back, 1.0f);
    }
    image.CreatPointList();
    EXPECT_EQ(image.smooth_num, 4);
    EXPECT_TRUE(std::isfinite(image.smooth_life[0]));
    memory.stClearUsed();
    auto *reused = dc2::memory::NewArray<u8>(memory, 64);
    ASSERT_NE(reused, nullptr);
    std::fill_n(reused, 64, 0xA5);
    image.AddPoint(edge, back, 1.0f);
    image.Step();
    image.CreatPointList();
    image.Draw();
    EXPECT_EQ(image.edge_point, nullptr);
    EXPECT_EQ(image.point_num, 0);
    EXPECT_EQ(image.active, 0);
    EXPECT_TRUE(std::all_of(reused, reused + 64, [](u8 value) { return value == 0xA5; }));
}

TEST(AfterImageMemory, SharedSmoothingPreflightsOutputAndRingBounds) {
    sceVu0FVECTOR points[3] = {
        {0, 0, 0, 1},
        {1, 1, 1, 1},
        {2, 2, 2, 1}
    };
    sceVu0FVECTOR output[16];
    for (auto &point : output) {
        std::fill(std::begin(point), std::end(point), 17.0f);
    }
    EXPECT_EQ(CreatSmoothPass(std::span(output).first(4), points, 3, 4, 0), 0);
    EXPECT_EQ(CreatSmoothPass(output, points, 3, 0, 0), 0);
    EXPECT_EQ(CreatSmoothPass(output, points, 3, 4, 3), 0);
    for (const auto &point : output) {
        for (const float value : point) {
            EXPECT_FLOAT_EQ(value, 17.0f);
        }
    }
    // The exclusive two-thirds endpoint emits t=0 and t=1/3 for each of the two segments.
    EXPECT_EQ(CreatSmoothPass(output, points, 3, 4, 0), 4);
    EXPECT_FLOAT_EQ(output[0][3], 1.0f);
    EXPECT_FLOAT_EQ(output[0][0], 0.0f);
    EXPECT_NEAR(output[1][0], 7.0f / 27.0f, 0.000001f);
    EXPECT_FLOAT_EQ(output[2][0], 1.0f);
    EXPECT_NEAR(output[3][0], 37.0f / 27.0f, 0.000001f);
    EXPECT_FLOAT_EQ(output[4][0], 17.0f);
}

TEST(AfterImageMemory, DecorativeLinePointsRetainTheirRowExtentAndExactLease) {
    std::vector<u_long128> bytes(128);
    mgCMemory              memory;
    memory.stSetBuffer(bytes.data(), bytes.size());
    auto *points = dc2::memory::NewArray<int[2]>(memory, 50);
    ASSERT_NE(points, nullptr);
    dc2::menu::BindRandomLinePoints(memory, {points, 50});
    ASSERT_EQ(dc2::menu::RandomLinePoints().size(), 50);
    EXPECT_EQ(dc2::menu::RandomLinePoints()[49][1], 0);
    memory.stClearUsed();
    EXPECT_TRUE(dc2::menu::RandomLinePoints().empty());
    dc2::menu::BindRandomLinePoints(memory, {});
}

TEST(DungeonEffectMemory, PoolAllocationRejectsInvalidCountsAndExhaustionBeforePublication) {
    std::vector<u_long128> storage(1);
    mgCMemory              memory;
    memory.stSetBuffer(storage.data(), storage.size());
    const auto bytes = dc2::memory::RemainingBytes(memory);
    std::fill(bytes.begin(), bytes.end(), 0xA5);
    BattleEffectMan manager;
    for (int kind = BATTLE_EFFECT_HIT; kind <= BATTLE_EFFECT_CHARA; ++kind) {
        EXPECT_FALSE(manager.AllocEffect(kind, &memory, 1));
        EXPECT_FALSE(manager.AllocEffect(kind, &memory, -1));
        EXPECT_FALSE(manager.AllocEffect(kind, &memory, std::numeric_limits<int>::max()));
        EXPECT_FALSE(manager.AllocEffect(kind, nullptr, 1));
    }
    EXPECT_EQ(memory.stack_used, 0);
    EXPECT_TRUE(std::all_of(bytes.begin(), bytes.end(), [](u8 value) { return value == 0xA5; }));
    EXPECT_EQ(manager.hit, nullptr);
    EXPECT_EQ(manager.flush, nullptr);
    EXPECT_EQ(manager.power, nullptr);
    EXPECT_EQ(manager.dead, nullptr);
    EXPECT_EQ(manager.chara, nullptr);
    EXPECT_EQ(manager.hit_num, 0);
    EXPECT_EQ(manager.flush_num, 0);
    EXPECT_EQ(manager.power_num, 0);
    EXPECT_EQ(manager.dead_num, 0);
    EXPECT_EQ(manager.chara_num, 0);
}

TEST(DungeonEffectMemory, TypedPoolsStartInactiveAndFailedReplacementPreservesThem) {
    std::vector<u_long128> storage(8192);
    mgCMemory              memory;
    memory.stSetBuffer(storage.data(), storage.size());
    std::fill(dc2::memory::RemainingBytes(memory).begin(), dc2::memory::RemainingBytes(memory).end(), 0xA5);
    BattleEffectMan manager;
    for (int kind = BATTLE_EFFECT_HIT; kind <= BATTLE_EFFECT_CHARA; ++kind) {
        ASSERT_TRUE(manager.AllocEffect(kind, &memory, 2));
    }
    EXPECT_EQ(manager.hit[0].live_num, 0);
    EXPECT_EQ(manager.hit_prim[0].life, 0);
    EXPECT_EQ(manager.flush[0].active, 0);
    EXPECT_EQ(manager.power[0].duration, 0);
    EXPECT_EQ(manager.power_prim[0].life, 0);
    EXPECT_EQ(manager.dead[0].duration, 0);
    EXPECT_EQ(manager.dead_prim[0].life, 0);
    EXPECT_EQ(manager.chara_slot[0].chara, &manager.chara[0]);
    manager.hit_next = -1;
    manager.flush_next = std::numeric_limits<int>::max();
    manager.dead_next = -9;
    EXPECT_EQ(manager.NextHit(), &manager.hit[0]);
    EXPECT_EQ(manager.NextFlush(), &manager.flush[0]);
    EXPECT_EQ(manager.NextDead(), &manager.dead[0]);
    auto      *hit = manager.hit;
    const auto used = memory.stack_used;
    memory.stSetLocked(true);
    EXPECT_FALSE(manager.AllocEffect(BATTLE_EFFECT_HIT, &memory, 3));
    EXPECT_EQ(manager.hit, hit);
    EXPECT_EQ(manager.hit_num, 2);
    EXPECT_EQ(memory.stack_used, used);
    memory.stSetLocked(false);
    memory.stClearUsed();
    EXPECT_EQ(manager.NextHit(), nullptr);
    EXPECT_EQ(manager.NextFlush(), nullptr);
    EXPECT_EQ(manager.NextDead(), nullptr);
    EXPECT_EQ(manager.chara, nullptr);
    EXPECT_EQ(manager.chara_num, 0);
    manager.Step();
    manager.Draw();
}

TEST(DungeonEffectMemory, LightBallStorageUsesTypedInactiveEntriesAndRejectsFailedReplacement) {
    std::vector<u_long128> storage(128);
    mgCMemory              memory;
    memory.stSetBuffer(storage.data(), storage.size());
    CMapEffectsManeger manager;
    manager.Init_LightBoll(&memory, 2);
    ASSERT_NE(manager.sprite, nullptr);
    EXPECT_EQ(manager.sprite_num, 2);
    EXPECT_EQ(manager.sprite[0].life, 0);
    EXPECT_EQ(manager.sprite[1].life, 0);
    auto      *sprites = manager.sprite;
    const auto used = memory.stack_used;
    manager.Init_LightBoll(&memory, -1);
    manager.Init_LightBoll(nullptr, 1);
    memory.stSetLocked(true);
    manager.Init_LightBoll(&memory, 3);
    EXPECT_EQ(manager.sprite, sprites);
    EXPECT_EQ(manager.sprite_num, 2);
    EXPECT_EQ(memory.stack_used, used);
    memory.stSetLocked(false);
    memory.stClearUsed();
    manager.Step(nullptr);
    manager.Draw(nullptr);
    EXPECT_EQ(manager.sprite, nullptr);
    EXPECT_EQ(manager.sprite_num, 0);
}

TEST(EffectDistance, LengthCallbackPreservesTheCallerAndWritesTheOutputReference) {
    // A write to the fourth vector lane clobbers a saved register in RelWithDebInfo; Debug's stack layout hides it.
    std::vector<u_long128> storage(256);
    mgCMemory              memory;
    memory.stSetBuffer(storage.data(), storage.size());
    NativeScriptProgram program;
    CRunScript          script;
    SetEffectScriptFunc();
    ASSERT_TRUE(SetEffectScript(&script, program.Bytes(), &memory));

    RS_STACKDATA output = {};
    output.type = RS_FLOAT;
    output.val.f = -123.0f;
    RS_STACKDATA args[4] = {};
    args[0].type = RS_FLOAT;
    args[0].val.f = 3.0f;
    args[1].type = RS_INT;
    args[1].val.i = 4;
    args[2].type = RS_FLOAT;
    args[2].val.f = 12.0f;
    args[3].type = RS_PTR;
    args[3].val.p = &output;

    ASSERT_EQ(InvokeNativeExternal(script.ext_func_table[EFF_EXT_DIST_VECTOR], std::span(args).first(4), std::span(&output, 1)), 1);
    EXPECT_FLOAT_EQ(output.val.f, 13.0f);
    EXPECT_FLOAT_EQ(args[0].val.f, 3.0f);
    EXPECT_EQ(args[1].val.i, 4);
    EXPECT_FLOAT_EQ(args[2].val.f, 12.0f);
    EXPECT_EQ(args[3].val.p, &output);
    EXPECT_EQ(script.stack_num, 64);
}

TEST(EffectDistance, BetweenTwoVectorsPreservesInputsAndOutputReference) {
    // A write to the fourth vector lane clobbers a saved register in RelWithDebInfo; Debug's stack layout hides it.
    std::vector<u_long128> storage(256);
    mgCMemory              memory;
    memory.stSetBuffer(storage.data(), storage.size());
    NativeScriptProgram program;
    CRunScript          script;
    SetEffectScriptFunc();
    ASSERT_TRUE(SetEffectScript(&script, program.Bytes(), &memory));

    RS_STACKDATA output{};
    output.type = RS_FLOAT;
    output.val.f = -123;
    RS_STACKDATA args[7]{};
    const float  values[6] = {0, 0, 0, 3, 4, 12};
    for (int i = 0; i < 6; ++i) {
        args[i].type = RS_FLOAT;
        args[i].val.f = values[i];
    }
    args[6].type = RS_PTR;
    args[6].val.p = &output;
    ASSERT_EQ(InvokeNativeExternal(script.ext_func_table[EFF_EXT_DIST_VECTOR2], std::span(args).first(7), std::span(&output, 1)), 1);
    EXPECT_FLOAT_EQ(output.val.f, 13);
    for (int i = 0; i < 6; ++i) {
        EXPECT_FLOAT_EQ(args[i].val.f, values[i]);
    }
    EXPECT_EQ(args[6].val.p, &output);
}

TEST(DungeonEffectMemory, RandomIndicesExcludeTheFloatRoundedUpperEndpoint) {
    ASSERT_EXIT(([] {
                    constexpr unsigned maximum_seed = 2378021662u;
                    std::srand(maximum_seed);
                    if (std::rand() != std::numeric_limits<int>::max()) {
                        std::_Exit(2);
                    }
                    for (int limit : std::array<int, 3>{1, 2, std::numeric_limits<int>::max()}) {
                        std::srand(maximum_seed);
                        if (iRand(limit) != limit - 1) {
                            std::_Exit(3);
                        }
                    }
                    if (iRand(0) != 0 || iRand(std::numeric_limits<int>::min()) != 0) {
                        std::_Exit(4);
                    }
                    std::_Exit(0);
                }()),
                testing::ExitedWithCode(0), "");
}

TEST(DungeonEffectsTiming, ThunderReseedsItsAtlasAndClearsExpiredSparks) {
    const int saved_fields = native60::authored_fields;
    const int fields_per_update = native60::FieldsPerFrame(2);
    CThunder thunder{};
    thunder.Initialize();
    thunder.spark[THUNDER_SPARK_MAX - 1].life = 8.0f;
    float position[4] = {0.0f, 1.0f, 0.0f, 1.0f};
    thunder.SetPos(position, 10.0f, 510.0f);
    EXPECT_EQ(thunder.live_num, 40);
    EXPECT_FLOAT_EQ(thunder.spark[THUNDER_SPARK_MAX - 1].life, 0.0f);

    const auto atlas = thunder.spark[0].frame;
    for (int fields = fields_per_update; fields <= 2; fields += fields_per_update) {
        thunder.Step();
        EXPECT_FLOAT_EQ(thunder.atlas_elapsed, (fields % 2) * 0.5f);
        if (fields < 2) {
            EXPECT_EQ(thunder.spark[0].frame, atlas);
        }
    }
    native60::FieldsPerFrame(saved_fields);
}

TEST(DungeonEffectsTiming, RandomMapAnimationMovesOnEachFieldAndReachesItsSample) {
    const int saved_fields = native60::authored_fields;
    const int fields_per_update = native60::FieldsPerFrame(2);
    CFuncPoint point{};
    point.anime.mode = OBJ_ANIME_MODE_RANDOM;
    point.anime.kind = OBJ_ANIME_PARAM_POSITION;
    point.anime.param[0] = 10.0f;
    point.anime.end[0] = 20.0f;
    point.anime.end[3] = 1.0f;
    mgCFrame frame{};
    frame.SetPosition(0.0f, 0.0f, 0.0f);
    CObjAnime animation;
    animation.frame = &frame;
    animation.func_point = &point;

    for (int fields = fields_per_update; fields <= 2; fields += fields_per_update) {
        animation.Step(nullptr);
        float position[4]{};
        frame.GetPosition(position);
        EXPECT_GE(animation.random_target[0], 10.0f);
        EXPECT_LE(animation.random_target[0], 20.0f);
        EXPECT_FLOAT_EQ(position[0], fields * 0.5f * animation.random_target[0]);
    }
    native60::FieldsPerFrame(saved_fields);
}

TEST(DungeonEffectsTiming, ThrownPotAndFragmentsUseElapsedFlightAndFade) {
    const int saved_fields = native60::authored_fields;
    const int fields_per_update = native60::FieldsPerFrame(2);
    CMapParts model;
    CPot pot;
    pot.parts = &model;
    pot.state = POT_STATE_FLY;
    pot.velocity[0] = 10.0f;
    pot.velocity[1] = 2.5f;
    pot.gravity[1] = -0.5f;

    CBPot broken;
    const float fade_time = static_cast<float>(BPOT_FADE_TIME);
    broken.timer = fade_time;
    broken.fragment_num = 1;
    float origin[4]{0.0f, 0.0f, 0.0f, 1.0f};
    broken.fragment[0].Set(origin, pot.velocity);
    for (int field = fields_per_update; field <= 8; field += fields_per_update) {
        const float elapsed = field * 0.5f;
        const float height = 2.5f * elapsed - 0.25f * elapsed * (elapsed - 1.0f);
        EXPECT_EQ(pot.Step(), POT_STEP_NONE);
        broken.Step();
        EXPECT_FLOAT_EQ(pot.position[0], 10.0f * elapsed);
        EXPECT_FLOAT_EQ(pot.position[1], height);
        EXPECT_FLOAT_EQ(broken.fragment[0].position[0], pot.position[0]);
        EXPECT_FLOAT_EQ(broken.fragment[0].position[1], height);
        EXPECT_FLOAT_EQ(broken.timer, fade_time - elapsed);
    }
    pot.fly_time = static_cast<float>(POT_FLY_TIME_MAX) - 1.0f;
    if (fields_per_update == 1) {
        EXPECT_EQ(pot.Step(), POT_STEP_NONE);
    }
    EXPECT_EQ(pot.Step(), POT_STEP_TIMEOUT);
    EXPECT_EQ(pot.state, POT_STATE_NONE);
    native60::FieldsPerFrame(saved_fields);
}

TEST(DungeonEffectsTiming, RidepodVoiceHoldsAndSelectsAtTheAuthoredTime) {
    const int saved_fields = native60::authored_fields;
    const int fields_per_update = native60::FieldsPerFrame(2);
    CRoboVoiceSystem voice{};
    voice.status = ROBO_VOICE_WAIT;
    voice.pause_time = 1.0f;
    voice.wait_time = 2.0f;
    voice.voice_no = 20;

    for (int field = fields_per_update; field <= 8; field += fields_per_update) {
        voice.Step();
        const float elapsed = field * 0.5f;
        EXPECT_FLOAT_EQ(voice.pause_time, std::max(0.0f, 1.0f - elapsed));
        EXPECT_FLOAT_EQ(voice.play_time, std::max(0.0f, elapsed - 1.0f));
        EXPECT_EQ(voice.status, field == 8 ? ROBO_VOICE_OPEN : ROBO_VOICE_WAIT);
    }
    EXPECT_EQ(voice.voice_no, 20);
    native60::FieldsPerFrame(saved_fields);
}

TEST(GeoramaTiming, PaintAndRemovalAnimateAtTheirAuthoredSpeed) {
    const int saved_fields = native60::authored_fields;
    const int fields_per_update = native60::FieldsPerFrame(2);
    CPaintEffect paint;
    paint.state = EDIT_EFFECT_STATE_PLAY;
    paint.wait = 10.0f;
    paint.alpha = 1.0f;
    paint.drop_speed[0][0] = 2.0f;
    paint.drop_speed[0][1] = 2.0f;

    CMapParts model;
    CPlaceAnime removal{};
    removal.state = EDIT_EFFECT_STATE_PLAY;
    removal.type = EDIT_PLACE_ANIME_REMOVE;
    removal.parts = &model;
    removal.scale[0] = removal.scale[1] = removal.scale[2] = 1.0f;
    for (int field = fields_per_update; field <= 28; field += fields_per_update) {
        const float elapsed = field * 0.5f;
        const float scatter = std::max(0.0f, elapsed - 9.0f);
        paint.Step();
        EXPECT_NEAR(paint.drop[0][0], 2.0f * scatter, 0.00001f);
        EXPECT_NEAR(paint.drop[0][1], 2.0f * scatter - 0.15f * scatter * (scatter + 1.0f), 0.00001f);
        EXPECT_NEAR(paint.alpha, 1.0f - 0.05f * scatter, 0.00001f);
        removal.Step();
        EXPECT_EQ(removal.state, elapsed < 11.0f ? EDIT_EFFECT_STATE_PLAY : EDIT_EFFECT_STATE_FREE);
        if (elapsed < 11.0f) {
            EXPECT_NEAR(removal.height, 20.0f * elapsed, 0.00001f);
            EXPECT_NEAR(removal.scale[0], std::max(0.0f, 1.0f - 0.10f * elapsed), 0.00001f);
            removal.Step2();
        }
    }
    native60::FieldsPerFrame(saved_fields);
}

TEST(GeoramaTiming, StarRiseAndFadeUseElapsedTime) {
    const int saved_fields = native60::authored_fields;
    const int fields_per_update = native60::FieldsPerFrame(2);
    CStarEffect stars;
    stars.state = EDIT_EFFECT_STATE_PLAY;
    stars.alpha = 1.0f;
    stars.rise_speed = 2.0f;
    float origin[4]{0.0f, 0.0f, 0.0f, 1.0f};
    stars.SetPosition(origin);
    for (int field = fields_per_update; field <= 30; field += fields_per_update) {
        const float elapsed = field * 0.5f;
        const float rise = std::max(0.0f, elapsed - 11.0f);
        stars.Step();
        float position[4]{};
        stars.GetPosition(position);
        EXPECT_NEAR(position[1], 2.0f * elapsed + 0.105f * rise * (rise + 1.0f), 0.0001f);
        EXPECT_NEAR(stars.alpha, 1.0f - 0.05f * rise, 0.00001f);
    }
    native60::FieldsPerFrame(saved_fields);
}
