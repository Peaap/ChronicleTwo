#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#include "audio/mixer.hpp"
#include "controller_speaker.hpp"
#include "audio/pcm.hpp"
#include "audio/sound_runtime.hpp"
#include "audio/soundtrack.hpp"
#include "audio_bank_fixture.hpp"
#include "mainloop.hpp"
#include "platform/game_loop_state.hpp"
#include "platform/session.hpp"
#include "platform/config.hpp"
#include "platform/paths.hpp"
#include "platform_fixture.hpp"
#include "sound.hpp"

namespace {
namespace fs = std::filesystem;
namespace fx = dc::test;

TEST(MenuAudio, SystemBankKeepsMainOutputWithController) {
    EXPECT_TRUE(MainEffectOutput(true, true));
    EXPECT_TRUE(MainEffectOutput(false, true));
    EXPECT_TRUE(MainEffectOutput(false, false));
    EXPECT_FALSE(MainEffectOutput(true, false));
}

class PcOptionsAudio : public testing::Test {
protected:
    fs::path root;

    void SetUp() override {
        root = fs::temp_directory_path() / ("dc2_pc_options_audio_" + std::to_string(fx::ProcessId()));
        fs::remove_all(root);
        fs::create_directories(root / "save");
        PathsSetSaveRoot(root / "save");
        ConfigLoad();
        audio::SoundtrackReload();
    }

    void TearDown() override {
        ConfigChange(Config{});
        SoundApplySettings();
        audio::SoundtrackReload();
        fs::remove_all(root);
    }

    void WriteRecording(int rate = 48000, int frames = 2048, int sample = 8192) {
        fs::create_directories(root / "soundtrack");
        std::ofstream out(root / "soundtrack/test.wav", std::ios::binary);
        const auto    u32 = [&](std::uint32_t value) { out.write(reinterpret_cast<const char *>(&value), 4); };
        const auto    u16 = [&](std::uint16_t value) { out.write(reinterpret_cast<const char *>(&value), 2); };
        out.write("RIFF", 4);
        u32(36 + frames * 2);
        out.write("WAVEfmt ", 8);
        u32(16);
        u16(1);
        u16(1);
        u32(rate);
        u32(rate * 2);
        u16(2);
        u16(16);
        out.write("data", 4);
        u32(frames * 2);
        for (int n = 0; n < frames; ++n) {
            u16(sample);
        }
        out.close();
        std::ofstream(root / "soundtrack/soundtrack.json")
            << R"({"version":1,"overrides":{"test.sq":{"file":"test.wav","loop":true}}})";
    }
};
} // namespace

