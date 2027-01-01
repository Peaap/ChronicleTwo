#include "audio/openal.hpp"
#include "audio/mixer.hpp"

#include <AL/alext.h>
#include <SDL3/SDL_filesystem.h>
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace game_audio {
namespace {
int requested{}, active{};
std::atomic<std::uint64_t> rendered_frames{}, faults{};
std::uint64_t fault_baseline{};
// SDL owns output, device changes and the audio clock. OpenAL Soft renders only
// positional voices and their room returns into that same clock.
class Loopback final : public audio::Spatializer {
    struct Channel {
        std::array<float, kFrames> mono{};
        audio::Direction direction{};
        int cursor{};
        bool used{};
    };
    HMODULE library{};
    ALCdevice *device{};
    ALCcontext *context{};
    LPALCGETPROCADDRESS lookup{};
    LPALCCLOSEDEVICE close{};
    LPALCDESTROYCONTEXT destroy{};
    LPALCRENDERSAMPLESSOFT render{};
    LPALCGETERROR device_error{};
    LPALGETERRORDIRECT error{};
    LPALSOURCE3FDIRECT position{};
    LPALSOURCEIDIRECT source_i{};
    LPALFILTERFDIRECT filter_f{};
    LPALEFFECTFDIRECT effect_f{};
    LPALAUXILIARYEFFECTSLOTIDIRECT slot_i{};
    LPALAUXILIARYEFFECTSLOTFDIRECT slot_f{};
    LPALDELETEFILTERSDIRECT delete_filters{};
    LPALDELETEEFFECTSDIRECT delete_effects{};
    LPALDELETEAUXILIARYEFFECTSLOTSDIRECT delete_slots{};
    ALuint effect{}, filter{};
    std::array<ALuint, 2> slots{};
    std::array<audio::Room, 2> rooms{};
    int rate_hz{}, target{}, fade_left{}, decay_frames{};
    bool has_room{};
    LPALDELETESOURCESDIRECT delete_sources{};
    LPALDELETEBUFFERSDIRECT delete_buffers{};
    std::array<ALuint, audio::kVoices> sources{}, buffers{};
    std::array<Channel, audio::kVoices> channels{};
    std::array<float, kFrames * 2> output{};
    bool failed{};
    int tail{};

    template<class Fn>
    Fn Proc(const char *name) const {
        return reinterpret_cast<Fn>(lookup(device, name));
    }

    bool PrepareEffects() {
        auto make_effect = Proc<LPALGENEFFECTSDIRECT>("alGenEffectsDirect");
        auto make_slots = Proc<LPALGENAUXILIARYEFFECTSLOTSDIRECT>("alGenAuxiliaryEffectSlotsDirect");
        auto make_filter = Proc<LPALGENFILTERSDIRECT>("alGenFiltersDirect");
        auto effect_i = Proc<LPALEFFECTIDIRECT>("alEffectiDirect");
        auto filter_i = Proc<LPALFILTERIDIRECT>("alFilteriDirect");
        auto send = Proc<LPALSOURCE3IDIRECT>("alSource3iDirect");
        source_i = Proc<LPALSOURCEIDIRECT>("alSourceiDirect");
        filter_f = Proc<LPALFILTERFDIRECT>("alFilterfDirect");
        effect_f = Proc<LPALEFFECTFDIRECT>("alEffectfDirect");
        slot_i = Proc<LPALAUXILIARYEFFECTSLOTIDIRECT>("alAuxiliaryEffectSlotiDirect");
        slot_f = Proc<LPALAUXILIARYEFFECTSLOTFDIRECT>("alAuxiliaryEffectSlotfDirect");
        delete_filters = Proc<LPALDELETEFILTERSDIRECT>("alDeleteFiltersDirect");
        delete_effects = Proc<LPALDELETEEFFECTSDIRECT>("alDeleteEffectsDirect");
        delete_slots = Proc<LPALDELETEAUXILIARYEFFECTSLOTSDIRECT>("alDeleteAuxiliaryEffectSlotsDirect");
        if (!make_effect || !make_slots || !make_filter || !effect_i || !filter_i || !send || !source_i ||
            !filter_f || !effect_f || !slot_i || !slot_f || !delete_filters || !delete_effects || !delete_slots)
            return false;
        make_effect(context, 1, &effect);
        make_slots(context, 2, slots.data());
        make_filter(context, 1, &filter);
        if (error(context) != AL_NO_ERROR) return false;
        effect_i(context, effect, AL_EFFECT_TYPE, AL_EFFECT_REVERB);
        filter_i(context, filter, AL_FILTER_TYPE, AL_FILTER_LOWPASS);
        for (int i = 0; i < 2; ++i) {
            slot_f(context, slots[i], AL_EFFECTSLOT_GAIN, 0);
            for (auto source : sources)
                send(context, source, AL_AUXILIARY_SEND_FILTER, ALint(slots[i]), i, AL_FILTER_NULL);
        }
        return error(context) == AL_NO_ERROR;
    }

    // EFX copies filter parameters when attached. One scratch filter suffices
    // for every source. Obstructions reduce direct sound more than reflections.
    void Filter(int index, audio::Direction d) noexcept {
        const float blocked = std::clamp(d.occlusion, 0.f, 1.f);
        const float air = std::clamp((d.distance - 160.f) / 1040.f, 0.f, 1.f);
        if (!blocked && !air) {
            source_i(context, sources[index], AL_DIRECT_FILTER, AL_FILTER_NULL);
            return;
        }
        filter_f(context, filter, AL_LOWPASS_GAIN, 1.f - .59f * blocked);
        filter_f(context, filter, AL_LOWPASS_GAINHF, (1.f - .69f * air) * (1.f - .89f * blocked));
        source_i(context, sources[index], AL_DIRECT_FILTER, ALint(filter));
    }

    // OpenAL invokes this synchronously inside alcRenderSamplesSOFT. All sources
    // have the output sample rate and a fixed pitch. Warm-up primes its lookahead.
    static ALsizei AL_APIENTRY Read(void *user, void *data, ALsizei bytes) noexcept {
        auto &channel = *static_cast<Channel *>(user);
        const int count = bytes / int(sizeof(float));
        const int available = std::max(0, std::min(count, kFrames - channel.cursor));
        auto *out = static_cast<float *>(data);
        if (channel.used && available) {
            std::copy_n(channel.mono.data() + channel.cursor, available, out);
            std::fill(out + available, out + count, 0.f);
        } else {
            std::memset(data, 0, bytes);
        }
        channel.cursor += count;
        return bytes;
    }

public:
    ~Loopback() override {
        if (context) {
            if (sources.front()) delete_sources(context, audio::kVoices, sources.data());
            if (slots.front()) delete_slots(context, 2, slots.data());
            if (effect) delete_effects(context, 1, &effect);
            if (filter) delete_filters(context, 1, &filter);
            if (buffers.front()) delete_buffers(context, audio::kVoices, buffers.data());
            destroy(context);
        }
        if (device) close(device);
        if (library) FreeLibrary(library);
    }

    bool Start(int rate, bool headphones) {
        const char *base = SDL_GetBasePath();
        if (!base || rate <= 0) return false;
        rate_hz = rate;
        const auto dll = std::filesystem::path(reinterpret_cast<const char8_t *>(base)) / "soft_oal.dll";
        library = LoadLibraryExW(dll.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!library) return false;
        lookup = std::bit_cast<LPALCGETPROCADDRESS>(GetProcAddress(library, "alcGetProcAddress"));
        if (!lookup) return false;
        auto open = Proc<LPALCLOOPBACKOPENDEVICESOFT>("alcLoopbackOpenDeviceSOFT");
        close = Proc<LPALCCLOSEDEVICE>("alcCloseDevice");
        if (!open || !close || !(device = open(nullptr))) return false;
        auto create = Proc<LPALCCREATECONTEXT>("alcCreateContext");
        destroy = Proc<LPALCDESTROYCONTEXT>("alcDestroyContext");
        render = Proc<LPALCRENDERSAMPLESSOFT>("alcRenderSamplesSOFT");
        device_error = Proc<LPALCGETERROR>("alcGetError");
        auto query = Proc<LPALCGETINTEGERV>("alcGetIntegerv");
        // Direct calls leave the current context of plugins and other threads alone.
        auto gen_sources = Proc<LPALGENSOURCESDIRECT>("alGenSourcesDirect");
        auto gen_buffers = Proc<LPALGENBUFFERSDIRECT>("alGenBuffersDirect");
        auto attach = Proc<LPALBUFFERCALLBACKDIRECTSOFT>("alBufferCallbackDirectSOFT");
        auto set = Proc<LPALSOURCEIDIRECT>("alSourceiDirect");
        auto play = Proc<LPALSOURCEPLAYVDIRECT>("alSourcePlayvDirect");
        auto distance = Proc<LPALDISTANCEMODELDIRECT>("alDistanceModelDirect");
        position = Proc<LPALSOURCE3FDIRECT>("alSource3fDirect");
        error = Proc<LPALGETERRORDIRECT>("alGetErrorDirect");
        delete_sources = Proc<LPALDELETESOURCESDIRECT>("alDeleteSourcesDirect");
        delete_buffers = Proc<LPALDELETEBUFFERSDIRECT>("alDeleteBuffersDirect");
        if (!create || !destroy || !render || !device_error || !query || !gen_sources || !gen_buffers ||
            !attach || !set || !play || !distance || !position || !error || !delete_sources || !delete_buffers)
            return false;

        const ALCint attrs[] = {ALC_FREQUENCY, rate, ALC_FORMAT_CHANNELS_SOFT, ALC_STEREO_SOFT,
            ALC_FORMAT_TYPE_SOFT, ALC_FLOAT_SOFT, ALC_MONO_SOURCES, audio::kVoices,
            ALC_MAX_AUXILIARY_SENDS, 2, ALC_HRTF_SOFT, headphones ? ALC_TRUE : ALC_FALSE,
            ALC_OUTPUT_LIMITER_SOFT, ALC_FALSE, 0};
        context = create(device, attrs);
        if (!context) return false;
        ALCint hrtf{};
        query(device, ALC_HRTF_SOFT, 1, &hrtf);
        if (device_error(device) != ALC_NO_ERROR || bool(hrtf) != headphones) return false;
        distance(context, AL_NONE); // The game already applied the authored falloff.
        gen_sources(context, audio::kVoices, sources.data());
        gen_buffers(context, audio::kVoices, buffers.data());
        if (error(context) != AL_NO_ERROR) return false;
        for (int i = 0; i < audio::kVoices; ++i) {
            attach(context, buffers[i], AL_FORMAT_MONO_FLOAT32, rate, Read, &channels[i]);
            set(context, sources[i], AL_SOURCE_RELATIVE, AL_TRUE);
            set(context, sources[i], AL_BUFFER, ALint(buffers[i]));
            position(context, sources[i], AL_POSITION, 0, 0, -1);
        }
        if (!PrepareEffects()) return false;
        play(context, audio::kVoices, sources.data());
        if (error(context) != AL_NO_ERROR) return false;
        render(device, output.data(), kFrames);
        for (auto &channel : channels) channel.cursor = 0;
        render(device, output.data(), kFrames);
        for (auto &channel : channels) {
            if (channel.cursor != kFrames) return false;
            channel.cursor = 0;
        }
        return device_error(device) == ALC_NO_ERROR;
    }

    bool UsesRoom() const noexcept override { return has_room && !failed; }

    void ResetRoom() noexcept override {
        if (!has_room) return;
        for (auto slot : slots) {
            slot_f(context, slot, AL_EFFECTSLOT_GAIN, 0);
            slot_i(context, slot, AL_EFFECTSLOT_EFFECT, AL_EFFECT_NULL);
        }
        rooms = {};
        has_room = false;
        fade_left = decay_frames = 0;
        tail = 3 * kFrames;
    }

    // Called by the game thread under the mixer lock. Assign only to a
    // silent return. The other return continues to decay during the fade.
    void SetRoom(audio::Room room) noexcept override {
        if (failed) return;
        // Retire the silent processor off the render thread. Reusing it
        // without detaching would bring a previous room's history back.
        if (has_room && (!fade_left || tail <= 0) && rooms[1 - target].gain > 0) {
            slot_i(context, slots[1 - target], AL_EFFECTSLOT_EFFECT, AL_EFFECT_NULL);
            rooms[1 - target] = {};
        }
        if (has_room && rooms[target] == room) return;
        if (!std::isfinite(room.gain) || !std::isfinite(room.decay) ||
            !std::isfinite(room.high_frequency) || !std::isfinite(room.diffusion)) return;
        room.gain = std::clamp(room.gain, 0.f, 1.f);
        room.decay = std::clamp(room.decay, .1f, 10.f);
        room.high_frequency = std::clamp(room.high_frequency, 0.f, 1.f);
        room.diffusion = std::clamp(room.diffusion, 0.f, 1.f);
        if (fade_left && tail > 0) {
            // Reverse a doorway crossing without a gain jump. A third room
            // is retried on subsequent listener updates once a slot is free.
            if (room == rooms[1 - target]) {
                target = 1 - target;
                fade_left = rate_hz / 2 - fade_left;
                decay_frames = int(rate_hz * (room.decay + .15f));
                tail = std::max(tail, decay_frames);
            }
            return;
        }
        target = 1 - target;
        rooms[target] = room;
        effect_f(context, effect, AL_REVERB_DECAY_TIME, room.decay);
        effect_f(context, effect, AL_REVERB_GAINHF, room.high_frequency);
        effect_f(context, effect, AL_REVERB_DIFFUSION, room.diffusion);
        slot_i(context, slots[target], AL_EFFECTSLOT_EFFECT, ALint(effect));
        fade_left = has_room && tail > 0 ? rate_hz / 2 : 0;
        if (!fade_left) {
            slot_f(context, slots[1 - target], AL_EFFECTSLOT_GAIN, 0);
            slot_f(context, slots[target], AL_EFFECTSLOT_GAIN, room.gain);
        }
        has_room = true;
        decay_frames = int(rate_hz * (room.decay + .15f));
    }

    float *Input(int slot, audio::Direction direction) noexcept override {
        if (failed || slot < 0 || slot >= audio::kVoices || !std::isfinite(direction.distance) ||
            !std::isfinite(direction.occlusion) || !std::isfinite(direction.x) ||
            !std::isfinite(direction.y) || !std::isfinite(direction.z))
            return nullptr;
        auto &channel = channels[slot];
        if (channel.direction != direction) {
            if (channel.direction.distance != direction.distance || channel.direction.occlusion != direction.occlusion)
                Filter(slot, direction);
            position(context, sources[slot], AL_POSITION, direction.x, direction.y, direction.z);
            channel.direction = direction;
        }
        channel.used = true;
        channel.mono.fill(0);
        tail = std::max({tail, 3 * kFrames, decay_frames});
        return channel.mono.data();
    }

    void Mix(float *stereo, int frames) noexcept override {
        if (failed || tail <= 0) return;
        if (fade_left) {
            fade_left = std::max(0, fade_left - frames);
            const float old = float(fade_left) / (rate_hz / 2);
            slot_f(context, slots[1 - target], AL_EFFECTSLOT_GAIN, rooms[1 - target].gain * old);
            slot_f(context, slots[target], AL_EFFECTSLOT_GAIN, rooms[target].gain * (1.f - old));
        }
        render(device, output.data(), frames);
        tail -= frames;
        failed = device_error(device) != ALC_NO_ERROR || error(context) != AL_NO_ERROR;
        for (auto &channel : channels) {
            if (channel.cursor != frames) failed = true;
            channel.cursor = 0;
            channel.used = false;
        }
        if (failed) {
            faults.fetch_add(1, std::memory_order_relaxed);
        } else {
            rendered_frames.fetch_add(frames, std::memory_order_relaxed);
            for (int i = 0; i < frames * 2; ++i) stereo[i] += output[i];
        }
    }
};

} // namespace

std::unique_ptr<audio::Spatializer> OpenSpatializer(int rate, bool headphones) {
    auto renderer = std::make_unique<Loopback>();
    if (!renderer->Start(rate, headphones)) return {};
    return renderer;
}

void ConfigureSpatialAudio(int mode) {
    if (mode == requested) return;
    auto &mixer = audio::DefaultMixer();
    auto renderer = mode ? OpenSpatializer(mixer.Rate(), mode == 2) : nullptr;
    requested = mode;
    active = renderer ? mode : 0;
    fault_baseline = faults.load(std::memory_order_relaxed);
    mixer.SetSpatializer(std::move(renderer));
    std::fprintf(stderr, "audio: spatial %s\n", active == 2 ? "OpenAL Soft headphones (HRTF)" :
                 active == 1 ? "OpenAL Soft speakers" : mode ? "unavailable, using stereo" : "off");
}

SpatialStats SpatialAudioStats() {
    const auto errors = faults.load(std::memory_order_relaxed);
    return {requested, errors == fault_baseline ? active : 0, rendered_frames.load(std::memory_order_relaxed), errors};
}
} // namespace game_audio
