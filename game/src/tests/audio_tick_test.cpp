#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <thread>

#include "audio/mixer.hpp"
#include "audio/manager.hpp"
#include "audio/pcm.hpp"
#include "audio/sound_runtime.hpp"
#include "audio/stream.hpp"
#include "audio_init.hpp"
#include "controller_speaker.hpp"
#include "developer.hpp"
#include "ezbgm.hpp"
#include "platform/audio.hpp"
#include "platform/audio_device.hpp"
#include "platform/clock.hpp"
#include "platform/config.hpp"
#include "platform_fixture.hpp"

namespace {
class AudioTick : public testing::Test {
protected:
    void SetUp() override {
        audio_env_ = dc::test::SaveEnv("DC2_AUDIO");
        wav_env_ = dc::test::SaveEnv("DC2_AUDIO_WAV");
        dc::test::SetEnv("DC2_AUDIO", "off", 1);
        dc::test::SetEnv("DC2_AUDIO_WAV", "", 1);
        AudioShutdown();
        ClockSetUnbounded(true);
        ClockSetTickRate(60.0);
        ClockSetTickCallback(nullptr);
        ClockSetIdleHook(nullptr);
        ClockReset();
        auto track = std::make_shared<audio::PcmTrack>();
        track->rate = audio::DefaultMixer().Rate();
        track->samples.resize(static_cast<size_t>(track->rate) * 4);
        for (size_t i = 0; i < track->samples.size() / 2; ++i) {
            track->samples[i * 2] = static_cast<int16_t>(i % 16000);
            track->samples[i * 2 + 1] = -track->samples[i * 2];
        }
        channel().Open(track);
        channel().SetLoop(false);
        channel().Play();
    }

    void TearDown() override {
        AudioShutdown();
        channel().Close();
        if (!capture_.empty()) {
            std::error_code error;
            std::filesystem::remove(capture_, error);
        }
        dc::test::RestoreEnv(audio_env_);
        dc::test::RestoreEnv(wav_env_);
        ClockSetUnbounded(false);
        ClockSetTickRate(60.0);
    }

    static audio::StreamChannel &channel() { return EzBgmChannel(1); }

    dc::test::EnvSnapshot audio_env_;
    dc::test::EnvSnapshot wav_env_;
    std::filesystem::path capture_;
};
} // namespace

TEST_F(AudioTick, HeadlessVoiceSamplesAdvanceOnLogicTicksWithoutADevice) {
    ASSERT_TRUE(AudioInit(true));
    EXPECT_TRUE(AudioUsesTickClock());
    EXPECT_FALSE(AudioOutputRunning());
    EXPECT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0u);
    ClockPump();
    const int frame = audio::DefaultMixer().Rate() / 60;
    EXPECT_EQ(channel().Position(), frame);
    const auto expected = static_cast<uint32_t>(static_cast<uint16_t>(frame)) |
                          (static_cast<uint32_t>(static_cast<uint16_t>(-frame)) << 16);
    EXPECT_EQ(static_cast<uint32_t>(ezBgm(0x80E1, 0)), expected);
    EzBgmStep();
    EXPECT_EQ(channel().Position(), frame) << "the stream-only fallback must not advance it twice";
}

TEST_F(AudioTick, FractionalSamplesCarryBetweenTicks) {
    ClockSetTickRate(93.0);
    ASSERT_TRUE(AudioInit(true));
    for (int i = 0; i < 93; ++i) {
        ClockPump();
    }
    EXPECT_EQ(channel().Position(), audio::DefaultMixer().Rate());
}

TEST_F(AudioTick, ShutdownRemovesTheMixerPump) {
    ASSERT_TRUE(AudioInit(true));
    ClockPump();
    const auto position = channel().Position();
    AudioShutdown();
    ClockPump();
    EXPECT_FALSE(AudioUsesTickClock());
    EXPECT_EQ(channel().Position(), position);
}

TEST_F(AudioTick, TickRateChangesKeepTheFractionalSample) {
    ClockSetTickRate(93.0);
    ASSERT_TRUE(AudioInit(true));
    ClockPump();
    ClockSetTickRate(60.0);
    ClockPump();
    const auto rate = audio::DefaultMixer().Rate();
    EXPECT_EQ(channel().Position(), static_cast<int64_t>(static_cast<double>(rate) / 93.0 + rate / 60.0));
}

TEST_F(AudioTick, HeadlessWavCaptureKeepsOneMixerDriver) {
    capture_ = std::filesystem::temp_directory_path() /
               ("audio-tick-" + std::to_string(dc::test::ProcessId()) + ".wav");
    dc::test::SetEnv("DC2_AUDIO_WAV", capture_, 1);
    ASSERT_TRUE(AudioInit(true));
    EXPECT_TRUE(AudioOutputRunning());
    EXPECT_FALSE(AudioUsesTickClock());
    ClockPump();
    const auto frames = audio::DefaultMixer().Rate() / 60;
    EzBgmStep();
    EXPECT_EQ(channel().Position(), frames);
    AudioShutdown();
    EXPECT_EQ(std::filesystem::file_size(capture_), 44u + static_cast<uint64_t>(frames) * 4);
}

