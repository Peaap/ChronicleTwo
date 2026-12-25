#include <algorithm>
#include <cmath>
#include <vector>
#include <gtest/gtest.h>

#include "collision.hpp"
#include "gameutil.hpp"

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
