#include <algorithm>
#include <cmath>
#include <vector>
#include <gtest/gtest.h>

#include "collision.hpp"
#include "gameutil.hpp"
#include "dynamicanime.hpp"
#include "physics_query.hpp"
#include "pot.hpp"

TEST(VerticalCollision, IntersectionKeepsTheHomogeneousLane) {
    CCPoly      poly{};
    const float corners[3][4] = {
        {-10, 0, -10, 1},
        {0,   0, 10,  1},
        {10,  0, -10, 1}
    };
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 4; ++j) {
            poly.vertex[i][j] = corners[i][j];
        }
    }
    poly.normal[1] = 1;
    float from[4] = {0, 5, 0, 1};
    float hit[4] = {-99, -99, -99, -99};
    ASSERT_EQ(CheckHitVertical(&poly, 1, from, -10, hit, 0), 0);
    EXPECT_FLOAT_EQ(hit[0], 0);
    EXPECT_FLOAT_EQ(hit[1], 0);
    EXPECT_FLOAT_EQ(hit[2], 0);
    EXPECT_FLOAT_EQ(hit[3], 1);
}

namespace {
void StairQuad(std::vector<CCPoly> &mesh, float x0, float y0, float x1, float y1) {
    const float vertices[][4] = {
        {x0, y0, -40, 1},
        {x0, y0, 40,  1},
        {x1, y1, 40,  1},
        {x1, y1, -40, 1}
    };
    for (int k : {1, 2}) {
        CCPoly poly{};
        int    corner = 0;
        for (int i : {0, k, k + 1}) {
            for (int lane = 0; lane < 4; ++lane) {
                poly.vertex[corner][lane] = vertices[i][lane];
            }
            ++corner;
        }
        const float length = std::hypot(x1 - x0, y1 - y0);
        poly.normal[0] = -(y1 - y0) / length;
        poly.normal[1] = (x1 - x0) / length;
        mesh.push_back(poly);
    }
}

float WalkChannelRamp(bool step, bool landing, bool tallWall, bool ceiling) {
    std::vector<CCPoly> mesh;
    StairQuad(mesh, 455, -20, 480, -2);
    StairQuad(mesh, 480, -20, 480, tallWall ? 50 : 0);
    if (landing) {
        StairQuad(mesh, 480, 0, 540, 0);
    }
    if (ceiling) {
        StairQuad(mesh, 540, 18, 480, 18);
    }
    MoveCheckInfo info{};
    info.radius = 12;
    float pos[4] = {465, -10, 9.8f, 1};
    for (int i = 0; i < 12; ++i) {
        float velocity[4] = {3, 0, 0, 0};
        float out[4] = {0, 0, 0, 1};
        MoveCheck(pos, velocity, out, &info, mesh.data(), int(mesh.size()), 1, step);
        std::copy_n(out, 3, pos);
    }
    return pos[0];
}
} // namespace

TEST(VerticalCollision, GroundedPlayerCrossesChannelRampLip) {
    EXPECT_NEAR(WalkChannelRamp(false, true, false, false), 468, 0.1);
    EXPECT_GT(WalkChannelRamp(true, true, false, false), 490);
}

TEST(VerticalCollision, StepRequiresClearSupportedLanding) {
    EXPECT_LE(WalkChannelRamp(true, false, false, false), 468.1);
    EXPECT_LE(WalkChannelRamp(true, true, true, false), 468.1);
    EXPECT_LE(WalkChannelRamp(true, true, false, true), 468.1);
}

TEST(Physics11, BladeTipInteriorAndNearMiss) {
    using dc2::physics::Trail;
    float a[]{0, 0, 0}, b[]{0, 50, 0}, c[]{100, 0, 0}, d[]{100, 50, 0};
    float target[]{8, 50, 0}, contact[4]{};
    EXPECT_TRUE(Trail(a, b, c, d, target, 1, contact));
    EXPECT_FLOAT_EQ(contact[0], 8);
    target[1] = 35;
    for (int x = 1; x < 100; ++x) {
        target[0] = float(x);
        EXPECT_TRUE(Trail(a, b, c, d, target, .1f, contact));
        EXPECT_NEAR(contact[0], target[0], .1f);
    }
    target[2] = .11f;
    EXPECT_FALSE(Trail(a, b, c, d, target, .1f, contact));
    target[2] = 0;
    EXPECT_FALSE(Trail(a, b, a, b, target, 1, contact));
}