// The fake backend uses real SDL stream objects and manually clocks their callbacks.
// It never opens hardware. Timing, open/resume faults and disconnects are deterministic.
namespace {
struct ManualOutput {
    SDL_AudioStream        *stream{};
    SDL_AudioStreamCallback feed{};
    int                     stride{};
    int                     submitted{};
    bool                    reject{};
    float                   first_sample{};

    void Pull(int count) const {
        ASSERT_NE(feed, nullptr);
        feed(nullptr, stream, count * stride, count * stride);
    }
};

struct DriverState {
    ManualOutput main, pad;
    Uint64       now{};
    bool         open_ok = true;
    bool         resume_ok = true;
    bool         pause_ok = true;
};

DriverState fake;

SDL_AudioStream *SDLCALL OpenManual(SDL_AudioDeviceID id, const SDL_AudioSpec *spec, SDL_AudioStreamCallback feed, void *) {
    if (!fake.open_ok) {
        return nullptr;
    }
    auto &output = id == SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK ? fake.main : fake.pad;
    output = {SDL_CreateAudioStream(spec, spec), feed, int(spec->channels * sizeof(float))};
    return output.stream;
}

bool SDLCALL SubmitManual(SDL_AudioStream *stream, const void *data, int bytes) {
    auto &output = stream == fake.main.stream ? fake.main : fake.pad;
    if (output.reject) {
        return false;
    }
    output.submitted += bytes;
    if (bytes >= int(sizeof(float))) output.first_sample = *static_cast<const float *>(data);
    return true;
}

const audio::PlaybackDriver manual{
    OpenManual, [](SDL_AudioStream *) { return fake.resume_ok; },
    [](SDL_AudioStream *) { return fake.pause_ok; }, SubmitManual, [] { return fake.now; }};

class AudioDeviceTest : public AudioTick {
protected:
    std::optional<std::string> previous;

    void SetUp() override {
        AudioTick::SetUp();
        fake = {};
        if (const auto *name = SDL_GetHint(SDL_HINT_AUDIO_DRIVER)) {
            previous = name;
        }
        ASSERT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0u);
        ASSERT_TRUE(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
        dc::test::SetEnv("DC2_AUDIO", "on", 1);
    }

    void TearDown() override {
        AudioTick::TearDown();
        AudioSetSurround(false);
        EXPECT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0u);
        SDL_ResetHint(SDL_HINT_AUDIO_DRIVER);
        if (previous) {
            SDL_SetHint(SDL_HINT_AUDIO_DRIVER, previous->c_str());
        }
    }

    static void Pump() {
        ClockPump();
        EzBgmStep();
    }
};
} // namespace

TEST_F(AudioDeviceTest, FailedOpenAndResumeUseOneClockUntilRecovery) {
    const auto before = AudioOutputStats();
    fake.open_ok = false;
    EXPECT_FALSE(AudioInit(false, &manual));
    EXPECT_FALSE(AudioOutputRunning());
    EXPECT_TRUE(AudioUsesTickClock());
    EXPECT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0u);
    Pump();
    EXPECT_EQ(channel().Position(), 800);
    fake.open_ok = true;
    fake.resume_ok = false;
    fake.now = 3000;
    Pump();
    EXPECT_FALSE(AudioOutputRunning());
    EXPECT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0u);
    fake.resume_ok = true;
    fake.now = 5999;
    Pump();
    EXPECT_FALSE(AudioOutputRunning());
    fake.now = 6000;
    Pump();
    ASSERT_TRUE(AudioOutputRunning());
    EXPECT_FALSE(AudioUsesTickClock());
    EXPECT_EQ(channel().Position(), 3200);
    fake.main.Pull(800);
    Pump();
    EXPECT_EQ(channel().Position(), 4000);
    const auto stats = AudioOutputStats();
    EXPECT_EQ(stats.open_failures, before.open_failures + 1);
    EXPECT_EQ(stats.resume_failures, before.resume_failures + 1);
    EXPECT_EQ(stats.starts, before.starts + 1);
}

