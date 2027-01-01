#pragma once

#include <cstdint>
#include <memory>
#include <string_view>

#include "audio/bus.hpp"

namespace audio {
struct PcmTrack;
class SqFile;
class StreamChannel;
}
struct Config;

// Game thread only. Keep a handle across callbacks and scene transitions, never
// a bare driver port. Device callbacks read only Kazarov's synchronized state.
namespace game_audio {
struct Playback {
    int port = -1;
    std::uint64_t generation = 0;
};

Playback Current(int port);
bool Valid(Playback handle);
Playback Sequence(int port, std::shared_ptr<const audio::SqFile> file, std::string_view name);
Playback Movie(int port, std::shared_ptr<const audio::PcmTrack> track);
void Play(Playback handle);
void Pause(Playback handle, bool paused);
void Volume(Playback handle, int volume);
void Stop(Playback handle);
void EndSession();
void LogPlayback();
void Apply(const Config &config);
void AttachDialogue(audio::StreamChannel &stream);
} // namespace game_audio
