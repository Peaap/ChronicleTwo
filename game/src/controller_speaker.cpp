#include "controller_speaker.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

#include "audio/manager.hpp"
#include "audio/mixer.hpp"
#include "audio/sound_runtime.hpp"
#include "audio/stream.hpp"
#include "dualsense_haptics.hpp"
#include "log/log.hpp"
#include "platform/audio_device.hpp"
#include "platform/config.hpp"

namespace {

constexpr int    kChunkFrames = 1024;
constexpr Uint64 kRetryMs = 3000;

// Windows names the DualSense's audio endpoint after the pad ("Speakers (DualSense Wireless
// Controller)"), including the one DSX's DualSense emulation creates for a Bluetooth pad.
constexpr const char *kDeviceNames[] = {"dualsense", "wireless controller"};

std::mutex                          g_mutex;
std::vector<audio::StreamChannel *> g_channels;
audio::PlaybackDevice               g_device;
SpeakerFinder                       g_finder = nullptr;
bool                                g_paused = false;

struct SpeakerMix {
    float gain{}, dialogue{}, strength{};
    bool  effects{};
};

SpeakerMix         g_settings;
bool               g_session_active = false;
bool               g_tried = false;
Uint64             g_last_try = 0;
std::vector<float> g_chunk;
std::vector<float> g_mix;
std::vector<float> g_effects;
std::vector<float> g_haptics;
// 4 when the device has the DualSense's actuator channels behind its speaker pair, else 2.
int g_channels_out = 2;

std::string Lower(const char *text) {
    std::string out;
    for (const char *c = text; *c != '\0'; c++) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*c))));
    }
    return out;
}

void SDLCALL Feed(void * /*unused*/, SDL_AudioStream *stream, int additional_amount, int /*unused*/) {
    const int stride = g_channels_out;
    int       frames = additional_amount / static_cast<int>(sizeof(float) * stride);
    if (frames <= 0 || g_device.Failed()) {
        return;
    }
    audio::CallbackTimer timer(g_device.metrics, frames, audio::kSpuRate);
    while (frames > 0) {
        const int count = std::min(frames, kChunkFrames);
        std::fill_n(g_mix.begin(), count * 2, 0.0f);
        SpeakerMix mix;
        {
            auto lock = audio::RenderLock(g_mutex);
            if (lock) {
                mix = g_settings;
                for (audio::StreamChannel *channel : g_channels) {
                    channel->Render(g_mix.data(), count, audio::kSpuRate, mix.gain * mix.dialogue);
                }
            }
        }
        ControllerSpeakerMixer().Render(g_effects.data(), count);
        for (int i = 0; i < count * 2; i++) {
            g_mix[i] += g_effects[i] * mix.gain;
        }
        if (stride == 4) {
            HapticsRender(g_haptics.data(), count, mix.strength, mix.effects);
        }
        // The pad has one small speaker; both sides carry the mono sum.
        for (int i = 0; i < count; i++) {
            const float mono = std::clamp((g_mix[i * 2] + g_mix[i * 2 + 1]) * 0.5f, -1.0f, 1.0f);
            g_chunk[i * stride] = g_chunk[i * stride + 1] = mono;
            if (stride == 4) {
                g_chunk[i * 4 + 2] = g_haptics[i * 2];
                g_chunk[i * 4 + 3] = g_haptics[i * 2 + 1];
            }
        }
        if (!g_device.Put(stream, g_chunk.data(), count * static_cast<int>(sizeof(float) * stride))) {
            return;
        }
        frames -= count;
    }
}

SDL_AudioDeviceID FindDevice(int &channels) {
    int                count = 0;
    SDL_AudioDeviceID *devices = SDL_GetAudioPlaybackDevices(&count);
    SDL_AudioDeviceID  found = 0;
    for (int i = 0; devices != nullptr && i < count && found == 0; i++) {
        const char *name = SDL_GetAudioDeviceName(devices[i]);
        if (name == nullptr) {
            continue;
        }
        const std::string lower = Lower(name);
        for (const char *match : kDeviceNames) {
            if (lower.contains(match)) {
                SDL_AudioSpec native{};
                int           frames = 0;
                SDL_GetAudioDeviceFormat(devices[i], &native, &frames);
                CT_LOG_INFO(Audio, "controller speaker: using \"{}\" ({} channels, {} Hz){}", name, native.channels,
                            native.freq, native.channels >= 4 ? ", haptics on channels 3-4" : "");
                channels = native.channels;
                found = devices[i];
                break;
            }
        }
    }
    SDL_free(devices);
    return found;
}

