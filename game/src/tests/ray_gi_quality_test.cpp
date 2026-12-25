#include <gtest/gtest.h>

#include <gfx/ray_gi_quality.hpp>

namespace {

TEST(RayGiQualityPolicy, DropsAndRestoresOneStepAfterSustainedGpuTime) {
    gfx::RayGiAdaptiveQuality quality;
    const auto epoch = quality.Epoch();
    for (uint64_t serial = 1; serial < 8; ++serial) {
        quality.Observe(epoch, serial, 15.0, 3);
        EXPECT_EQ(quality.Samples(3), 3u);
    }
    quality.Observe(epoch, 8, 14.01, 3);
    EXPECT_EQ(quality.Samples(3), 2u);
    for (uint64_t serial = 9; serial < 98; ++serial) {
        quality.Observe(epoch, serial, 9.99, 3);
        EXPECT_EQ(quality.Samples(3), 2u);
    }
    quality.Observe(epoch, 98, 9.99, 3);
    EXPECT_EQ(quality.Samples(3), 3u);
}

TEST(RayGiQualityPolicy, RejectsDuplicateOldSceneAndNonconsecutiveSamples) {
    gfx::RayGiAdaptiveQuality quality;
    const auto old_epoch = quality.Epoch();
    for (uint64_t serial = 1; serial < 8; ++serial) {
        quality.Observe(old_epoch, serial, 15.0, 3);
    }
    quality.Invalidate();
    quality.Observe(old_epoch, 8, 15.0, 3);
    const auto epoch = quality.Epoch();
    for (uint64_t serial = 9; serial < 16; ++serial) {
        quality.Observe(epoch, serial, 15.0, 3);
        quality.Observe(epoch, serial, 15.0, 3);
    }
    EXPECT_EQ(quality.Samples(3), 3u);
    quality.Observe(epoch, 17, 15.0, 3);
    EXPECT_EQ(quality.Samples(3), 3u);
    for (uint64_t serial = 18; serial <= 24; ++serial) {
        quality.Observe(epoch, serial, 15.0, 3);
    }
    EXPECT_EQ(quality.Samples(3), 2u);
    EXPECT_EQ(quality.Samples(1), 1u);
}

TEST(RayGiQualityPolicy, UsesStrictThresholdsAndNeverExceedsPreset) {
    gfx::RayGiAdaptiveQuality quality;
    const auto epoch = quality.Epoch();
    for (uint64_t serial = 1; serial <= 8; ++serial) {
        quality.Observe(epoch, serial, 14.0, 2);
    }
    EXPECT_EQ(quality.Samples(2), 2u);
    for (uint64_t serial = 9; serial <= 16; ++serial) {
        quality.Observe(epoch, serial, 15.0, 2);
    }
    EXPECT_EQ(quality.Samples(2), 1u);
    for (uint64_t serial = 17; serial <= 106; ++serial) {
        quality.Observe(epoch, serial, 10.0, 2);
    }
    EXPECT_EQ(quality.Samples(2), 1u);
    for (uint64_t serial = 107; serial <= 300; ++serial) {
        quality.Observe(epoch, serial, 9.0, 2);
    }
    EXPECT_EQ(quality.Samples(2), 2u);
}

TEST(RayGiQualityPolicy, MissingNrdBypassesProductionAndPreservesRawDiagnostics) {
    const gfx::RayGiCapabilities available{true, true, true, true, true, true};
    using enum gfx::RayGiFault;
    EXPECT_EQ(gfx::RayGiUnavailable(available, true, None), None);
    EXPECT_EQ(gfx::RayGiUnavailable(available, true, MissingNrd), MissingNrd);
    EXPECT_EQ(gfx::RayGiUnavailable(available, false, MissingNrd), None);
    EXPECT_EQ(gfx::RayGiUnavailable(available, true, MissingRayQuery), MissingRayQuery);
    EXPECT_EQ(gfx::RayGiUnavailable(available, true, MissingAccelerationStructure), MissingAccelerationStructure);
    EXPECT_EQ(gfx::RayGiUnavailable(available, true, MissingBufferDeviceAddress), MissingBufferDeviceAddress);
    EXPECT_EQ(gfx::RayGiUnavailable(available, true, MissingBindings), MissingBindings);
    EXPECT_EQ(gfx::RayGiUnavailable(available, true, MissingFormat), MissingFormat);
    auto actual = available;
    actual.buffer_device_address = false;
    EXPECT_EQ(gfx::RayGiUnavailable(actual, true, None), MissingBufferDeviceAddress);
}

TEST(RayGiQualityPolicy, BudgetBoundaryUsesPaddedBytesWithoutOverflow) {
    EXPECT_TRUE(gfx::RayGiFitsBudget(16, 48, 64, gfx::RayGiFault::None));
    EXPECT_FALSE(gfx::RayGiFitsBudget(16, 49, 64, gfx::RayGiFault::None));
    EXPECT_FALSE(gfx::RayGiFitsBudget(UINT64_MAX, 1, 64, gfx::RayGiFault::None));
    EXPECT_FALSE(gfx::RayGiFitsBudget(0, 1, 64, gfx::RayGiFault::Budget));
}

TEST(RayGiQualityPolicy, InjectedDeviceLossUsesRasterButRealDeviceLossIsFatal) {
    using enum gfx::RayGiFailureAction;
    EXPECT_EQ(gfx::RayGiFailure(VK_SUCCESS, gfx::RayGiFault::None), Continue);
    EXPECT_EQ(gfx::RayGiFailure(VK_SUCCESS, gfx::RayGiFault::DeviceLost), Bypass);
    EXPECT_EQ(gfx::RayGiFailure(VK_ERROR_DEVICE_LOST, gfx::RayGiFault::DeviceLost), Fatal);
    EXPECT_EQ(gfx::RayGiFailure(VK_ERROR_OUT_OF_DEVICE_MEMORY, gfx::RayGiFault::None), Bypass);
}

TEST(RayGiQualityPolicy, SpawnOverflowKeepsNewest128WithStableTies) {
    struct Candidate { unsigned id, age; };
    std::vector<Candidate> candidates;
    for (unsigned id = 0; id < 130; ++id) {
        candidates.push_back({id, id == 129 ? 2u : 1u});
    }
    gfx::KeepNewestRayGiCasters(candidates, &Candidate::age);
    ASSERT_EQ(candidates.size(), 128u);
    EXPECT_EQ(candidates.front().id, 129u);
    for (unsigned index = 1; index < candidates.size(); ++index) {
        EXPECT_EQ(candidates[index].id, index - 1);
    }
}

} // namespace
