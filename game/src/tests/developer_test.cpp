#include <gtest/gtest.h>
#include "developer.hpp"
#include "platform/profile_document.hpp"
#include "platform/session_events.hpp"
#include "test_hooks.hpp"
#include <SDL3/SDL.h>
#include <chrono>
#include "dungeon_lab_record.hpp"

TEST(DeveloperMode, StepConsumesOneTickAndStopEscapesPause) {
    dc2::dev::PlaybackControls buttons;
    EXPECT_FALSE(buttons.Wait());
    buttons.Toggle();
    EXPECT_TRUE(buttons.Wait());
    buttons.step = true;
    EXPECT_FALSE(buttons.Wait());
    EXPECT_TRUE(buttons.Wait());
    buttons.Toggle();
    EXPECT_FALSE(buttons.Wait());
    buttons.Toggle();
    buttons.stop = true;
    EXPECT_FALSE(buttons.Wait());
}

TEST(DeveloperMode, EventRingIsBoundedAndSeparatesActors) {
    using namespace dc2::dev;
    using enum dc2::events::Kind;
    ClearTrace();
    trace = true;
    for (int i=0; i<600; ++i) Observe({.kind=ItemAcquired, .item=i});
    Observe({.kind=ActorSpawned, .slot=2});
    trace = false;
    Observe({.kind=Death});
    EXPECT_EQ(Events(true).size(),1u);
    const auto rows=Events(false);
    ClearTrace();
    EXPECT_EQ(rows.size(),511u);
    ASSERT_FALSE(rows.empty());
    EXPECT_NE(rows.front().find("#599"),std::string::npos);
    EXPECT_NE(rows.back().find("#89"),std::string::npos);
    EXPECT_TRUE(Events(true).empty());
}

TEST(DeveloperMode, TimingWindowAndReset) {
    using namespace dc2::dev;
    profile_ticks = true;
    for (int i=0; i<1900; ++i) {
        StartFrame();
        EndFrame();
    }
    EXPECT_EQ(Stats().front(),"1800 gameplay ticks");
    ResetTiming();
    profile_ticks = false;
    EXPECT_EQ(Stats().front(),"0 gameplay ticks");
}

TEST(DeveloperMode, AudioProfileIsIncludedInReport) {
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("ct_audio_report_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    ASSERT_TRUE(fs::create_directory(root));
    struct Restore {
        fs::path original, root;
        ~Restore() {
            PathsSetSaveRoot(original);
            std::error_code ec;
            fs::remove_all(root, ec);
        }
    } restore{PathsSaveRoot(), root};
    fs::create_directory(root / "saves");
    PathsSetSaveRoot(root / "saves");
    dc2::dev::Export();
    const auto reports = root / "Developer" / "Reports";
    ASSERT_TRUE(fs::is_directory(reports));
    const auto files = fs::directory_iterator(reports);
    ASSERT_NE(files, fs::directory_iterator{});
    const auto report = dc2::profile::ReadObject(files->path());
    ASSERT_TRUE(report);
    const auto &section = report->at("audio");
    EXPECT_TRUE(section.at("main").at("p99_ns").is_number());
    EXPECT_TRUE(section.at("controller").at("removals").is_number());
    EXPECT_EQ(section.at("voice_steals_by_core").size(), 2u);
    EXPECT_TRUE(section.at("spatial").at("active").is_number());
    EXPECT_TRUE(section.at("spatial").at("frames").is_number());
    EXPECT_TRUE(section.at("spatial").at("faults").is_number());
    EXPECT_EQ(section.at("synth").size(), 6u);
    EXPECT_TRUE(section.at("synth").at("ambience").at("active_main").is_number());
    EXPECT_TRUE(section.at("synth").at("menu").at("dropped").is_number());
    EXPECT_TRUE(section.at("synth").at("music").at("stolen").is_number());
}

TEST(DeveloperMode, LabKeysAndSaveRootAreScopedToPlayback) {
    namespace fs=std::filesystem;
    namespace tape=dungeon_lab::tape;
    using namespace dc2;
    const auto temp=fs::temp_directory_path()/("ct_transport_"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto saved=PathsSaveRoot();
    auto previous=session::active;
    const auto prior_seed=GameSeed();
    const bool prior_invincible=GameInvincible();
    ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_EVENTS));
    fs::create_directories(temp/"saves");
    PathsSetSaveRoot(temp/"saves");
    std::ofstream(temp/"actions.dcl") << "D 1 1234 0\n";
    std::ofstream(temp/"session.json") << R"({"floor":1,"seed":1234,"invincible":true})";
    dev::enabled=true;
    session::active={.home=true};
    dev::Request({.replay=temp/"actions.dcl"});
    session::active={.home=true};
    INIT_LOOP_ARG arg{};
    dev::Begin(arg);
    tape::Begin(0);
    EXPECT_TRUE(tape::playing);
    EXPECT_TRUE(GameInvincible());
    EXPECT_NE(PathsSaveRoot(),temp/"saves");
    const auto press=[](SDL_Scancode key) {
        SDL_Event e{};
        e.key.type=SDL_EVENT_KEY_DOWN;
        e.key.scancode=key;
        EXPECT_TRUE(SDL_PushEvent(&e));
    };
    press(SDL_SCANCODE_F6);
    press(SDL_SCANCODE_F7);
    session::PollWindowEvents();
    // Queue stop beforehand to bound the wait even on a broken step.
    press(SDL_SCANCODE_F8);
    dev::Poll();
    EXPECT_FALSE(session::active.stopping);
    session::PollWindowEvents();
    dev::Poll();
    EXPECT_TRUE(session::active.ReturningHome());
    dev::Finish();
    EXPECT_EQ(PathsSaveRoot(),temp/"saves");
    EXPECT_EQ(prior_seed,GameSeed());
    EXPECT_EQ(prior_invincible,GameInvincible());
    EXPECT_FALSE(tape::playing || tape::managed);
    session::active=previous;
    dev::enabled=dev::returning=false;
    dev::result.clear();
    PathsSetSaveRoot(saved);
    SDL_QuitSubSystem(SDL_INIT_EVENTS);
    fs::remove_all(temp);
}

TEST(DeveloperMode, ResetClearsTerminalReplayState) {
    namespace tape=dungeon_lab::tape;
    tape::tick=85;
    tape::fields=57;
    tape::finished=tape::failed=tape::managed=true;
    tape::Reset();
    EXPECT_FALSE(tape::managed || tape::finished || tape::failed);
    EXPECT_EQ(tape::tick,0u);
    EXPECT_EQ(tape::fields,0u);
}
