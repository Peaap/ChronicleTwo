#include <gtest/gtest.h>

#include "dng_object.hpp"
#include "mg_frame.hpp"
#include "mg_texture.hpp"

TEST(ProjectileStride, RocketInitializationVisitsEveryHostObject) {
    CRocketLauncherMan manager = {};
    mgCFrame           model;
    mgCTexture         texture;
    manager.Initialize(&model, 37, &texture);
    for (const auto &rocket : manager.rocket) {
        EXPECT_EQ(rocket.state, SHOT_STATE_FREE);
        EXPECT_EQ(rocket.col_prim_id, -1);
        EXPECT_EQ(rocket.model, &model);
        EXPECT_EQ(rocket.trail_texture, &texture);
        EXPECT_EQ(rocket.tex_block, 37);
    }
}

TEST(ProjectileStride, LaserInitializationVisitsEveryHostObject) {
    CLaserGunMan manager = {};
    mgCFrame     model;
    mgCTexture   texture;
    manager.Initialize(&model, 41, &texture);
    for (const auto &laser : manager.laser) {
        EXPECT_EQ(laser.state, SHOT_STATE_FREE);
        EXPECT_EQ(laser.col_prim_id, -1);
        EXPECT_EQ(laser.model, &model);
        EXPECT_EQ(laser.trail_texture, &texture);
        EXPECT_EQ(laser.tex_block, 41);
    }
}

TEST(MachineGun, BothBarrelsConvergeWithoutHoming) {
    CMachineGun gun{};
    float forward[4]{0, 0, 1, 0};
    float target[4]{0, 10, 120, 1};
    for (float x : {-30.f, 30.f}) {
        float muzzle[4]{x, 50, 0, 1};
        ASSERT_TRUE(gun.Set(muzzle, forward, target));
        const auto &v = gun.velocity[gun.index];
        for (int i = 0; i < 3; ++i) {
            EXPECT_NEAR(muzzle[i] + 3.25f * v[i], target[i], 0.001f);
        }
    }
}

TEST(MachineGun, ForwardFireAndFullPoolPreserveLiveRounds) {
    CMachineGun gun{};
    float muzzle[4]{0, 0, 0, 1};
    float forward[4]{0, 0, 1, 0};
    float behind[4]{10, 0, -10, 1};
    for (int i = 0; i < MACHINE_GUN_BULLET_NUM; ++i) {
        ASSERT_TRUE(gun.Set(muzzle, forward, i ? behind : nullptr));
        EXPECT_FLOAT_EQ(gun.velocity[gun.index][2], 40.f);
        gun.col_prim_id[gun.index] = gun.index;
    }
    EXPECT_FALSE(gun.Set(muzzle, forward));
    for (int i = 0; i < MACHINE_GUN_BULLET_NUM; ++i) {
        EXPECT_EQ(gun.col_prim_id[i], i);
    }
}
