#include "dungeon_lab_record.hpp"
#include "platform/native_60.hpp"
#include "platform/gameplay_balance.hpp"
#include "platform/player_profile.hpp"
#include "platform/discord_presence.hpp"
#include "platform/gameplay_stats.hpp"
#include "platform/texture_report.hpp"
#include "platform/replay_timing.hpp"
#include <SDL3/SDL_platform.h>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "assets/data_registry.hpp"
#include "audio/soundtrack.hpp"
#include "audio_init.hpp"
#include "crash/crash.hpp"
#include "dataread.hpp"
#include "desktop_ui.hpp"
#ifdef KZ_PORT_RASTER_ONLY
#include "ui/menu_backdrop.hpp"
#endif
#include "exitcodes.hpp"
#include "gfx/gfx.hpp"
#include "identity.hpp"
#include "input/gamepad_state.hpp"
#include "kazarov/data_version.hpp"
#include "log/log.hpp"
#include "mainloop.hpp"
#include "platform/session_events.hpp"
#include "platform/clock.hpp"
#include "platform/config.hpp"
#include "platform/native_setup.hpp"
#include "platform/native_updates.hpp"
#include "platform/display.hpp"
#include "platform/firstrun.hpp"
#include "platform/frame_timing.hpp"
#include "platform/game_loop_state.hpp"
#include "platform/input.hpp"
#include "platform/input_script.hpp"
#include "platform/input_startup.hpp"
#include "render/renderer.hpp"
#include "audio/sound_runtime.hpp"
#include "platform/paths.hpp"
#include "platform/settings.hpp"
#include "platform/window.hpp"
#include "present.hpp"
#include "profile.hpp"
#include "memory/scene_memory.hpp"
#include "sce/threads.hpp"
#include "test_hooks.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define RECT WindowsRect
#include <windows.h>
#undef RECT
#include "platform/ai_playtest.hpp"

