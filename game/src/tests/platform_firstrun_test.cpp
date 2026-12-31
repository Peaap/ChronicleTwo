#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include "exitcodes.hpp"
#include "kazarov/data_version.hpp"
#include "platform/firstrun.hpp"
#include "platform/native_setup.hpp"
#include "platform/home_music.hpp"
#include "platform/config.hpp"
#include <thread>
#include <SDL3/SDL.h>
#include "platform/paths.hpp"

namespace fs = std::filesystem;

namespace {

class PlatformFirstRun : public testing::Test {
protected:
    void SetUp() override {
        base_ = fs::temp_directory_path() /
                ("firstrun_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(base_);
    }

    void TearDown() override {
        std::error_code error;
        fs::remove_all(base_, error);
    }

    [[nodiscard]] fs::path Root() const { return base_ / "data"; }

    fs::path base_;
};

} // namespace

TEST_F(PlatformFirstRun, TitleMusicDoesNotReplaceOrImportBrokenFiles) {
    fs::create_directory(Root());
    std::ofstream(Root()/"Flower Garden.wav") << "bad";
    std::ofstream(Root()/"other.wav") << "bad";
    auto result=dc2::home_music::Import(Root(),base_);
    EXPECT_EQ(result.failed,1);
    EXPECT_TRUE(fs::is_empty(base_/"soundtrack"/"home"));
    if (auto source=std::getenv("DC2_TEST_TITLE_MUSIC")) {
        auto first=dc2::home_music::Import(source,base_);
        EXPECT_EQ(first.added,3);
        EXPECT_EQ(first.failed,0);
        auto second=dc2::home_music::Import(source,base_);
        EXPECT_EQ(second.added,0);
        EXPECT_EQ(second.existing,3);
    }
}

TEST_F(PlatformFirstRun, MissingRootIsMissing) {
    EXPECT_TRUE(FirstRunDataMissing(base_ / "absent"));
}

TEST_F(PlatformFirstRun, NativeSetupRejectsBrokenArchiveAndMissingFiles) {
    fs::create_directory(Root());
    std::ofstream(base_ / "data.json") << R"({"schema_version":1,"data_version":)" << KAZAROV_DATA_VERSION << "}";
    EXPECT_FALSE(dc2::setup::Inspect(Root()));
    std::ofstream(base_ / "data.zip") << "interrupted";
    EXPECT_FALSE(dc2::setup::Inspect(Root()));
    EXPECT_FALSE(dc2::setup::Remember(base_, Root(), {}));
    EXPECT_FALSE(fs::exists(base_ / "game-data.json"));
}

TEST_F(PlatformFirstRun, GraphicsRecoveryPreservesInputAndAudio) {
    Config config;
    config.fullscreen = true;
    config.render_height = 4320;
    config.master_volume = .34f;
    config.stick_invert_x = true;
    const auto safe = dc2::setup::SafeDisplay(config);
    EXPECT_FALSE(safe.fullscreen);
    EXPECT_EQ(safe.window_width, 1280);
    EXPECT_EQ(safe.render_height, 0);
    EXPECT_EQ(config.master_volume, safe.master_volume);
    EXPECT_TRUE(safe.stick_invert_x);
}

TEST_F(PlatformFirstRun, NativeSetupWindowRetryAndExit) {
    const auto *archive = std::getenv("DC2_SETUP_TEST_DATA");
    if (!archive) GTEST_SKIP() << "Provide DC2_SETUP_TEST_DATA to exercise the hidden SDL setup window.";
    ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_VIDEO));
    auto *window = SDL_CreateWindow("Setup check", 960, 540, SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN);
    ASSERT_NE(window, nullptr) << SDL_GetError();
    const auto push = [](SDL_Event event) { EXPECT_TRUE(SDL_PushEvent(&event)); };
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.key = SDLK_ESCAPE;
    push(key);
    EXPECT_FALSE(dc2::setup::Run(window, Root(), base_, "No data"));
    SDL_Event mouse{};
    mouse.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    mouse.button.button = SDL_BUTTON_LEFT;
    mouse.button.x = 480;
    mouse.button.y = 346;
    push(mouse);
    push(key);
    const auto data = PathsFromUtf8(archive);
    EXPECT_TRUE(dc2::setup::Run(window, data, base_, "Retry"));
    SDL_FlushEvent(SDL_EVENT_KEY_DOWN);
    SDL_Event button{};
    button.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    button.gbutton.button = SDL_GAMEPAD_BUTTON_DPAD_DOWN;
    push(button);
    push(button);
    button.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
    push(button);
    push(key);
    EXPECT_TRUE(dc2::setup::Run(window, data, base_, "Retry"));
    SDL_FlushEvent(SDL_EVENT_KEY_DOWN);
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

