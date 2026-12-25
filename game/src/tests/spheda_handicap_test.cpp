#include <gtest/gtest.h>

#include "platform/config.hpp"
#include "platform/native_60.hpp"
#include "sphida.hpp"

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
