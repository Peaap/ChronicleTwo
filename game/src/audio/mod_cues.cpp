#include "audio/mod_cues.hpp"
#include "platform/datapacks.hpp"
#include "platform/pack_manager.hpp"
#include "audio/trace.hpp"
#include <format>
#define CT_HOST_BUILD
#include "georamod_audio.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cstdio>
#include <set>

namespace game_audio {
namespace {
constexpr size_t mib = 1024 * 1024;
constexpr size_t bank_limit = 4 * mib, total_limit = 32 * mib;
// Both the validator and the playback worker use the published sequence name.
std::string SequenceKey(std::string_view path) {
    if (!path.ends_with(".wav") || !path.contains(".sound/sequences/")) return {};
    if (path.starts_with("audio/music/snd2/bgm/")) path.remove_prefix(sizeof("audio/music/") - 1);
    else if (path.starts_with("audio/ambience/snd2/env/")) path.remove_prefix(sizeof("audio/ambience/") - 1);
    else return {};
    return std::string(path.substr(0, path.size() - 4)) + ".json";
}
constexpr std::string_view letters = "abcdefghijklmnopqrstuvwxyz0123456789_-";
struct Definition {
    int id;
    std::string file;
    audio::Bus bus;
    bool loop;
};

bool Namespace(std::string_view id) {
    return !id.empty() && id.size() <= 48 && id.front() != '.' && id.back() != '.' &&
           id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-.") == id.npos;
}

std::vector<Definition> Parse(const vfs::Ref &file) {
    std::vector<uint8_t> bytes;
    if (!datapacks::ReadFileBytes(file, bytes, 16384)) return {};
    using json = nlohmann::json;
    std::vector<Definition> result;
    try {
        const auto doc = json::parse(bytes);
        const auto &version = doc.at("schema_version");
        const auto &list = doc.at("cues");
        if (!version.is_number_integer() || version != 1 || !list.is_array() || list.empty() || list.size() > 32) return {};
        std::set<int> ids;
        for (const auto &cue : list) {
            const auto &id = cue.at("id");
            if (!id.is_number_unsigned() || id.get<uint64_t>() < 1 || id.get<uint64_t>() > 65535 ||
                !ids.insert(id.get<int>()).second) return {};
            const auto path = cue.at("file").get<std::string>();
            if (path.size() <= 4 || path.size() > 64 || !path.ends_with(".wav") ||
                path.substr(0, path.size()-4).find_first_not_of(letters) != path.npos) return {};
            const auto route = cue.value("bus", "effects");
            audio::Bus bus;
            if (route == "effects") bus = audio::Bus::Effects;
            else if (route == "ambience") bus = audio::Bus::Ambience;
            else if (route == "menu") bus = audio::Bus::Menu;
            else return {};
            if (cue.contains("loop") && !cue.at("loop").is_boolean()) return {};
            result.push_back({id.get<int>(), path, bus, cue.value("loop", false)});
        }
    } catch (const json::exception &) { return {}; }
    return result;
}

std::shared_ptr<audio::PcmTrack> Wave(const vfs::Ref &file, bool music) {
    std::vector<uint8_t> bytes;
    if (!datapacks::ReadFileBytes(file, bytes, music ? 64*mib : mib)) return {};
    return audio::LoadPackWave(bytes, music ? 64*mib : mib, music ? 600 : 5);
}

void Skip(const vfs::Ref &file) {
    std::fprintf(stderr, "GeoraMod audio: skipping %s, trying lower priority\n", file.Display().c_str());
}

// The worker owns immutable VFS references. It never consults mutable mount state.
struct Recordings {
    std::shared_ptr<const AudioIndex> files;
    std::unique_ptr<audio::TrackCache> cache;
};
Recordings &Music() {
    static Recordings recordings;
    return recordings;
}
} // namespace

void MountMusic(const AudioIndex &assets) {
    auto &music = Music();
    auto files = std::make_shared<AudioIndex>();
    for (const auto &[key, candidates] : assets) {
        if (auto sequence = SequenceKey(key); !sequence.empty())
            files->emplace(std::move(sequence), candidates);
    }
    music.files = files;
    if (!music.cache && files->empty()) return;
    auto loader = [files](const std::string &key) -> std::shared_ptr<const audio::PcmTrack> {
        for (const auto &file : files->at(key)) {
            if (auto pcm = Wave(file, true)) {
                audio::Trace("GeoraMod sequence %s <- %s", key.c_str(), file.Display().c_str());
                return pcm;
            }
            Skip(file);
        }
        return {};
    };
    if (music.cache) music.cache->Reset(loader);
    else music.cache = std::make_unique<audio::TrackCache>(loader);
}

std::shared_ptr<const audio::PendingTrack> ModMusic(std::string_view sequence) {
    auto &music = Music();
    if (!music.cache || music.files->empty()) return {};
    const auto key = vfs::FoldKey(sequence);
    return music.files->contains(key) ? music.cache->Request(key) : nullptr;
}

namespace {
std::shared_ptr<audio::PcmTrack> Recording(const vfs::Ref &file) {
    const auto key = vfs::FoldKey(file.Name());
    if (!key.ends_with(".wav")) return {};
    if (key.starts_with("audio/")) return Wave(file, !SequenceKey(key).empty());
    // Match the existing dialogue and instrument decoders for legacy packs.
    std::vector<uint8_t> bytes;
    std::string error;
    if (!datapacks::ReadFileBytes(file, bytes)) return {};
    return audio::LoadPcmTrack(bytes, ".wav", error);
}
} // namespace

std::shared_ptr<audio::PcmTrack> DecodePreview(const vfs::Ref &file) {
    auto pcm = Recording(file);
    if (!pcm) return {};
    pcm->loop = false;
    const auto limit = size_t(pcm->rate) * 12 * 2;
    if (pcm->samples.size() > limit) {
        pcm->samples.resize(limit);
        const size_t fade = size_t(pcm->rate) / 20;
        for (size_t i = 0; i < fade; ++i)
            for (size_t ch = 0; ch < 2; ++ch)
                pcm->samples[limit - 2 - 2*i + ch] *= float(i) / float(fade);
    }
    return pcm;
}

bool AudioReview::Inspect(std::string_view key, const vfs::Ref &file, std::string &summary, std::string &error) {
    if (!key.starts_with("audio/")) {
        if (key.ends_with(".sound/bank.json") || (key.contains(".sound/sequences/") && key.ends_with(".json")))
            documents_.try_emplace(std::string(key), file);
        if (!key.ends_with(".wav")) return false;
        if (const auto pcm = Recording(file)) {
            frames_.try_emplace(std::string(key), pcm->Frames());
            summary = std::format("{} {} Hz  {} ms", key.contains(".sound/samples/") ? "Sample" : "WAV",
                                  pcm->rate, pcm->Frames() * 1000 / pcm->rate);
        } else error = "unreadable WAV recording";
        return true;
    }
    const auto rest = key.substr(6);
    const auto split = rest.find('/');
    if (split == rest.npos) {
        if (!rest.ends_with(".wav") && rest != "cues.json") return false;
        error = "missing cue namespace or sequence directory";
        return true;
    }
    const auto name = rest.substr(split + 1);
    if (name == "cues.json") {
        const auto list = Parse(file);
        if (!Namespace(rest.substr(0, split)) || list.empty()) error = "invalid audio cue list or namespace";
        else {
            summary = "Audio cues   " + std::to_string(list.size());
            auto [bank, added] = banks_.try_emplace(std::string(key));
            if (added) {
                const std::string directory(key.substr(0, key.size() - name.size()));
                for (const auto &cue : list) bank->second.push_back(directory + cue.file);
            }
        }
        return true;
    }
    if (!name.ends_with(".wav")) return false;
    const bool music = !SequenceKey(key).empty();
    if (!music && (name.contains('/') || !Namespace(rest.substr(0, split)) || name.size() <= 4 ||
                   name.size() > 64 || name.substr(0, name.size()-4).find_first_not_of(letters) != name.npos)) {
        error = "invalid cue filename or music path";
    } else if (const auto track = Wave(file, music)) {
        if (!music) sizes_.try_emplace(std::string(key), track->samples.size() * sizeof(int16_t));
        const char *label = !music ? "Cue" : key.starts_with("audio/music/") ? "Music" : "Ambience";
        summary = std::format("{} {} Hz  {} ms", label, track->rate, track->Frames()*1000 / track->rate);
    } else error = "invalid or oversized PCM16 WAV";
    return true;
}

void AudioReview::Finish(datapacks::manager::Review &review, const std::shared_ptr<const vfs::Mount> &base,
                         const std::atomic_bool &cancel) const {
    auto &errors = review.errors;
    for (const auto &[key, files] : banks_) {
        size_t bytes = 0;
        for (const auto &file : files) {
            auto it = sizes_.find(file);
            if (it == sizes_.end()) errors.push_back(key + " - missing valid recording " + file);
            else bytes += it->second;
        }
        if (bytes > bank_limit) errors.push_back(key + " - exceeds 4 MiB of decoded audio");
    }
    const auto resolve = [&](const std::string &key) {
        const auto it = documents_.find(key);
        return it != documents_.end() ? it->second : vfs::Find(base, key);
    };
    // A modded bank may change the loop range. Check each affected bank once
    // against the draft order, without consulting the live mount list.
    std::set<std::string> checked;
    for (const auto &asset : review.assets) {
        if (cancel) return;
        const auto key = vfs::FoldKey(asset.path);
        if (!key.ends_with(".wav")) continue;
        if (const auto sequence = SequenceKey(key); !sequence.empty()) {
            if (!resolve(sequence)) review.warnings.push_back(asset.pack + " / " + asset.path + " - missing sequence " + sequence);
            continue;
        }
        const auto suffix = key.find("/samples/");
        if (suffix == key.npos || !key.substr(0, suffix).ends_with(".sound")) continue;
        const auto bank = key.substr(0, suffix) + "/bank.json";
        if (!checked.insert(bank).second) continue;
        auto source = resolve(bank);
        if (!source) {
            review.warnings.push_back(asset.pack + " / " + asset.path + " - missing sound bank " + bank);
            continue;
        }
        std::vector<uint8_t> bytes;
        if (!datapacks::ReadFileBytes(source, bytes, 8*mib)) {
            review.warnings.push_back(bank + " - could not verify sample lengths");
            continue;
        }
        try {
            const auto doc = nlohmann::json::parse(bytes);
            for (const auto &sample : doc.at("vags")) {
                if (sample.is_null()) continue;
                const auto path = vfs::FoldKey(sample.at("wav").get<std::string>());
                const auto frames = frames_.find(path);
                if (frames == frames_.end()) continue;
                const auto end = sample.at("loop_end").get<std::int64_t>();
                if (end > frames->second)
                    errors.push_back(std::format("{} - bank needs {} frames, recording has {}", path, end, frames->second));
            }
        } catch (const nlohmann::json::exception &) {
            errors.push_back(bank + " - invalid sample table");
        }
    }
}

CueBank::~CueBank() {
    StopAll();
    budget_.bytes -= bytes_;
}

bool CueBank::Load(std::string_view plugin) {
    if (!Namespace(plugin) || !cues_.empty()) return false;
    const std::string directory = "audio/" + std::string(plugin) + "/";
    for (const auto &manifest : datapacks::Candidates(directory + "cues.json")) {
        if (!datapacks::IsReplacement(manifest)) continue;
        const auto definitions = Parse(manifest);
        decltype(cues_) bank;
        size_t bytes = 0;
        for (const auto &def : definitions) {
            for (const auto &file : datapacks::Candidates(directory + def.file)) {
                if (!datapacks::IsReplacement(file)) continue;
                auto pcm = Wave(file, false);
                if (!pcm) { Skip(file); continue; }
                const auto size = pcm->samples.size() * sizeof(int16_t);
                if (bytes + size > bank_limit || budget_.bytes + bytes + size > total_limit) { Skip(file); continue; }
                pcm->loop = def.loop;
                bytes += size;
                bank.emplace(def.id, Cue{std::move(pcm), def.bus});
                break;
            }
            if (!bank.contains(def.id)) break;
        }
        if (bank.empty() || bank.size() != definitions.size()) { Skip(manifest); continue; }
        cues_ = std::move(bank);
        audio::Trace("GeoraMod cue bank <- %s (%zu cues)", manifest.Display().c_str(), cues_.size());
        bytes_ = bytes;
        budget_.bytes += bytes;
        return true;
    }
    return false;
}

void CueBank::Release(Voice &voice) {
    mixer_.RemoveStreamChannel(&voice.stream);
    voice.stream.Close();
    voice.id = 0;
    --budget_.voices;
}

void CueBank::Reap() {
    for (auto &v : voices_) if (v.id && v.stream.State() == audio::StreamState::Ended) Release(v);
}

void CueBank::StopAll() {
    for (auto &v : voices_) if (v.id) Release(v);
}

uint32_t CueBank::Execute(const ct_command &cmd) {
    if (cues_.empty()) return CT_DENIED;
    if (cmd.size != sizeof(ct_command) || !cmd.request_id || cmd.quantity < 0 ||
        cmd.quantity > ct_audio_mix(100, 100)) return CT_INVALID;
    Reap();
    const float gain = float(cmd.quantity / 201) / 100.f;
    const float pan = float(cmd.quantity % 201 - 100) / 100.f;
    const auto mix = [&](Voice &voice) {
        voice.stream.SetVolume(gain * std::min(1.f, 1.f-pan), gain * std::min(1.f, 1.f+pan));
    };
    if (cmd.kind == CT_AUDIO_PLAY_V1) {
        const auto it = cues_.find(cmd.item);
        if (it == cues_.end() || cmd.request_id <= last_) return CT_INVALID;
        auto slot = std::ranges::find(voices_, 0u, &Voice::id);
        if (slot == voices_.end() || budget_.voices >= 16) return CT_QUEUE_FULL;
        const auto &cue = it->second;
        slot->stream.Open(cue.track);
        slot->stream.SetLoop(cue.track->loop);
        mix(*slot);
        slot->stream.Play();
        mixer_.AddStreamChannel(&slot->stream, cue.bus);
        slot->id = last_ = cmd.request_id;
        ++budget_.voices;
        return CT_GRANTED;
    }
    auto slot = std::ranges::find(voices_, cmd.request_id, &Voice::id);
    if (cmd.item || slot == voices_.end()) return CT_INVALID;
    if (cmd.kind == CT_AUDIO_UPDATE_V1) mix(*slot);
    else if (cmd.kind == CT_AUDIO_STOP_V1 && !cmd.quantity) Release(*slot);
    else return CT_INVALID;
    return CT_GRANTED;
}
} // namespace game_audio
