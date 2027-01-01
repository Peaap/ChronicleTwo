#include <algorithm>
#include <cmath>
#include <vector>
#include <gtest/gtest.h>

#include "collision.hpp"
#include "gameutil.hpp"
#include "mapparts.hpp"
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

TEST(VerticalCollision, MirroredLabKeepsFloorWalkableAndCeilingOverhead) {
    std::vector<CCPoly> mesh;
    StairQuad(mesh, 40, 7, -40, 7); // ceiling within the foot probe
    StairQuad(mesh, -40, 0, 40, 0);
    CCollisionMDT collision{};
    mgVu0FBOX box{};
    for (int axis = 0; axis < 3; ++axis) {
        box.min[axis] = -50.f;
        box.max[axis] = 50.f;
    }
    collision.bbox = box;
    collision.poly = mesh.data();
    collision.poly_count = int(mesh.size());

    // Labs 2 and 4 mirror the placed room. Include two reflections, whose
    // combined transform must preserve the original winding.
    for (float parentX : {-1.f, 1.f}) {
        for (float localZ : {-1.f, 1.f}) {
            CColFrame room, floor;
            room.SetScale(parentX, 1.f, 1.f);
            floor.SetScale(1.f, 1.f, localZ);
            floor.SetReference(&room);
            floor.SetCollision(&collision);
            CCPoly faces[4]{};
            const int count = floor.PickUpNearPoly(faces, box, 4);
            floor.DeleteReference();
            ASSERT_EQ(count, 4);
            EXPECT_LT(faces[0].normal[1], 0.f);
            EXPECT_GT(faces[2].normal[1], 0.f);
            MoveCheckInfo info{};
            float pos[]{0, .1f, 3, 1}, velocity[]{1, -.15f, 0, 0}, out[4]{};
            MoveCheck(pos, velocity, out, &info, faces, count, 1, true);
            EXPECT_TRUE(info.landed);
            EXPECT_NEAR(out[1], 0.f, .001f);
        }
    }
}

TEST(VerticalCollision, GroundedPlayerCrossesChannelRampLip) {
    EXPECT_NEAR(WalkChannelRamp(false, true, false, false), 468, 0.1);
    EXPECT_GT(WalkChannelRamp(true, true, false, false), 490);
}

TEST(VerticalCollision, DeployedTrainRampsSupportWalkingOnBothSides) {
    CMapParts train;
    mgCFrame frame;
    frame.Initialize();
    CList<CMapPiece> node;
    train.piece_list = &node;
    auto &ramp = node.data;
    ramp.frame = &frame;
    char name[] = "train07-m0";
    ramp.SetName(name);
    mgVu0FBOX box{};
    for (int axis = 0; axis < 3; ++axis) {
        box.min[axis] = -200;
        box.max[axis] = 200;
    }
    for (int side : {-1, 1}) {
        name[9] = side < 0 ? '0' : '3';
        ramp.SetPosition(side * 74.f, 28.f, 0.f);
        ramp.SetRotation(0.f, side < 0 ? 0.f : 3.1415927f, -side * .56f);
        std::vector<CCPoly> mesh(2);
        ASSERT_EQ(train.GetColPoly(mesh.data(), box, 1), 0);
        ASSERT_EQ(train.GetColPoly(mesh.data(), box, 2), 2);
        EXPECT_NEAR(mesh[0].vertex[0][0], side * 126.36f, .1f);
        EXPECT_NEAR(mesh[0].vertex[0][1], -4.83f, .1f);
        ASSERT_GT(mesh[0].normal[1], .8f);
        StairQuad(mesh, -180, -6, 180, -6);
        MoveCheckInfo info{};
        info.radius = 13;
        float pos[4] = {side * 140.f, -6, 3, 1};
        for (int direction : {-1, 1}) {
            for (int i = 0; i < 25; ++i) {
                float velocity[4] = {direction * side * 2.f, 0, 0, 0};
                float out[4]{};
                MoveCheck(pos, velocity, out, &info, mesh.data(), int(mesh.size()), 1, true);
                ASSERT_LT(std::abs(pos[1] - out[1]), 3.f);
                std::copy_n(out, 3, pos);
            }
            EXPECT_NEAR(pos[0], side * (direction < 0 ? 90.f : 140.f), .3f);
            // The four-unit foot probe stands on the uphill edge of the footprint.
            EXPECT_NEAR(pos[1], direction < 0 ? 22.f : -6.f, .5f);
        }
    }
    ramp.Show(0);
    CCPoly surface[2]{};
    EXPECT_EQ(train.GetColPoly(surface, box, 2), 0);
    ramp.Show(1);
    ramp.SetRotation(0.f, 0.f, 0.f);
    EXPECT_EQ(train.GetColPoly(surface, box, 2), 0);

    // Heim Rada's rotated train must carry the ramp with it, with no leftover
    // collision at the local origin or on the camera layer.
    constexpr float yaw = 2.42601f;
    train.SetPosition(2837.4f, 6.f, 1289.1f);
    train.SetRotation(0.f, yaw, 0.f);
    ramp.SetPosition(74.f, 28.f, -547.548f);
    ramp.SetRotation(0.f, 3.1415927f, -.56f);
    EXPECT_EQ(train.GetColPoly(surface, box, 2), 0);
    const float x = 2837.4f + 100.f * std::cos(yaw) - 547.548f * std::sin(yaw);
    const float z = 1289.1f - 100.f * std::sin(yaw) - 547.548f * std::cos(yaw);
    box.min[0] = x - 40;
    box.max[0] = x + 40;
    box.min[2] = z - 40;
    box.max[2] = z + 40;
    EXPECT_EQ(train.GetCameraPoly(surface, box, 2), 0);
    ASSERT_EQ(train.GetColPoly(surface, box, 2), 2);
    float probe[] = {x, 40, z, 1};
    float hit[4]{};
    ASSERT_GE(CheckHitVertical(surface, 2, probe, -50, hit, 0), 0);
    EXPECT_NEAR(hit[1], 19.f, .5f);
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
