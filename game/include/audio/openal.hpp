#pragma once

#include "audio/spatializer.hpp"
#include <memory>
#include <cstdint>

namespace game_audio {
std::unique_ptr<audio::Spatializer> OpenSpatializer(int rate, bool headphones);
void ConfigureSpatialAudio(int mode);
struct SpatialStats {
    int requested{}, active{};
    std::uint64_t frames{}, faults{};
};
SpatialStats SpatialAudioStats();
} // namespace game_audio