TEST_F(PlatformFirstRun, NativeImportRetryAndReopen) {
    using namespace dc2::setup;
    const auto *disc = std::getenv("DC2_SETUP_TEST_ISO");
    if (!disc) GTEST_SKIP() << "Provide DC2_SETUP_TEST_ISO to test extraction.";
    const auto iso = PathsFromUtf8(disc);
    ASSERT_TRUE(fs::is_regular_file(iso));
    Import job;
    int peak = -1;
    std::uintmax_t bytes = 0;
    const auto wait = [&] {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::minutes(15);
        while (job.Running() && std::chrono::steady_clock::now() < deadline) {
            const int progress = job.Percent();
            if (progress > peak) {
                peak = progress;
                std::fprintf(stderr, "Import progress %d%%\n", peak);
            }
            bytes = std::max(bytes, job.BytesWritten());
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
        return job.Finish();
    };
    std::ofstream(base_ / "data.zip") << "broken";
    ASSERT_TRUE(job.Start(base_, base_ / "data.zip"));
    EXPECT_FALSE(wait());
    ASSERT_TRUE(job.Start(base_, iso));
    std::this_thread::sleep_for(std::chrono::milliseconds(350));
    job.Cancel();
    EXPECT_TRUE(fs::is_empty(base_ / "imports"));
    EXPECT_FALSE(Resolve(Root(), base_));
    ASSERT_TRUE(job.Start(base_, iso));
    const auto data = wait();
    ASSERT_TRUE(data) << data.error;
    EXPECT_GT(peak, 0);
    EXPECT_GT(bytes, 0U);
    ASSERT_TRUE(Remember(base_, Root(), data));
    EXPECT_TRUE(Resolve(Root(), base_));
    EXPECT_FALSE(Resolve(base_ / "unrelated" / "data", base_));
    EXPECT_EQ(fs::file_size(base_ / "data.zip"), 6U);
}

TEST_F(PlatformFirstRun, EmptyDirectoryIsMissing) {
    fs::create_directories(Root());
    EXPECT_TRUE(FirstRunDataMissing(Root()));
}

TEST_F(PlatformFirstRun, ManifestDirectoryIsMissing) {
    fs::create_directories(Root() / "manifest.json");
    EXPECT_TRUE(FirstRunDataMissing(Root()));
}

TEST_F(PlatformFirstRun, RegularFileRootIsMissing) {
    std::ofstream(Root(), std::ios::binary) << "not a directory";
    EXPECT_TRUE(FirstRunDataMissing(Root()));
}

TEST_F(PlatformFirstRun, NativeAssetDirectoryAndMarkerNeedNoManifest) {
    fs::create_directories(Root());
    std::ofstream(base_ / "data.json", std::ios::binary)
        << R"({"schema_version":1,"data_version":)" << KAZAROV_DATA_VERSION << "}";
    EXPECT_FALSE(FirstRunDataMissing(Root()));
}

TEST_F(PlatformFirstRun, MissingUnifiedDataDirectoryRequiresExtraction) {
    std::ofstream(base_ / "data.json", std::ios::binary)
        << R"({"schema_version":1,"data_version":)" << KAZAROV_DATA_VERSION << "}";
    EXPECT_TRUE(FirstRunDataMissing(Root()));
}

TEST_F(PlatformFirstRun, MissingOrOldRootMarkerRequiresExtraction) {
    fs::create_directories(Root());
    std::ofstream(Root() / "manifest.json", std::ios::binary) << R"({"schema_version":1,"files":{}})";
    std::ofstream(base_ / "data" / "manifest.json", std::ios::binary)
        << R"({"schema_version":1,"files":{}})";
    EXPECT_TRUE(FirstRunDataMissing(Root()));
    std::ofstream(base_ / "data.json", std::ios::binary)
        << R"({"schema_version":1,"data_version":)" << KAZAROV_DATA_VERSION + 1 << "}";
    EXPECT_TRUE(FirstRunDataMissing(Root()));
    std::ofstream(base_ / "data.json", std::ios::binary) << "not json";
    EXPECT_TRUE(FirstRunDataMissing(Root()));
}

TEST_F(PlatformFirstRun, MessageNamesRootAndExtractionCommand) {
    const std::string message = FirstRunDataMessage(Root());
    EXPECT_NE(message.find(PathsDisplay(Root())), std::string::npos) << message;
    EXPECT_NE(message.find("dc2data extract"), std::string::npos) << message;
    EXPECT_NE(message.find("DATA.HD4"), std::string::npos) << message;
}


TEST_F(PlatformFirstRun, MissingDataExitsWithNoDataAndNamesTheCommand) {
    EXPECT_EXIT(FirstRunRequireData(base_ / "absent", /*headless=*/true), testing::ExitedWithCode(kExitNoData),
                "dc2data extract");
}

TEST_F(PlatformFirstRun, PresentDataReturns) {
    fs::create_directories(Root());
    std::ofstream(Root() / "manifest.json", std::ios::binary) << R"({"schema_version":1,"files":{}})";
    std::ofstream(base_ / "data" / "manifest.json", std::ios::binary)
        << R"({"schema_version":1,"files":{}})";
    std::ofstream(base_ / "data.json", std::ios::binary)
        << R"({"schema_version":1,"data_version":)" << KAZAROV_DATA_VERSION << "}";
    FirstRunRequireData(Root(), /*headless=*/true);
}