TEST_F(AudioDeviceTest, PausesFreezeVoiceAndFailedResumeRecoversWithoutCatchup) {
    ASSERT_TRUE(AudioInit(false, &manual));
    fake.main.Pull(800);
    AudioOutputPause(true);
    fake.now = 5000;
    for (int i = 0; i < 10; ++i) {
        Pump();
    }
    EXPECT_EQ(channel().Position(), 800);
    EXPECT_TRUE(AudioOutputPaused());
    fake.resume_ok = false;
    AudioOutputPause(false);
    EzBgmStep();
    EXPECT_EQ(channel().Position(), 800);
    Pump();
    ASSERT_TRUE(AudioUsesTickClock());
    auto start = channel().Position();
    Pump();
    EXPECT_EQ(channel().Position(), start + 800);
    fake.resume_ok = true;
    fake.now += 3000;
    Pump();
    ASSERT_TRUE(AudioOutputRunning());
    fake.pause_ok = false;
    AudioOutputPause(true);
    start = channel().Position();
    fake.now += 3000;
    Pump();
    EXPECT_EQ(channel().Position(), start);
    AudioOutputPause(false);
    Pump();
    ASSERT_TRUE(AudioOutputRunning());
}

TEST_F(AudioDeviceTest, SubmissionFailureAndMissingCallbacksRecoverAndRetainEndState) {
    const auto before = AudioOutputStats();
    ASSERT_TRUE(AudioInit(false, &manual));
    fake.main.reject = true;
    fake.main.Pull(2048);
    fake.main.Pull(2048);
    EXPECT_EQ(channel().Position(), 1024);
    Pump();
    ASSERT_TRUE(AudioUsesTickClock());
    fake.now += 3000;
    Pump();
    ASSERT_TRUE(AudioOutputRunning());
    fake.now += 1500;
    Pump();
    ASSERT_TRUE(AudioUsesTickClock());
    channel().Seek(95999);
    Pump();
    ASSERT_EQ(channel().State(), audio::StreamState::Ended);
    auto elapsed = channel().FramesSinceEnd();
    fake.now += 3000;
    Pump();
    ASSERT_TRUE(AudioOutputRunning());
    fake.main.Pull(800);
    Pump();
    EXPECT_EQ(channel().FramesSinceEnd(), elapsed + 1600);
    EXPECT_EQ(AudioOutputStats().submissions_failed, before.submissions_failed + 1);
    EXPECT_EQ(AudioOutputStats().stalls, before.stalls + 1);
}

TEST_F(AudioDeviceTest, DialogueMixFollowsControllerTransferExactlyOnce) {
    ASSERT_TRUE(AudioInit(false, &manual));
    ControllerSpeakerShutdown();
    ControllerSpeakerStartSession(&manual, [](int &channels) -> uint32_t { channels = 4; return 3; });
    auto line = std::make_shared<audio::PcmTrack>();
    line->samples.assign(8192, 8192);
    channel().Open(line);
    channel().SetVolume(1.f, 1.f);
    channel().Play();
    ASSERT_TRUE(ControllerSpeakerRoute(&channel()));
    auto mix = ConfigGet();
    mix.master_volume = .5f;
    mix.controller_volume = .5f;
    mix.dialogue_volume = .5f;
    game_audio::Apply(mix);
    fake.main.Pull(64);
    EXPECT_EQ(fake.main.first_sample, 0.f);
    fake.pad.Pull(64);
    EXPECT_FLOAT_EQ(fake.pad.first_sample, .03125f);
    mix.dialogue_volume = 0.f;
    game_audio::Apply(mix);
    fake.pad.Pull(64);
    EXPECT_EQ(fake.pad.first_sample, 0.f);
    EXPECT_EQ(channel().Position(), 128);
    ControllerSpeakerRelease(&channel());
    mix.dialogue_volume = .5f;
    game_audio::Apply(mix);
    fake.pad.Pull(64);
    EXPECT_EQ(fake.pad.first_sample, 0.f);
    fake.main.Pull(64);
    EXPECT_FLOAT_EQ(fake.main.first_sample, .0625f);
    EXPECT_EQ(channel().Position(), 192);
    game_audio::EndSession();
    EXPECT_FALSE(channel().IsOpen());
    SoundApplySettings();
}

TEST_F(AudioDeviceTest, ControllerLossReturnsVoiceOnceAndReopensWithFreshRoutes) {
    ASSERT_TRUE(AudioInit(false, &manual));
    ControllerSpeakerShutdown();
    ControllerSpeakerStartSession(&manual, [](int &channels) -> uint32_t { channels = 4; return 3; });
    for (int i = 0; i < 8; ++i) {
        const auto start = channel().Position();
        ASSERT_TRUE(ControllerSpeakerRoute(&channel()));
        ASSERT_TRUE(ControllerHapticsChannels());
        fake.main.Pull(800);
        EXPECT_EQ(channel().Position(), start);
        fake.pad.Pull(800);
        EXPECT_EQ(channel().Position(), start + 800);
        EXPECT_EQ(fake.pad.submitted, 800 * 4 * sizeof(float));
        if (i % 2 == 0) {
            fake.pad.reject = true;
            fake.pad.Pull(800);
        } else {
            SDL_Event event{};
            event.type = SDL_EVENT_AUDIO_DEVICE_REMOVED;
            event.adevice.which = 3;
            event.adevice.recording = true;
            AudioDeviceEvent(event);
            EXPECT_TRUE(ControllerSpeakerOpen());
            event.adevice.recording = false;
            AudioDeviceEvent(event);
        }
        Pump();
        EXPECT_FALSE(ControllerSpeakerOpen());
        ControllerSpeakerRelease(&channel());
        fake.main.Pull(800);
        EXPECT_EQ(channel().Position(), start + (i % 2 == 0 ? 2400 : 1600));
        fake.now += 3000;
    }
    ASSERT_TRUE(ControllerSpeakerRoute(&channel()));
    ControllerSpeakerShutdown();
    const auto start = channel().Position();
    fake.main.Pull(800);
    EXPECT_EQ(channel().Position(), start + 800);
}

