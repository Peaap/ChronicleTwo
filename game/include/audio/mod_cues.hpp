#pragma once

#include "audio/mixer.hpp"
#include "audio/stream.hpp"
#include "audio/track_cache.hpp"
#include "platform/vfs.hpp"
#include <array>
#include <string>
#include <unordered_map>

struct ct_command;
namespace datapacks::manager { struct Review; }

namespace game_audio {
using AudioIndex = std::unordered_map<std::string, std::vector<vfs::Ref>>;
void MountMusic(const AudioIndex &assets);
std::shared_ptr<const audio::PendingTrack> ModMusic(std::string_view sequence);
std::shared_ptr<audio::PcmTrack> DecodePreview(const vfs::Ref &file);
// Private to one Home validation pass. Higher priority files arrive first.
class AudioReview {
public:
    bool Inspect(std::string_view key, const vfs::Ref &file, std::string &summary, std::string &error);
    void Finish(datapacks::manager::Review &review, const std::shared_ptr<const vfs::Mount> &base,
                const std::atomic_bool &cancel) const;
private:
    std::unordered_map<std::string, std::vector<std::string>> banks_;
    std::unordered_map<std::string, size_t> sizes_;
    std::unordered_map<std::string, vfs::Ref> documents_;
    std::unordered_map<std::string, std::int64_t> frames_;
};

// Owned by the plugin runtime. Only the game thread mutates this accounting.
struct CueBudget {
    size_t voices = 0, bytes = 0;
};

class CueBank {
public:
    explicit CueBank(CueBudget &budget, audio::Mixer &mixer = audio::DefaultMixer())
        : budget_(budget), mixer_(mixer) {}
    ~CueBank();
    CueBank(const CueBank &) = delete;
    CueBank &operator=(const CueBank &) = delete;
    bool Load(std::string_view plugin);
    uint32_t Execute(const ct_command &cmd);
    void StopAll();
    void Reap();

private:
    struct Voice {
        uint32_t id = 0;
        audio::StreamChannel stream;
    };
    struct Cue {
        std::shared_ptr<const audio::PcmTrack> track;
        audio::Bus bus;
    };
    void Release(Voice &voice);
    CueBudget &budget_;
    audio::Mixer &mixer_;
    std::unordered_map<int, Cue> cues_;
    std::array<Voice, 4> voices_;
    uint32_t last_ = 0;
    size_t bytes_ = 0;
};
} // namespace game_audio
