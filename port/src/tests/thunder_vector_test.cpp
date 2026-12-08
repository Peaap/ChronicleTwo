#include <gtest/gtest.h>

#include <cstring>
#include <memory>

#include "editexception.hpp"
#include "platform/native_60.hpp"
#include "scenesnd.hpp"
#include "vector_scratch_probes.hpp"

TEST(ThunderVector, FourBandMapUsesTheCompleteLightingOutput) {
    auto scene = std::make_unique<CScene>();
    auto map = std::make_unique<CMap>();
    scene->map_num = 1;
    scene->active_map = 0;
    scene->map[0].status = SCENE_DATA_ASSIGNED;
    std::strcpy(scene->map[0].name, "s51");
    scene->map[0].map = map.get();
    map->map_info.Initialize();
    map->map_info.time_light_num = 4;
    map->place_parts_num = 0;
    InitS51Thunder();
    S51Thunder(scene.get());
    EXPECT_EQ(map->map_info.time_light_num, 4);
}

TEST(ThunderVector, ActualScratchDeclarationsHoldEveryWrittenLane) {
    EXPECT_TRUE(VectorScratchProbe::Thunder);
}

TEST(MapEffects, GeyserMovesEveryUpdateAndKeepsItsEmissionRate) {
    CGeyserEffectPoint particle;
    particle.active = 1;
    particle.alpha = 1.0f;
    particle.rise_speed = 3.0f;
    particle.scale = 1.0f;
    particle.phase_speed = 0.2f;
    particle.pos[1] = 0.0f;
    particle.pos[3] = 0.0f;

    CGeyserEffect emitter;
    emitter.wait = 10;
    emitter.point = &particle;
    emitter.point_num = 1;
    const int updates_per_step = native60::Enabled() ? native60::authored_fields : 1;
    for (int i = 1; i <= 2 * updates_per_step; ++i) {
        emitter.Step();
        EXPECT_NEAR(particle.pos[1], 3.0f * i / updates_per_step, 0.0001f);
    }
    EXPECT_EQ(emitter.wait, 8);
    EXPECT_NEAR(particle.alpha, 0.96f, 0.0001f);
    EXPECT_NEAR(particle.scale, 1.2f, 0.0001f);
    EXPECT_NEAR(particle.pos[3], 0.4f, 0.0001f);
}