// Opens the device the first time a voice or effect asks for it. The menus ask every step, so after
// a failed attempt the next one waits a while; a pad plugged in later is found then.
bool EnsureOpen() {
    // MIDI resets also run during static construction and teardown. They
    // must never start an SDL callback outside the host audio lifetime.
    if (!g_session_active || g_paused) {
        return false;
    }
    if (g_device.Stream()) {
        return !g_device.Failed();
    }
    const Uint64 now = g_device.driver->ticks();
    if (g_tried && now - g_last_try < kRetryMs) {
        return false;
    }
    const bool first = !g_tried;
    g_tried = true;
    g_last_try = now;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        ++g_device.metrics.open_failures;
        return false;
    }
    int                     channels = 0;
    const SDL_AudioDeviceID device = g_finder(channels);
    if (device == 0) {
        if (first) {
            CT_LOG_INFO(Audio, "controller speaker: no DualSense audio device; sounds stay on the main output");
        }
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
    // A quad device carries the speaker on its front pair and the actuators on its rear pair.
    g_channels_out = channels >= 4 ? 4 : 2;
    g_chunk.assign(kChunkFrames * g_channels_out, 0.0f);
    g_haptics.assign(kChunkFrames * 2, 0.0f);
    g_mix.assign(kChunkFrames * 2, 0.0f);
    g_effects.assign(kChunkFrames * 2, 0.0f);
    const SDL_AudioSpec spec{.format = SDL_AUDIO_F32, .channels = g_channels_out, .freq = audio::kSpuRate};
    if (!g_device.Start(device, spec, Feed)) {
        CT_LOG_WARN(Audio, "controller speaker: cannot start device: {}", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
    return true;
}

// Destroy joins Feed. Never hold the routing lock while closing. Only then can
// the main mixer resume advancing the same StreamChannels at their current positions.
void ReturnRoutes() {
    g_device.Close();
    for (auto *channel : g_channels) {
        game_audio::AttachDialogue(*channel);
    }
    g_channels.clear();
    g_channels_out = 2;
    SoundResetControllerOutputs();
    HapticsResetOutput();
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    g_last_try = g_device.driver->ticks();
}

} // namespace

void ControllerSpeakerApplySettings(const Config &config) {
    if (!g_session_active) {
        return;
    }
    const auto       mode = config.dualsense_haptics;
    std::scoped_lock lock(g_mutex);
    g_settings = {config.master_volume * config.controller_volume, config.dialogue_volume,
                  mode == ConfigHaptics::Off ? 0.0f : config.haptics_strength,
                  mode == ConfigHaptics::Full};
}

void ControllerSpeakerStartSession(const audio::PlaybackDriver *driver, SpeakerFinder finder) {
    if (g_session_active) {
        return;
    }
    g_device.driver = driver ? driver : &audio::sdl_playback;
    g_finder = finder ? finder : FindDevice;
    g_session_active = true;
    ControllerSpeakerApplySettings(ConfigGet());
}

void ControllerSpeakerPoll(bool paused) {
    if (!g_session_active) {
        return;
    }
    if (g_paused != paused) {
        g_paused = paused;
        if (g_device.Stream() && !g_device.Pause(paused)) {
            ReturnRoutes();
        }
    }
    if (g_device.Stream() && !paused && !g_device.Healthy()) {
        CT_LOG_WARN(Audio, "controller speaker: lost playback, returning voices to main mixer");
        ReturnRoutes();
    }
}

audio::OutputStats ControllerSpeakerStats() { return g_device.metrics.Snapshot(); }

void ControllerSpeakerRemoved(std::uint32_t id) { g_device.Removed(id); }

bool ControllerSpeakerOpen() { return EnsureOpen(); }

void ControllerSpeakerShutdown() {
    if (g_device.Stream()) {
        ReturnRoutes();
    }
    g_session_active = g_tried = g_paused = false;
    g_device.driver = &audio::sdl_playback;
}

bool ControllerHapticsChannels() {
    return g_device.Stream() && g_channels_out == 4;
}

audio::Mixer &ControllerSpeakerMixer() {
    // The pad's speaker is small and dry: the effects play without the default mixer's reverb.
    static audio::Mixer                mixer(audio::kSpuRate);
    [[maybe_unused]] static const bool dry = (mixer.SetReverbEnabled(false), true);
    return mixer;
}

bool ControllerSpeakerRoute(audio::StreamChannel *channel) {
    if (!channel || !EnsureOpen()) {
        return false;
    }
    audio::DefaultMixer().RemoveStreamChannel(channel);
    std::scoped_lock lock(g_mutex);
    if (std::ranges::find(g_channels, channel) == g_channels.end()) {
        g_channels.push_back(channel);
    }
    return true;
}

void ControllerSpeakerRelease(audio::StreamChannel *channel) {
    {
        std::scoped_lock lock(g_mutex);
        if (std::erase(g_channels, channel) == 0) {
            return;
        }
    }
    game_audio::AttachDialogue(*channel);
}