TEST_F(AudioDeviceTest, ProfilingUsesRequestedFrameBudgetAndRollingPercentiles) {
    audio::OutputMetrics stats;
    stats.Record(48, 48000, 1000001);
    for (int i = 1; i <= 512; ++i) {
        stats.Record(96, 48000, i);
    }
    auto s = stats.Snapshot();
    EXPECT_EQ(s.late, 1u);
    EXPECT_EQ(s.max_ns, 1000001u);
    EXPECT_EQ(s.p50_ns, 256u);
    EXPECT_EQ(s.p95_ns, 487u);
    EXPECT_EQ(s.p99_ns, 507u);
    auto before = AudioOutputStats();
    ASSERT_TRUE(AudioInit(false, &manual));
    AudioSetSurround(true);
    fake.main.stride = sizeof(float) * 6;
    fake.main.Pull(2049);
    EXPECT_EQ(fake.main.submitted, 2049 * 6 * sizeof(float));
    EXPECT_EQ(AudioOutputStats().frames, before.frames + 2049);
    EXPECT_EQ(AudioOutputStats().callbacks, before.callbacks + 1);
    EXPECT_EQ(dc2::dev::AudioStats().size(), 9u);
}

TEST_F(AudioDeviceTest, BusyLiveLockIsCountedWithoutWaitingForOwner) {
    audio::OutputMetrics stats;
    std::mutex           busy;
    std::unique_lock     owner(busy);
    std::thread          callback([&] {
        audio::CallbackTimer timer(stats, 800, 48000);
        auto                 lock = audio::RenderLock(busy);
        EXPECT_FALSE(lock);
    });
    callback.join();
    EXPECT_EQ(stats.Snapshot().lock_misses, 1u);
    owner.unlock();
    EXPECT_TRUE(audio::RenderLock(busy));
}

TEST_F(AudioDeviceTest, SdlDummyThreadSurvivesSettingsChangesAndRestarts) {
    for (int cycle = 0; cycle < 3; ++cycle) {
        const auto before = AudioOutputStats();
        ASSERT_TRUE(AudioInit()) << SDL_GetError();
        ASSERT_STREQ(SDL_GetCurrentAudioDriver(), "dummy");
        ControllerSpeakerShutdown();
        ControllerSpeakerStartSession(nullptr, [](int &channels) -> uint32_t {
            channels = 4;
            return SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;
        });
        ASSERT_TRUE(ControllerSpeakerRoute(&channel()));
        const auto pad = ControllerSpeakerStats();
        auto       settings = ConfigGet();
        for (int i = 0; i < 80; ++i) {
            AudioSetSurround(i % 4 < 2);
            settings.controller_volume = float(i % 10) / 10.0f;
            settings.dialogue_volume = 1.0f - settings.controller_volume;
            settings.effects_volume = settings.controller_volume;
            settings.haptics_strength = 1.0f - settings.controller_volume;
            settings.dualsense_haptics = i % 2 ? ConfigHaptics::Full : ConfigHaptics::Off;
            game_audio::Apply(settings);
            if (i % 10 == 0) {
                ControllerSpeakerRelease(&channel());
            }
            if (i % 10 == 5) {
                ASSERT_TRUE(ControllerSpeakerRoute(&channel()));
            }
            Pump();
            SDL_Delay(2);
        }
        EXPECT_GT(AudioOutputStats().callbacks, before.callbacks);
        EXPECT_GT(ControllerSpeakerStats().callbacks, pad.callbacks);
        EXPECT_EQ(AudioOutputStats().submissions_failed, before.submissions_failed);
        EXPECT_EQ(ControllerSpeakerStats().submissions_failed, pad.submissions_failed);
        SoundApplySettings();
        AudioShutdown();
        EXPECT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0u);
    }
    for (const auto &line : dc2::dev::AudioStats()) std::fprintf(stderr, "%s\n", line.c_str());
}