TEST_F(PcOptionsAudio, HomeRecordingLoopsOnlyInNativeTitleAndStopsWithItsPort) {
    struct Restore {
        int loop = PortLoopNo;
        bool home = dc2::session::active.home;
        std::string recording = std::exchange(dc2::session::active.home_recording, {});
        ~Restore() {
            PortLoopNo = loop;
            dc2::session::active.home = home;
            dc2::session::active.home_recording = std::move(recording);
            CSnd.Exit();
        }
    } restore;
    WriteRecording();
    fs::rename(root / "soundtrack/test.wav", root / "soundtrack/home.wav");
    CSnd.Exit();
    CSnd.Init(4, 0, 40, 0);
    auto &mixer = audio::DefaultMixer();
    const auto sq = fx::MakeSq(60, 100, 960);
    ASSERT_EQ(SoundLoadSequenceJson(1, std::string_view(reinterpret_cast<const char *>(sq.data()), sq.size()),
                                    "snd2/env/sr_600.sound/sequences/sr_600_000.json"), 0);
    // With no bank, the sequence is silent. Only the local recording can produce audio.
    PortLoopNo = LOOP_TITLE;
    dc2::session::active.home = true;
    CSnd.SQ_Play(1, 0, 256);
    for (int i = 0; i < 1000 && fx::Rms(fx::RenderFrames(mixer, 128)) < .1; ++i) {
        CSnd.Step();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_GT(fx::Rms(fx::RenderFrames(mixer, 8192)), .1);
    EXPECT_GT(fx::Rms(fx::RenderFrames(mixer, 128)), .1);
    auto &selection = dc2::session::active.home_recording;
    ASSERT_EQ(PathsFromUtf8(selection).filename(), "home.wav");
    fs::create_directories(root / "soundtrack/home");
    fs::copy_file(root / "soundtrack/home.wav", root / "soundtrack/home/Another Song.WAV");
    std::ofstream(root / "soundtrack/home/ignore.txt") << "ignore";
    CSnd.SQ_Play(1, 0, 256);
    EXPECT_EQ(PathsFromUtf8(selection).filename(), "home.wav");
    // A new visit discovers the current pool even when the original override is gone.
    fs::remove(root / "soundtrack/home.wav");
    selection.clear();
    CSnd.SQ_Play(1, 0, 256);
    EXPECT_EQ(PathsFromUtf8(selection).filename(), "Another Song.WAV");
    for (int i = 0; i < 1000 && fx::Rms(fx::RenderFrames(mixer, 128)) < .1; ++i) {
        CSnd.Step();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_GT(fx::Rms(fx::RenderFrames(mixer, 8192)), .1);
    CSnd.Stop(1);
    EXPECT_EQ(fx::Rms(fx::RenderFrames(mixer, 128)), 0);
    PortLoopNo = LOOP_EDIT;
    CSnd.SQ_Play(1, 0, 256);
    EXPECT_EQ(fx::Rms(fx::RenderFrames(mixer, 128)), 0);
    PortLoopNo = LOOP_TITLE;
    dc2::session::active.home = false;
    CSnd.SQ_Play(1, 0, 256);
    EXPECT_EQ(fx::Rms(fx::RenderFrames(mixer, 128)), 0);
}

TEST_F(PcOptionsAudio, HomePlaylistAdvancesOutsideCaveAndRestoresAmbienceOnReturn) {
    struct Restore {
        int loop = PortLoopNo;
        dc2::session::Control session = dc2::session::active;
        ~Restore() {
            CSnd.Exit();
            PortLoopNo = loop;
            dc2::session::active = std::move(session);
        }
    } restore;
    WriteRecording();
    const auto folder = root / "soundtrack/home";
    fs::create_directories(folder);
    for (const char *name : {"Band - A.wav", "Band - B.wav", "Band - C.wav"})
        fs::copy_file(root / "soundtrack/test.wav", folder / name);
    std::ofstream(folder / "Band - Broken.wav") << "invalid";
    CSnd.Exit();
    // Measure the two dry signals without a lingering reverb tail.
    CSnd.Init(0, 0, 0, 0);
    PortLoopNo = LOOP_TITLE;
    auto &session = dc2::session::active;
    session.home = true;
    session.home_recording = PathsDisplay(folder / "Band - B.wav");
    auto &mixer = audio::DefaultMixer();
    SoundBindBank(1, fx::CreateBankFixture({}));
    const auto sq = fx::MakeSq(60, 100, 960);
    ASSERT_EQ(SoundLoadSequenceJson(1, std::string_view(reinterpret_cast<const char *>(sq.data()), sq.size()),
                                    "snd2/env/sr_600.sound/sequences/sr_600_000.json"), 0);
    CSnd.SQ_Play(1, 0, 256);
    for (const char *song : {"B", "C", "A", "B"}) {
        const bool cave = std::string_view(song) == "B";
        SoundSetHomeCaveGain(cave ? 1.f : 0.f);
        CSnd.SetVol(1, 256);
        for (int i = 0; i < 1000 && (session.home_track.expired() || session.home_song != song); ++i) {
            CSnd.Step();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_EQ(session.home_song, song);
        EXPECT_EQ(session.home_artist, "Band");
        // Check the port immediately, then allow the synth's gain glide
        // to settle before measuring the constant 2048-frame fixture WAV.
        EXPECT_EQ(mixer.Volume(1), cave ? int(256 * .55f) : 0);
        fx::RenderFrames(mixer, 1650);
        const auto samples = fx::RenderFrames(mixer, 256);
        EXPECT_GT(fx::Rms(samples), .1);
        const auto variation = *std::max_element(samples.begin(), samples.end()) - *std::min_element(samples.begin(), samples.end());
        if (cave) EXPECT_GT(variation, .01f);
        else EXPECT_LT(variation, .001f);
        fx::RenderFrames(mixer, 512);
    }
    CSnd.SetVol(1, 0);
    CSnd.Step();
    // Synth voices glide to zero to prevent clicks. Let the ramp finish.
    fx::RenderFrames(mixer, mixer.Rate() / 16);
    EXPECT_LT(fx::Rms(fx::RenderFrames(mixer, 128)), .0001);
    CSnd.Stop(1);
    CSnd.Step();
    EXPECT_TRUE(session.home_track.expired());

    // A player without local songs still gets the cave only on its own map.
    fs::remove_all(folder);
    CSnd.SQ_Play(1, 0, 256);
    EXPECT_GT(fx::Rms(fx::RenderFrames(mixer, 2048)), .01);
    SoundSetHomeCaveGain(0);
    fx::RenderFrames(mixer, mixer.Rate() / 16);
    EXPECT_LT(fx::Rms(fx::RenderFrames(mixer, 256)), .0001);
    SoundSetHomeCaveGain(1);
    EXPECT_GT(fx::Rms(fx::RenderFrames(mixer, 2048)), .01);
}

TEST_F(PcOptionsAudio, HomeCrossfadesTenSecondsAndKeepsTheIncomingPlayhead) {
    struct Restore {
        int loop = PortLoopNo;
        dc2::session::Control session = dc2::session::active;
        ~Restore() {
            CSnd.Exit();
            PortLoopNo = loop;
            dc2::session::active = std::move(session);
        }
    } restore;
    const auto folder = root / "soundtrack/home";
    fs::create_directories(folder);
    // Equal and opposite signals cancel only at the midpoint. Different
    // source rates make sure the handoff uses audio time, not tick count.
    WriteRecording(12000, 32 * 12000, 8192);
    fs::rename(root / "soundtrack/test.wav", folder / "A.wav");
    WriteRecording(24000, 32 * 24000, -8192);
    fs::rename(root / "soundtrack/test.wav", folder / "B.wav");
    CSnd.Exit();
    CSnd.Init(0, 0, 0, 0);
    PortLoopNo = LOOP_TITLE;
    auto &session = dc2::session::active;
    session.home = true;
    session.home_recording = PathsDisplay(folder / "A.wav");
    auto &mixer = audio::DefaultMixer();
    const auto sq = fx::MakeSq(60, 100, 960);
    ASSERT_EQ(SoundLoadSequenceJson(1, std::string_view(reinterpret_cast<const char *>(sq.data()), sq.size()),
                                    "snd2/env/sr_600.sound/sequences/sr_600_000.json"), 0);
    CSnd.SQ_Play(1, 0, 256);
    for (int i = 0; i < 1000 && session.home_track.expired(); ++i) {
        CSnd.Step();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_EQ(session.home_song, "A");
    float initial = 0;
    for (int second = 0; second <= 49; ++second) {
        CSnd.Step();
        const auto signal = fx::RenderFrames(mixer, mixer.Rate());
        if (!second) {
            initial = signal.front();
            ASSERT_GT(initial, .1f);
        }
        if (second == 22) EXPECT_NEAR(signal.front(), initial, .001f);
        if (second == 24) EXPECT_NEAR(signal.front(), initial * .64204f, .001f);
        if (second == 26) EXPECT_EQ(session.home_song, "A");
        if (second == 27 || second == 49) {
            EXPECT_NEAR(signal.front(), 0.f, .001f);
            EXPECT_EQ(session.home_song, second == 27 ? "B" : "A");
        }
        if (second == 32) EXPECT_NEAR(signal.front(), -initial, .001f);
    }
    CSnd.Stop(1);
    EXPECT_EQ(fx::Rms(fx::RenderFrames(mixer, 256)), 0);
}

TEST_F(PcOptionsAudio, MasterGainAppliesAtSoundInitAndLiveWithoutChangingRetailVolume) {
    Config config = ConfigGet();
    config.master_volume = .5f;
    ASSERT_TRUE(ConfigChange(config));
    CSnd.Init(4, 0, 40, 0);
    auto track = std::make_shared<audio::PcmTrack>();
    track->rate = 48000;
    track->samples.assign(4096, 8192);
    auto &mixer = audio::DefaultMixer();
    mixer.SetStream(0, track);
    mixer.SetVolume(0, 256);
    mixer.Rewind(0, 0);
    mixer.Play(0);
    const auto before = fx::RenderFrames(mixer, 128);
    ASSERT_GT(fx::Rms(before), .01);
    config.master_volume = .125f;
    ASSERT_TRUE(ConfigChange(config));
    SoundApplySettings();
    const auto after = fx::RenderFrames(mixer, 128);
    EXPECT_NEAR(fx::Rms(after) / fx::Rms(before), .25, .001);
    EXPECT_EQ(mixer.Volume(0), 256);
    config.master_volume = 0;
    ConfigChange(config);
    SoundApplySettings();
    EXPECT_EQ(fx::Rms(fx::RenderFrames(mixer, 128)), 0);
}

TEST_F(PcOptionsAudio, SoundtrackUsesTheLoadedSequenceNameOnTheNextPlay) {
    WriteRecording();
    CSnd.Init(4, 0, 40, 0);
    const auto sq = fx::MakeSq(60, 100, 960);
    ASSERT_EQ(SoundLoadSequenceJson(0, std::string_view(reinterpret_cast<const char *>(sq.data()), sq.size()), "test.sq"), 0);
    // No bank: the PS2 song is silent, while the custom recording needs no bank.
    CSnd.SQ_Play(0, 0, 256);
    EXPECT_EQ(fx::Rms(fx::RenderFrames(audio::DefaultMixer(), 128)), 0);
    Config config = ConfigGet();
    config.soundtrack = true;
    ConfigChange(config);
    audio::SoundtrackReload();
    CSnd.SQ_Play(0, 0, 256);
    const auto request = audio::SoundtrackRequestFor("test.sq");
    ASSERT_NE(request, nullptr);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (!request->ready.load() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(request->ready.load());
    EXPECT_GT(fx::Rms(fx::RenderFrames(audio::DefaultMixer(), 128)), .1);
    config.soundtrack = false;
    ConfigChange(config);
    CSnd.SQ_Play(0, 0, 256);
    EXPECT_EQ(fx::Rms(fx::RenderFrames(audio::DefaultMixer(), 128)), 0);
}

TEST_F(PcOptionsAudio, MissingCustomTrackFallsBackToThePs2Sequence) {
    WriteRecording();
    Config config = ConfigGet();
    config.soundtrack = true;
    ConfigChange(config);
    CSnd.Init(4, 0, 40, 0);
    SoundBindBank(0, fx::CreateBankFixture({}));
    const auto sq = fx::MakeSq(60, 100, 960);
    ASSERT_EQ(SoundLoadSequenceJson(0, std::string_view(reinterpret_cast<const char *>(sq.data()), sq.size()), "missing.sq"), 0);
    CSnd.SQ_Play(0, 0, 256);
    EXPECT_GT(fx::Rms(fx::RenderFrames(audio::DefaultMixer(), 4800)), .01);
}