namespace {

constexpr float kLogicalWidth = 512.0f;
constexpr float kLogicalHeight = 480.0f;

struct Options {
    const char           *jump = nullptr;
    const char           *give = nullptr;
    const char           *log_level = nullptr;
    bool                  fast_load = false;
    int                   perf_seconds = 0;
    bool                  perf_ack_halloween_preamble = false; /**< Enables one pre-measurement tutorial acknowledgement. */
    bool                  skip_events = false;
    bool                  invincible = false;
    const char           *seed = nullptr;
    bool                  playtest = false;
    bool                  vision = false;
    double                timescale = 0;
    std::string_view      worker;
    bool                  headless = false;
    bool                  offscreen = false;
    int                   frames = 0;
    int                   window_width = 0;
    int                   window_height = 0;
    int                   display_per_tick = 0;
    bool                  show_fps = false;
    bool                  log_fps = false;
    int                   screenshot_display = 0;
    bool                  screenshot_fps = false;
    std::filesystem::path screenshot;
    std::filesystem::path input;
    bool                  input_fields = false;
    const char           *crash_test = nullptr; // hidden: --crash-test MODE[:early] (DC2_CRASH_TEST)
};

Options g_options;

[[noreturn]] void Usage(const char *program) {
    CT_LOG_ERROR(Main,
                 "usage: {} [--data DIR] [--run-dir DIR] [--save DIR] [--window WxH] [--headless] [--offscreen] [--no-present]\n          [--ai-playtest [--timescale=1..16] [--vision-pad]]\n          [--frames N] [--screenshot PATH] [--input SCRIPT] [--display-per-tick N]\n          [--show-fps] [--log-fps] [--screenshot-display N] [--screenshot-fps]\n          [--log-level SPEC]\n  --jump MODE[:ARG]  start in town:<map>, georama:<0-4>, dungeon:<n>[:<floor>], event:<id>, title, opening, menu (DC2_JUMP)\n  --fast-load        shorten loading-screen holds (DC2_FAST_LOAD=1)\n  --give ITEM,...    give missing items and weapons on arrival (DC2_GIVE)\n  --skip-events      enter a jumped dungeon floor directly; skip skippable dungeon scenes (DC2_SKIP_EVENTS=1)\n  --invincible       the dungeon character takes no hits (DC2_INVINCIBLE=1)\n  --seed N           reseed the random generator with N as each dungeon floor is built (DC2_SEED)\n  --perf-seconds N   once the scene has control and a second has passed, log N one-second windows of presented\n                     frames and tick times, then exit (DC2_PERF_ZONES=1 adds per-zone times)\n  --perf-ack-halloween-preamble  test-only: acknowledge the first fully shown Halloween tutorial before measurement\n  --run-dir DIR      game root containing data.zip and saves/\n                     (default: the per-user chronicletwo app data directory)\n  --data DIR         override the extracted data/ subdirectory (DC2_DATA)\n  --save DIR         override the saves/ subdirectory (DC2_SAVE)\n  --headless         render offscreen (SDL offscreen driver, VK_EXT_headless_surface)\n  --offscreen        --headless without a Vulkan surface: render to an image only\n  --frames N         exit after frame N of the game's main loop (N a positive integer)\n  --screenshot PATH  with --frames: write the last frame to PATH as a PNG on exit\n  --screenshot-display N  with --screenshot: also write N interpolated display frames of that frame\n                     beside PATH, as PATH-display-K.png for K = 0..N-1\n  --screenshot-fps   with --screenshot: draw the FPS counter into the written image\n  --input SCRIPT     drive the pads from an input script; live input is ignored\n  --window WxH       window size in pixels (default: config.json, then the monitor's)\n  --display-per-tick N  headless: also render N interpolated display frames per tick (discarded)\n  --show-fps         draw the FPS counter on presented frames, headless too\n  --log-fps          print the FPS counter's text on stderr every second\n  --log-level SPEC   trace, debug, info, warning, error, critical or off, and/or CATEGORY=LEVEL,\n                     comma-separated (DC2_LOG; default: config.json's log.level)",
                 program);
    LogFlush();
    std::exit(kExitUsage);
}

const char *OptionValue(int argc, const char **argv, int &i) {
    if (i + 1 >= argc) {
        Usage(argv[0]);
    }
    return argv[++i];
}

std::uint32_t ParseSeed(std::string_view text, const char *program) {
    std::uint32_t value = 0;
    const char   *last = text.data() + text.size();
    const auto [end, ec] = std::from_chars(text.data(), last, value);
    if (ec != std::errc() || end != last) {
        Usage(program);
    }
    return value;
}

int ParsePositive(std::string_view text, const char *program) {
    int         value = 0;
    const char *last = text.data() + text.size();
    const auto [end, ec] = std::from_chars(text.data(), last, value);
    if (ec != std::errc() || end != last || value <= 0) {
        Usage(program);
    }
    return value;
}

void ParseWindow(std::string_view text, Options &options, const char *program) {
    const char *last = text.data() + text.size();
    const auto [x, width_ec] = std::from_chars(text.data(), last, options.window_width);
    if (width_ec != std::errc() || x == last || (*x != 'x' && *x != 'X')) {
        Usage(program);
    }
    const auto [end, height_ec] = std::from_chars(x + 1, last, options.window_height);
    if (height_ec != std::errc() || end != last || options.window_width <= 0 || options.window_height <= 0) {
        Usage(program);
    }
}

Options ParseOptions(int argc, const char **argv) {
    Options options;
    for (int i = 1; i < argc; i++) {
        std::string_view arg = argv[i];
        if (arg == "--jump") {
            options.jump = OptionValue(argc, argv, i);
        } else if (arg == "--give") {
            options.give = OptionValue(argc, argv, i);
        } else if (arg == "--log-level") {
            options.log_level = OptionValue(argc, argv, i);
            if (!LogSpecValid(options.log_level)) {
                Usage(argv[0]);
            }
        } else if (arg == "--fast-load") {
            options.fast_load = true;
        } else if (arg == "--perf-seconds") {
            options.perf_seconds = ParsePositive(OptionValue(argc, argv, i), argv[0]);
        } else if (arg == "--perf-ack-halloween-preamble") {
            options.perf_ack_halloween_preamble = true;
        } else if (arg == "--skip-events") {
            options.skip_events = true;
        } else if (arg == "--invincible") {
            options.invincible = true;
        } else if (arg == "--seed") {
            options.seed = OptionValue(argc, argv, i);
        } else if (arg == "--headless") {
            options.headless = true;
        } else if (arg == "--ai-playtest") {
            options.playtest = true;
            options.headless = options.offscreen = true;
        } else if (arg == "--vision-pad") {
            options.vision = true;
        } else if (arg.starts_with("--playtest-worker=")) {
            options.worker = arg.substr(18);
            if (options.worker.empty() || options.worker.find_first_not_of("0123456789-") != std::string_view::npos)
                Usage(argv[0]);
        } else if (arg.starts_with("--timescale=") || arg == "--timescale") {
            const std::string_view value = arg == "--timescale" ? OptionValue(argc, argv, i) : arg.substr(12);
            const auto last = value.data() + value.size();
            const auto [end, ec] = std::from_chars(value.data(), last, options.timescale);
            if (ec != std::errc() || end != last || !(options.timescale >= 1 && options.timescale <= 16))
                Usage(argv[0]);
        } else if (arg == "--offscreen" || arg == "--no-present") {
            options.headless = true;
            options.offscreen = true;
        } else if (arg == "--frames") {
            options.frames = ParsePositive(OptionValue(argc, argv, i), argv[0]);
        } else if (arg == "--window") {
            ParseWindow(OptionValue(argc, argv, i), options, argv[0]);
        } else if (arg == "--display-per-tick") {
            options.display_per_tick = ParsePositive(OptionValue(argc, argv, i), argv[0]);
        } else if (arg == "--show-fps") {
            options.show_fps = true;
        } else if (arg == "--log-fps") {
            options.log_fps = true;
        } else if (arg == "--screenshot") {
            options.screenshot = PathsFromUtf8(OptionValue(argc, argv, i));
            if (options.screenshot.empty()) {
                Usage(argv[0]);
            }
        } else if (arg == "--screenshot-display") {
            options.screenshot_display = ParsePositive(OptionValue(argc, argv, i), argv[0]);
        } else if (arg == "--screenshot-fps") {
            options.screenshot_fps = true;
        } else if (arg == "--crash-test") {
            options.crash_test = OptionValue(argc, argv, i);
        } else if (arg == "--input-fields") {
            options.input_fields = true;
        } else if (arg == "--input") {
            options.input = PathsFromUtf8(OptionValue(argc, argv, i));
            if (options.input.empty()) {
                Usage(argv[0]);
            }
        } else {
            Usage(argv[0]);
        }
    }
    if (options.input_fields && (options.input.empty() || replay_timing::Scenario().empty())) {
        Usage(argv[0]);
    }
    if (!options.screenshot.empty() && options.frames == 0) {
        Usage(argv[0]);
    }
    if ((options.screenshot_display > 0 || options.screenshot_fps) && options.screenshot.empty()) {
        Usage(argv[0]);
    }
    if (!options.playtest && (options.timescale || options.vision || !options.worker.empty())) Usage(argv[0]);
    if (options.playtest) {
        if (options.jump || options.give || options.invincible || options.fast_load || options.skip_events ||
            options.perf_seconds || options.perf_ack_halloween_preamble || options.input_fields ||
            options.display_per_tick || (options.vision && !options.input.empty())) Usage(argv[0]);
        for (const auto key : {"JUMP", "GIVE", "INVINCIBLE", "SKIP_EVENTS", "FAST_LOAD", "LAB_PLAY",
                               "LAB_RECORD", "LAB_SWEEP", "LAUNCH_SAVE", "LAB_MACHINE_GUN"}) {
            if (const auto value = SettingsEnv(key); value && *value) Usage(argv[0]);
        }
        if (!options.timescale) options.timescale = 1;
        if (!options.seed) options.seed = "1234";
        if (!options.window_width) {
            options.window_width = 640;
            options.window_height = 480;
        }
    }
    return options;
}

void ReportPipelineProgress(std::uint32_t done, std::uint32_t total) {
    static std::uint32_t    reported = 0;
    constexpr std::uint32_t kSteps = 4;
    if (total == 0) {
        return;
    }
    const std::uint32_t step = done * kSteps / total;
    if (done == 0 || step > reported) {
        reported = step;
        CT_LOG_INFO(Gfx, "[Dark Chronicle] Compiling shaders {}% ({}/{})", 100ULL * done / total, done, total);
    }
}

// V-Sync off presents immediately where the surface offers it. The Switch always waits for V-Sync.
gfx::PresentMode PresentMode(ConfigPresentMode mode) {
    return mode == ConfigPresentMode::Fifo ? gfx::PresentMode::Fifo : gfx::PresentMode::Immediate;
}

gfx::RenderThreadMode RenderThread(ConfigRenderThread mode) {
    switch (mode) {
        case ConfigRenderThread::Lockstep:
            return gfx::RenderThreadMode::Lockstep;
        case ConfigRenderThread::Async:
            return gfx::RenderThreadMode::Async;
        default:
            return gfx::RenderThreadMode::Off;
    }
}

gfx::FrameLayout Layout(const Config &config) {
    return {.aspect = config.aspect == ConfigAspect::Auto ? gfx::AspectMode::Fill : gfx::AspectMode::Letterbox,
            .ui_scale = config.ui_scale, .hud_scale = config.hud_scale};
}

gfx::RasterOptions RasterSettings(const Config &config) {
    return {.height = static_cast<uint32_t>(config.render_height),
            .supersample = config.supersampling, .smooth_scaling = config.smooth_scaling};
}

gfx::RasterOptions applied_raster;
int applied_anisotropy = 0;
gfx::DlssMode startup_dlss = gfx::DlssMode::Off;

bool GraphicsFlag([[maybe_unused]] std::string_view name) {
    const char *setting = SettingsEnv(name);
    return setting != nullptr && std::string_view(setting) == "1";
}

gfx::DlssMode ResolveDlssMode([[maybe_unused]] gfx::DlssMode saved) {
    if (const char *override = SettingsEnv("DLSS")) {
        const std::string_view value(override);
        if (value == "1") {
            return gfx::DlssMode::Quality;
        }
        if (value == "0") {
            return gfx::DlssMode::Off;
        }
    }
    return saved;
}

PresentSettings PresentSettingsFor(const Config &config, const Options &options) {
    PresentSettings settings{
        .interpolation = config.interpolation && !native60::Enabled() && !GraphicsFlag("DLSS_INPUTS") &&
                         startup_dlss == gfx::DlssMode::Off,
        .max_fps = config.max_fps,
        .display_per_tick = options.display_per_tick,
        .show_fps = options.show_fps || (config.show_fps && !options.headless),
        .fps_detail = config.fps_detail,
        .log_fps = options.log_fps,
    };
    return settings;
}

/** Whether the application owns an initialized window. */
bool host_window_initialized{};
/** Whether the application owns initialized input devices. */
bool host_input_initialized{};
/** Whether the application owns an initialized renderer. */
bool host_renderer_initialized{};
bool host_audio_initialized{};
bool relaunch_after_shutdown{};

/**
 * Releases the application's renderer while its dependent host services remain live.
 */
void ShutdownRenderer() {
    if (std::exchange(host_renderer_initialized, false)) {
        gfx::SetRenderIdleHook(nullptr, nullptr);
        desktop_ui::ReleaseAutosaveArt();
#ifdef KZ_PORT_RASTER_ONLY
        dc2::ui::ReleaseMenuBackdrop();
#endif
        gfx::RendererShutdown();
        std::fprintf(stderr, "host: stopped renderer\n");
    }
}

/**
 * Releases the application's input devices once.
 */
void ShutdownInput() {
    if (std::exchange(host_input_initialized, false)) {
        dc2::input::StopControllerThread();
        InputShutdown();
        std::fprintf(stderr, "host: stopped input\n");
    }
}

/**
 * Releases the application's window after its renderer and input devices.
 */
void ShutdownWindow() {
    if (std::exchange(host_window_initialized, false)) {
        WindowShutdown();
        std::fprintf(stderr, "host: stopped window\n");
    }
}

void ShutdownAudio() {
    if (std::exchange(host_audio_initialized, false)) {
        AudioShutdown();
        std::fprintf(stderr, "host: stopped audio\n");
    }
}

// Windows paths cannot contain quotes. Only backslashes at the closing quote need escaping.
std::wstring QuoteRestartPath(const std::wstring &path) {
    const auto last = path.find_last_not_of(L'\\');
    const auto trailing = last == std::wstring::npos ? path.size() : path.size() - last - 1;
    return L'"' + path + std::wstring(trailing, L'\\') + L'"';
}

void RelaunchIfRequested() {
    if (!relaunch_after_shutdown) {
        return;
    }
    std::wstring exe(32768, L'\0');
    const auto size = GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
    if (size > 0 && size < exe.size()) {
        exe.resize(size);
        // Reopen the same profile at the title, without replay or scene-jump arguments.
        auto command = QuoteRestartPath(exe) + L" --data " + QuoteRestartPath(PathsDataRoot().native()) +
                       L" --save " + QuoteRestartPath(PathsSaveRoot().native());
        // An in-game restart uses the saved graphics selections, even after launching a diagnostic override.
        SetEnvironmentVariableW(L"DC2_DLSS", nullptr);
        SetEnvironmentVariableW(L"DC2_RENDER_THREAD", nullptr);
        SetEnvironmentVariableW(L"KZ_RENDER_THREAD", nullptr);
        SetEnvironmentVariableW(L"DC2_JUMP", nullptr);
        STARTUPINFOW startup{.cb = sizeof(STARTUPINFOW)};
        PROCESS_INFORMATION process{};
        if (CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) {
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
            return;
        }
    }
    MessageBoxW(nullptr, L"Could not restart the game. Open it again to use your saved settings.",
                L"Dark Chronicle", MB_OK | MB_ICONERROR);
}

// Host pumping may run inside presentation or a loading fiber. Only signal here.
void PumpHost() {
    if (g_options.playtest) playtest::Pace();
    dc2::updates::Pump();
    if (dungeon_lab::tape::finished && !dungeon_lab::tape::managed) {
        if (dungeon_lab::tape::failed) std::exit(2);
        // A crash can lose up to 59 unflushed samples. For diagnostics only,
        // let play continue briefly past EOF with the last pad state.
        static int tail = [] {
            const char *mode = std::getenv("DC2_LAB_REPLAY_TAIL");
            return mode && std::string_view(mode) == "1" ? 180 : 0;
        }();
        if (tail-- <= 0) std::exit(0);
    }
    if (desktop_ui::RestartRequested())
        dc2::session::active.Stop(dc2::session::Outcome::Restart);
    dc2::session::PollWindowEvents();
    DisplayPump();
    InputUpdateGameplayBindings();
    InputPoll();
    const int input_step = g_options.input_fields ? replay_timing::Elapsed() : mgPortFrameCount();
    if (input_step >= 0) {
        if (g_options.playtest) playtest::Step(input_step);
        InputScriptApply(input_step);
    }

    // SetFrameLayout recreates frame targets; it must not run inside a tick's recording.
    if (!gfx::InFrame()) {
        mgPortSetFrameLayout(Layout(ConfigGet()));
        const auto raster = RasterSettings(ConfigGet());
        if (raster != applied_raster && gfx::SetRasterOptions(raster)) {
            applied_raster = raster;
        }
        if (ConfigGet().anisotropy != applied_anisotropy) {
            applied_anisotropy = ConfigGet().anisotropy;
            gfx::SetAnisotropy(applied_anisotropy);
        }
    }
}

void ApplyConfigChange(const HostSettings &before, const HostSettings &after) {
    CT_PROFILE_REFRESH();
    LogApplyConfig(ConfigGet().log);
    if (before.present_mode != after.present_mode) {
        gfx::SetPresentMode(PresentMode(after.present_mode));
    }
    InputApplyGameConfig(after);
    SoundApplySettings();
    if (before.soundtrack != after.soundtrack) {
        audio::SoundtrackReload();
    }
    // HostSettings has no interpolation or aspect, so the present settings come from ConfigGet, which
    // already holds the new values. This also resets an F3 toggle of show_fps to the config's value.
    PresentSetSettings(PresentSettingsFor(ConfigGet(), g_options));
}

// The user's home as "~", so a shared log does not carry the account name.
std::string Redacted(const std::filesystem::path &path) {
    std::string text = PathsDisplay(path);
    const wchar_t *home = _wgetenv(L"USERPROFILE");
    if (home == nullptr || *home == 0) {
        return text;
    }
    const std::string prefix = PathsDisplay(std::filesystem::path(home));
    if (!prefix.empty() && text.starts_with(prefix) &&
        (text.size() == prefix.size() || text[prefix.size()] == std::filesystem::path::preferred_separator)) {
        text.replace(0, prefix.size(), "~");
    }
    return text;
}

void LogSessionHeader() {
#ifdef CT_GIT_DESCRIBE
    constexpr std::string_view commit = CT_GIT_DESCRIBE;
#else
    constexpr std::string_view commit = "unknown";
#endif
#ifdef NDEBUG
    constexpr std::string_view build = "release";
#else
    constexpr std::string_view build = "debug";
#endif
    constexpr std::string_view os = "Windows";
    CT_LOG_FILE_INFO("session {}: Dark Chronicle {} ({} build, {}), data version {}", LogSessionId(), commit, build,
                     os, KAZAROV_DATA_VERSION);
    CT_LOG_FILE_INFO("session: data {}, saves {}", Redacted(PathsDataRoot()), Redacted(PathsSaveRoot()));
    CT_LOG_FILE_INFO("session: update cadence {}", native60::Enabled() ? "native 60 Hz" : "authored cadence");
}

int Run(int argc, const char **argv) {
    GameSetIdentity();
    if (!dc2::updates::Configure(argc,argv)) return EXIT_FAILURE;
    argc = PathsConsumeArgs(argc, argv);
    g_options = ParseOptions(argc, argv);
    const Options &options = g_options;
    if (options.playtest) {
        const auto base = dc2::profile::Root() / "playtests";
        if (options.worker.empty())
            return playtest::Supervise(base, options, ParseSeed(options.seed, argv[0]));
        playtest::root = base / PathsFromUtf8(options.worker);
        if (!std::filesystem::create_directory(playtest::root / "saves")) return EXIT_FAILURE;
        // Only the explicitly requested gameplay settings enter this disposable
        // worker. Never inherit saves, approved plugins or the regular config.
        if (const char *use = std::getenv("DC2_PLAYTEST_USE_BALANCE"); use && std::string_view(use) == "1") {
            std::error_code ec;
            if (!std::filesystem::copy_file(base.parent_path() / "balance.json",
                                            playtest::root / "balance.json", ec)) {
                std::fprintf(stderr, "playtest: could not copy requested balance.json\n");
                return EXIT_FAILURE;
            }
        }
        PathsSetSaveRoot(playtest::root / "saves");
        playtest::scale = options.timescale;
        playtest::vision = options.vision;
        if (options.input.empty()) {
            playtest::tape.open(playtest::root / "actions.input", std::ios::app);
            if (!playtest::tape) return 5;
        } else {
            g_options.input = playtest::root / "actions.input";
        }
    }
    // Register first so the renderer, window, audio and log have all shut down before relaunch.
    std::atexit(RelaunchIfRequested);
    LogInit({.headless = options.headless, .level_override = options.log_level ? options.log_level : SettingsEnv("LOG")});
    // The log remains available until every host service has stopped.
    std::atexit(LogShutdown);
    CT_LOG_INFO(Main, "[Dark Chronicle] Starting the client and loading settings...");
    LogSessionHeader();

    CrashInit({.headless = options.headless || options.frames > 0 || !options.input.empty()});
    const char              *crash_test_text = options.crash_test ? options.crash_test : SettingsEnv("CRASH_TEST");
    std::optional<CrashTest> crash_test;
    if (crash_test_text && *crash_test_text && !(crash_test = CrashTestParse(crash_test_text))) {
        Usage(argv[0]);
    }
    const char *jump = options.jump ? options.jump : SettingsEnv("JUMP");
    const char *give = options.give ? options.give : SettingsEnv("GIVE");
    if ((jump && (options.jump || *jump) && !GameSetJump(jump)) ||
        (give && (options.give || *give) && !GameSetGive(give))) {
        Usage(argv[0]);
    }
    PortAutosave = !options.headless && !GameHasJump() && options.input.empty();
    const char *fast = SettingsEnv("FAST_LOAD");
    GameSetFastLoad(options.fast_load || (fast && *fast && *fast != '0'));
    GameSetPerfSeconds(options.perf_seconds);
    dc2::memory::cycle_test = options.headless && options.frames > 0 && !options.input.empty() && jump &&
        std::string_view(jump) == "dungeon:1:4" && GameHasJump() &&
        replay_timing::Scenario() == "memory-loop";
    if (!dc2::debug::ConfigureHalloweenPreambleAcknowledgement(options.perf_ack_halloween_preamble)) {
        Usage(argv[0]);
    }
    const char *skip_events = SettingsEnv("SKIP_EVENTS");
    GameSetSkipEvents(options.skip_events || (skip_events && *skip_events && *skip_events != '0'));
    const char *invincible = SettingsEnv("INVINCIBLE");
    GameSetInvincible(options.invincible || (invincible && *invincible && *invincible != '0'));
    const char *seed = options.seed ? options.seed : SettingsEnv("SEED");
    if (seed && (options.seed || *seed)) {
        GameSetSeed(ParseSeed(seed, argv[0]));
    }
    InputScript input_script;
    if (options.playtest && options.input.empty()) {
        std::string error;
        if (!InputScriptParse("0 128 128 128 128", input_script, error)) return 5;
    }
    if (!options.input.empty()) {
        std::string error;
        if (!InputScriptLoad(options.input, input_script, error)) {
            CT_LOG_ERROR(Main, "bad input script: {}", error);
            std::exit(kExitUsage);
        }
    }
    if (options.playtest && !playtest::PadOnly(input_script)) {
        CT_LOG_ERROR(Main, "playtest requires a nonempty pad 1 script without keyboard or mouse input");
        return kExitUsage;
    }
    ConfigLoad();
    balance::Load(dc2::profile::Root());
    startup_dlss = ResolveDlssMode(ConfigGet().dlss);
    CT_PROFILE_REFRESH();
    LogAttachFile(PathsSaveRoot(), ConfigGet().log);
    CrashSetBundleRoot(PathsSaveRoot());
    if (crash_test) {
        CrashTestArm(*crash_test, CrashTestWhen::Early);
    }
    const char *native = std::getenv("DC2_NATIVE_HOME");
    const bool unified = native && std::string_view(native) == "1";
    const bool interactive = unified && !options.headless && options.input.empty() && !options.frames;
    CT_LOG_INFO(Main, "[Dark Chronicle] Checking game data...");
    const auto requested = PathsDataRoot();
    dc2::setup::Installation installation;
    if (unified) {
        installation = dc2::setup::Resolve(requested, dc2::profile::Root());
        if (!installation && !interactive) {
            CT_LOG_ERROR(Main, "{}\n{}", installation.error, FirstRunDataMessage(requested));
            LogFlush();
            return kExitNoData;
        }
    } else {
        FirstRunRequireData(requested, options.headless);
    }
    auto mountData = [&] {
        CT_LOG_INFO(Main, "[Dark Chronicle] Indexing game files...");
        datapacks::BeginTextureReport(PathsSaveRoot());
        if (unified) dc2::setup::Index(std::move(installation));
        else InitCDFile();
#ifndef CT_KEEP_WINDOW_ICON
        if (!options.headless) GameSetDataIcon();
#endif
    };
    const bool needsSetup = unified && !installation;
    if (!needsSetup) mountData();
    const HostSettings &settings = SettingsGet();
    const bool          offscreen = options.offscreen || (options.headless && !gfx::HeadlessSurfaceAvailable());

    DisplaySetOverrides(options.window_width, options.window_height, options.headless);
    WindowConfig window = DisplayWindowConfig(settings);
    window.vulkan = !offscreen;
    if (interactive) dc2::setup::WatchGraphicsStartup(true);
    WindowInit(window);
    host_window_initialized = true;
    std::atexit(ShutdownWindow);
    if (needsSetup) {
        CT_LOG_INFO(Main, "[Dark Chronicle] Waiting for game data setup...");
        installation = dc2::setup::Run(WindowHandle(), requested, dc2::profile::Root(), installation.error);
        if (!installation) return kExitNoData;
        mountData();
    }
    if (!options.headless) {
        CrashShowLastReportNotice();
    }
    // A scripted run takes no live input: no devices open, no window input events and no mouse capture.
    InputInitForRun(options.headless || !options.input.empty());
    host_input_initialized = true;
    std::atexit(ShutdownInput);
    InputScriptInstall(std::move(input_script));

    gfx::RendererConfig renderer;
    renderer.app_name = "Dark Chronicle";
    renderer.logical_width = kLogicalWidth;
    renderer.logical_height = kLogicalHeight;
    renderer.display_aspect = 4.0f / 3.0f;
    renderer.present_mode = PresentMode(settings.present_mode);
    renderer.pipeline_cache = PathsSaveRoot() / "pipeline_cache.bin";
    renderer.progress = ReportPipelineProgress;
    renderer.offscreen = offscreen;
    renderer.layout = Layout(ConfigGet());
    renderer.raster = RasterSettings(ConfigGet());
    renderer.dlss = startup_dlss;
    renderer.scene_motion_inputs = renderer.dlss != gfx::DlssMode::Off || GraphicsFlag("DLSS_INPUTS");
    renderer.prog0_meshes = true;
    renderer.validation = renderer.validation || SettingsEnv("VULKAN_VALIDATION") != nullptr;
    // DC2_RENDER_SCALE: pixels per PS2 line of the render targets, 0 for the window's height over 480.
    if (const char *setting = SettingsEnv("RENDER_SCALE")) {
        char       *end = nullptr;
        const float scale = std::strtof(setting, &end);
        if (end != setting && *end == '\0' && scale >= 0.0f && scale <= 8.0f) {
            renderer.render_scale = scale;
        }
    }
    renderer.render_thread = RenderThread(ConfigGet().render_thread);
    if (const char *setting = SettingsEnv("RENDER_THREAD")) {
        if (auto mode = gfx::ParseRenderThreadMode(setting)) {
            renderer.render_thread = *mode;
        }
    }
    // Headless and screenshot runs stay deterministic: no render thread.
    if (options.headless || !options.screenshot.empty()) {
        renderer.render_thread = gfx::RenderThreadMode::Off;
    }
    if (const char *timing = std::getenv("KZ_PERF_LOG")) {
        gfx::SetFrameTimingEnabled(std::string_view(timing) == "1");
    }
    CT_LOG_INFO(Main, "[Dark Chronicle] Preparing graphics. The first launch may take a little longer.");
    gfx::RendererInit(WindowHandle(), renderer);
    if (interactive) dc2::setup::WatchGraphicsStartup(false);
    applied_raster = renderer.raster;
    applied_anisotropy = ConfigGet().anisotropy;
    gfx::SetAnisotropy(applied_anisotropy);
    host_renderer_initialized = true;
    CT_LOG_INFO(Main, "[Dark Chronicle] Loading menus and starting audio...");
    desktop_ui::LoadAutosaveArt();
#ifdef KZ_PORT_RASTER_ONLY
    dc2::ui::LoadMenuBackdrop();
#endif
    std::atexit(ShutdownRenderer);
    PresentSetSettings(PresentSettingsFor(ConfigGet(), g_options));
    AudioInit(options.headless);
    SoundApplySettings();
    if (!options.headless) WindowAddEventHook(AudioDeviceEvent);
    // Frame-limited exits stop the mixer before its static storage is destroyed.
    host_audio_initialized = true;
    std::atexit(ShutdownAudio);

    ClockSetTickRate(kConfigTickRateDefault);
    ClockSetUnbounded(options.headless);
    ClockAddPumpHook(PumpHost);
    ClockSetTickCallback(dc2::timing::OnVerticalBlank);
    ConfigSetChangeHook(ApplyConfigChange);

    MainThreadPriority = 10;
    KzThreadsSetMainPriority(MainThreadPriority);
    if (options.frames > 0) {
        mgPortSetScreenshotOptions({.display_frames = options.screenshot_display, .fps = options.screenshot_fps});
        mgPortExitAfterFrames(options.frames, options.screenshot);
    }
    if (crash_test) {
        CrashTestArm(*crash_test, CrashTestWhen::FirstFrame);
    }
    CT_PROFILE_THREAD("Game / host");
    if (const auto *flag = std::getenv("DC2_GAMEPLAY_STATS"); options.playtest || (flag && std::string_view(flag) == "1")) {
        if (!gameplay_stats::Begin(PathsSaveRoot()))
            std::fprintf(stderr, "gameplay stats: cannot open local session log\n");
        else
            std::atexit(gameplay_stats::End); // Frame-limited replays exit inside Present.
    }
    if (!options.headless && options.input.empty() && !options.frames)
        discord_presence::Start(dc2::profile::Root());
    auto &session = dc2::session::active;
    if (unified)
        session.home = (!options.headless && options.input.empty() && !GameHasJump()) ||
                       (jump && std::string_view(jump) == "title" && !options.input.empty() &&
                        std::filesystem::is_regular_file(PathsSaveRoot() / "home.fixture"));
    if (const char *language = std::getenv("DC2_LAUNCH_LANGUAGE");
        language && language[0] >= '0' && language[0] <= '5' && !language[1])
        session.initial_language = language[0] - '0';
    else if (session.home)
        session.initial_language = dc2::profile::Language();
    if (const char *slot = std::getenv("DC2_LAUNCH_SAVE"); slot && *slot)
        session.Select({slot});
    // A graphics restart inherits the launcher language but must reopen at the title.
    _putenv_s("DC2_LAUNCH_SAVE", "");
    if (interactive || (session.home && std::getenv("DC2_UPDATE_SOURCE"))) dc2::updates::Start();
    const auto result = MainLoop();
    using dc2::session::Outcome;
    const int status = result == Outcome::StartupFailed || result == Outcome::LoadFailed ? EXIT_FAILURE : kExitOk;
    relaunch_after_shutdown = !options.playtest && result == Outcome::Restart;
    if (relaunch_after_shutdown) CT_LOG_FILE_INFO("main: restarting after graphics settings change");
    if (result == Outcome::Quit) std::fprintf(stderr, "session: quit returned\n");
    discord_presence::Stop();
    gameplay_stats::End();

    ClockRemovePumpHook(PumpHost);
    ConfigSetChangeHook(nullptr);
    ShutdownInput();
    ShutdownAudio();
    ShutdownRenderer();
    ShutdownWindow();
    CT_LOG_FILE_INFO("main: exit {}", status);
    dc2::updates::Finish(result == Outcome::Quit && status == kExitOk);
    LogShutdown();
    return status;
}

} // namespace


int main(int argc, const char **argv) {
    return Run(argc, argv);
}

int wmain(int argc, wchar_t **wide_argv) {
    std::vector<std::string>  args;
    std::vector<const char *> argv;
    args.reserve(argc);
    for (int i = 0; i < argc; ++i) {
        args.push_back(PathsDisplay(std::filesystem::path(wide_argv[i])));
    }
    argv.reserve(args.size());
    for (const std::string &arg : args) {
        argv.push_back(arg.c_str());
    }
    argv.push_back(nullptr);
    return Run(argc, argv.data());
}