TEST(Physics11, FlightIncludesOriginAndStopsAtFirstWall) {
    std::vector<CCPoly> mesh;
    StairQuad(mesh, 90, -10, 90, 10);
    StairQuad(mesh, 10, -10, 10, 10);
    float from[]{0, 1, 2, 1}, to[]{200, 1, 2, 1}, hit[4]{};
    mgVu0FBOX box{};
    dc2::physics::FlightBounds(box, from, to, 20);
    EXPECT_FLOAT_EQ(box.min[0], -20);
    EXPECT_FLOAT_EQ(box.max[0], 220);
    ASSERT_GE(CheckHit(mesh.data(), int(mesh.size()), from, to, hit, 1, 4), 0);
    EXPECT_NEAR(hit[0], 10, .001);
    mesh[2].ignore_mask = mesh[3].ignore_mask = 4;
    ASSERT_GE(CheckHit(mesh.data(), int(mesh.size()), from, to, hit, 1, 4), 0);
    EXPECT_NEAR(hit[0], 90, .001);
}

TEST(Physics11, PlayerRejectsCeilingAndSteepFaceAboveFloor) {
    std::vector<CCPoly> mesh;
    StairQuad(mesh, 40, 7, -40, 7);
    StairQuad(mesh, -1, 2, 1, 6);
    StairQuad(mesh, -40, 0, 40, 0);
    float pos[]{0, 0, 3, 1}, vel[4]{}, out[4]{};
    MoveCheckInfo info{};
    MoveCheck(pos, vel, out, &info, mesh.data(), int(mesh.size()), 1, true);
    EXPECT_TRUE(info.landed);
    EXPECT_NEAR(out[1], 0, .01);
    EXPECT_NEAR(info.ground_point[0], out[0], .01);
    EXPECT_NEAR(info.ground_point[2], out[2], .01);
}

TEST(Physics11, FragmentBouncesAwayAndSettles) {
    std::vector<CCPoly> mesh;
    StairQuad(mesh, -40, 0, 40, 0);
    CFragment piece;
    float from[]{0, .1f, 5, 1}, velocity[]{0, -3, 0, 0};
    piece.Set(from, velocity);
    piece.Step(mesh.data(), int(mesh.size()));
    EXPECT_GT(piece.position[1], 0);
    EXPECT_GT(piece.velocity[1], 0);
    for (int i = 0; i < 100; ++i) piece.Step(mesh.data(), int(mesh.size()));
    EXPECT_GT(piece.position[1], 0);
    EXPECT_LT(piece.position[1], .1f);
    EXPECT_FLOAT_EQ(piece.velocity[1], 0);
    piece.Set(from, velocity);
    EXPECT_FLOAT_EQ(piece.gravity[1], -.5f);
}

TEST(Physics11, SecondaryVertexOnPipeAxisHasFiniteEscape) {
    CDAColPipe pipe;
    sceVu0UnitMatrix(pipe.inverse_matrix);
    sceVu0UnitMatrix(pipe.lw_matrix);
    pipe.axis = 1;
    float point[]{0, 1, 0, 1};
    EXPECT_FALSE(pipe.CheckHit(point));
    pipe.radius[0] = pipe.radius[1] = pipe.radius[2] = 2;
    ASSERT_TRUE(pipe.CheckHit(point));
    EXPECT_FLOAT_EQ(std::hypot(point[0], point[2]), 2);
    EXPECT_FLOAT_EQ(point[1], 1);
    pipe.axis = 3;
    EXPECT_FALSE(pipe.CheckHit(point));
}

TEST(Physics11, CoincidentSecondaryVerticesDoNotPoisonTheNextStep) {
    CDynamicAnime cloth;
    sceVu0FVECTOR current[2]{}, previous[2]{}, velocity[2]{};
    DA_FIX_VERTEX fix[2]{};
    DA_BIND_VERTEX bind{{0, 1}, .5f, 1.f};
    cloth.vertex_num = 2;
    cloth.now_vertex = current;
    cloth.old_vertex = previous;
    cloth.velocity = velocity;
    cloth.fix_vertex = fix;
    cloth.bind_vertex_num = 1;
    cloth.bind_vertex = &bind;
    cloth.Step();
    cloth.Step();
    for (int i = 0; i < 2; ++i) {
        for (int axis = 0; axis < 3; ++axis) {
            EXPECT_TRUE(std::isfinite(current[i][axis]));
            EXPECT_TRUE(std::isfinite(velocity[i][axis]));
        }
    }
}

TEST(Physics11, GroundFollowsWallCorrectionOnSlope) {
    std::vector<CCPoly> mesh;
    StairQuad(mesh, -50, -5, 50, 5);
    StairQuad(mesh, 12, -10, 12, 40);
    MoveCheckInfo info{};
    info.radius = 12;
    float pos[]{0, 0, 3, 1}, vel[]{3, 0, 0, 0}, out[4]{};
    MoveCheck(pos, vel, out, &info, mesh.data(), int(mesh.size()), 1, true);
    ASSERT_TRUE(info.landed);
    EXPECT_LT(out[0], 1.f);
    EXPECT_NEAR(out[0], info.ground_point[0], .001f);
    EXPECT_NEAR(out[1], info.ground_point[1], .001f);
    EXPECT_NEAR(out[2], info.ground_point[2], .001f);
}
