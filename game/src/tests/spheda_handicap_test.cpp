#include <gtest/gtest.h>

#include "platform/config.hpp"
#include "platform/native_60.hpp"
#include "sphida.hpp"
#include "object/dun/spheda_attempt.hpp"
#include <chrono>

TEST(SphedaHandicap, DungeonRetryRestoresTeeAndDoesNotStackHandicap) {
    CSphida hole;
    hole.ball_pos[0] = 123;
    hole.pin_pos[2] = 789;
    hole.ball_col = 1;
    hole.par_count = dc2::sphida::HandicapPar(3, 2);
    dc2::sphida::Tee tee;
    tee.Capture(hole);
    EXPECT_FALSE(tee.Retry(hole));
    for (int i = 0; i < 3; ++i) {
        hole.play_flag = hole.par_count = hole.ball_col = 0;
        hole.ball_pos[0] = hole.pin_pos[2] = 0;
        hole.last_challenge = 1;
        ASSERT_TRUE(tee.Retry(hole));
        EXPECT_EQ(hole.par_count, 5);
        EXPECT_EQ(hole.ball_pos[0], 123);
        EXPECT_EQ(hole.pin_pos[2], 789);
        EXPECT_EQ(hole.ball_col, 1);
        EXPECT_EQ(hole.last_challenge, 0);
        EXPECT_TRUE(hole.play_flag);
    }
    hole.play_flag = hole.par_count = 0;
    hole.omake_mode = 1;
    EXPECT_FALSE(tee.Retry(hole));
}

TEST(SphedaHandicap, BestIsPersistentPerDungeonFloor) {
    using dc2::sphida::Best;
    const auto root = std::filesystem::temp_directory_path() /
        ("ct_spheda_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    EXPECT_EQ(Best(root, 2, 4, 4), 4);
    EXPECT_EQ(Best(root, 2, 4, 6), 4);
    EXPECT_EQ(Best(root, 2, 4, 2), 2);
    EXPECT_EQ(Best(root, 2, 4, 0), 2);
    EXPECT_EQ(Best(root, 2, 5, 0), 0);
    EXPECT_EQ(Best(root, 3, 4, 0), 0);
    std::filesystem::remove_all(root);
}

// The handicap adds its shots to retail's par, never past the 99 the counter shows unless retail's own par was higher.
TEST(SphedaHandicap, AddsTheExtraShotsToParWithinTheCounter) {
    EXPECT_EQ(dc2::sphida::HandicapPar(4, 0), 4);
    EXPECT_EQ(dc2::sphida::HandicapPar(4, 3), 7);
    EXPECT_EQ(dc2::sphida::HandicapPar(1, kSphedaHandicapMax), 1 + kSphedaHandicapMax);
    EXPECT_EQ(dc2::sphida::HandicapPar(97, 3), 99);
    EXPECT_EQ(dc2::sphida::HandicapPar(99, 3), 99);
    // A hand-edited setting outside the range adds no more than the most the setting offers, and never takes shots.
    EXPECT_EQ(dc2::sphida::HandicapPar(4, 50), 4 + kSphedaHandicapMax);
    EXPECT_EQ(dc2::sphida::HandicapPar(4, -2), 4);
}

TEST(SphedaHandicap, PowerGaugeReachesFullPowerAfterEightyFields) {
    const int saved_fields = native60::authored_fields;
    const int fields_per_update = native60::FieldsPerFrame(2);
    CPowGage gauge;
    gauge.state = POWGAGE_STATE_START;

    for (int fields = fields_per_update; fields <= 80; fields += fields_per_update) {
        gauge.Step();
        EXPECT_FLOAT_EQ(gauge.count, fields * 0.5f);
        EXPECT_EQ(gauge.reverse != 0, fields == 80);
    }
    EXPECT_FLOAT_EQ(gauge.power, 1.0f);
    native60::FieldsPerFrame(saved_fields);
}
