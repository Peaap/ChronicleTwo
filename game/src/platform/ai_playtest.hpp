#pragma once

// Windows native host only. The supervisor never initializes game services.
#include <array>
#include <chrono>
#include "platform/playtest_scene.hpp"
#include <format>
#include <limits>
#include <thread>
#include <nlohmann/json.hpp>

namespace playtest {
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

inline fs::path root;
inline std::ofstream tape;
inline bool vision{};
inline double scale{};

inline bool PadOnly(const InputScript &script) {
    return !script.steps.empty() && std::ranges::all_of(script.steps, [](const auto &step) {
        return step.pad == 0 && !step.uses_devices;
    });
}

// Keep the engine's unbounded, one-field-per-pump clock. Only throttle wall time.
// Bound catch-up after loading or waiting for inference.
inline void Pace() {
    static auto due = Clock::now();
    static const auto period = std::chrono::duration_cast<Clock::duration>(
        std::chrono::duration<double>(1.0 / (ClockTickRate() * scale)));
    due = std::max(due + period, Clock::now() - std::chrono::milliseconds(250));
    std::this_thread::sleep_until(due);
}

// Fresh-profile route. Use only buttons visible to a player. Releasing the
// stick at the costume screen is essential or its selection wraps forever.
inline int still_samples{};
inline std::string Explore(int frame) {
    static constexpr std::pair<int, const char *> taps[] = {
        {300,"circle"}, {320,"cross"}, {900,"start"}, {1200,"circle"}, {1500,"cross"},
        {2450,"start"}, {2850,"cross"}, {3500,"start"}, {3970,"cross"}, {4400,"cross"},
        {4450,"down"}, {4470,"down"}, {4490,"down"}, {4520,"cross"}, {4570,"left"}, {4600,"cross"}
    };
    if (frame < 5000) {
        for (auto [at, button] : taps) {
            if (frame == at) return button;
            if (frame == at + 6) return "128 128 128 128";
        }
        return {};
    }
    // Alternate direction after prolonged identical images or a long attack run.
    if (frame % 36 != 0 && frame % 36 != 10) return {};
    if (still_samples >= 8) return frame % 36 == 0 ? "cross" : "225 128 128 128";
    const int phase = (frame / 720) % 4;
    const auto stick = frame < 14401 || phase == 0 ? "128 25 128 128" :
                       phase == 1 ? "225 100 128 128" : phase == 2 ? "128 225 128 128" : "30 100 128 128";
    return std::string(frame % 36 == 0 ? "circle cross " : "circle ") + stick;
}

// Quantize a sparse grid so tiny changes in antialiasing do not dominate.
inline void SampleScreen(int frame) {
    static int next = 60;
    static int first = -1;
    static int previous_cover = 0;
    static std::array<int, 31 * 31> previous{};
    if (frame < next || gfx::InFrame()) return;
    next = frame + 60;
    std::vector<uint8_t> rgba;
    uint32_t w{}, h{};
    if (!mgPortCanonicalReadColor(gfx::kMainTarget, rgba, w, h) || !w || !h) {
        first = -1;
        still_samples = 0;
        return;
    }
    unsigned white = 0, black = 0, changed = 0;
    for (unsigned y = 1; y < 32; ++y) {
        for (unsigned x = 1; x < 32; ++x) {
            const auto i = 4ULL * ((y * h / 32) * w + x * w / 32);
            const int r = rgba[i], g = rgba[i+1], b = rgba[i+2];
            if (std::min({r,g,b}) >= 250) ++white;
            if (std::max({r,g,b}) <= 5) ++black;
            int &old = previous[(y-1)*31 + x-1];
            const int luma = (r + 2*g + b) / 4;
            if (std::abs(old - luma) > 12) ++changed;
            old = luma;
        }
    }
    still_samples = changed < 5 ? still_samples + 1 : 0;
    const int cover = white >= 950 ? 1 : black >= 950 ? -1 : 0;
    if (!cover || cover != previous_cover) first = -1;
    previous_cover = cover;
    if (still_samples == 10 || cover) {
        const auto state = PortLoopNo == LOOP_EDIT ? town : SceneSample{};
        std::ofstream(root / "observations.tsv", std::ios::app)
            << frame << '\t' << PortLoopNo << '\t' << state.previous << '\t' << state.map << '\t'
            << state.event << '\t' << state.fade_mode << '\t' << state.alpha << '\t'
            << (cover == 1 ? "white" : cover == -1 ? "black" : "static") << '\n';
    }
    if (!cover) return;
    if (first < 0) first = frame;
    if (frame - first < 600) return;
    const std::string color = cover == 1 ? "white" : "black";
    if (!fs::exists(root / (color + "-frame")) &&
        gfx::WritePng(root / (color + ".png"), rgba.data(), w, h))
        std::ofstream(root / (color + "-frame")) << frame;
}

inline std::string Observe(int frame) {
    std::vector<uint8_t> rgba;
    uint32_t w{}, h{};
    if (!mgPortCanonicalReadColor(gfx::kMainTarget, rgba, w, h) ||
        !gfx::WritePng(root / "screen.png", rgba.data(), w, h)) {
        std::fprintf(stderr, "playtest: failed to capture frame %d\n", frame);
        std::exit(5);
    }
    // Single outstanding observation. The controller publishes by atomic rename.
    std::ofstream(root / "frame.tmp") << frame;
    fs::rename(root / "frame.tmp", root / "frame");
    const auto reply = root / std::format("{}.pad", frame);
    const auto deadline = Clock::now() + std::chrono::seconds(90);
    while (!fs::exists(reply)) {
        if (Clock::now() >= deadline) {
            std::fprintf(stderr, "playtest: controller timeout\n");
            std::exit(5);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (fs::file_size(reply) > 256) std::exit(5);
    std::ifstream file(reply);
    std::string action;
    if (!std::getline(file, action)) std::exit(5);
    file.close();
    fs::remove(reply);
    fs::remove(root / "frame");
    return action;
}

inline void Progress(int frame) {
    static const auto start = Clock::now();
    std::ofstream progress(root / "progress");
    progress << frame << ' ' << ClockTickCount() << ' '
             << std::chrono::duration<double>(Clock::now() - start).count() << std::endl;
    if (!progress) std::exit(5);
}

inline void Step(int frame) {
    static int previous = -1;
    if (frame == previous) return;
    previous = frame;
    if (frame % 60 == 0) Progress(frame);
    SampleScreen(frame);
    if (!tape.is_open()) return; // Replay is driven by the installed script.
    std::string action;
    if (vision) {
        static int next = 30;
        if (frame < next || gfx::InFrame()) return;
        Progress(frame);
        action = Observe(frame);
        next = frame + 30;
    } else {
        action = Explore(frame);
        if (action.empty()) return;
    }
    InputScript script;
    std::string error;
    const auto line = std::format("{} {}", frame, action);
    if (!InputScriptParse(line, script, error) || script.steps.size() != 1 || !PadOnly(script)) {
        std::fprintf(stderr, "playtest: invalid controller action at %d\n", frame);
        std::exit(5);
    }
    tape << line << std::endl;
    if (!tape) std::exit(5);
    InputScriptInstall(std::move(script));
}

template<class Options>
int Supervise(const fs::path &base, const Options &options, uint32_t seed) {
    const auto driver = options.vision ? "vision" : options.input.empty() ? "explore" : "replay";
    const auto fault = options.crash_test ? options.crash_test : SettingsEnv("CRASH_TEST");
    const auto id = std::format("{}-{}", GetCurrentProcessId(), GetTickCount64());
    const auto dir = base / id;
    fs::create_directories(base);
    if (!fs::create_directory(dir)) return 1;
    if (!options.input.empty()) {
        std::error_code error;
        if (!fs::copy_file(options.input, dir / "actions.input", error)) {
            std::fprintf(stderr, "playtest: cannot copy input: %s\n", error.message().c_str());
            return 2;
        }
    } else {
        std::ofstream initial(dir / "actions.input");
        initial << "0 128 128 128 128" << std::endl;
        if (!initial) return 5;
    }
    std::fprintf(stderr, "playtest: %s\n", PathsDisplay(dir).c_str());
    std::wstring exe(32768, L'\0');
    const auto size = GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
    if (!size || size >= exe.size()) return 1;
    exe.resize(size);
    std::wstring command = GetCommandLineW();
    command += L" --playtest-worker=" + PathsFromUtf8(id).native();
    STARTUPINFOW startup{.cb = sizeof(STARTUPINFOW)};
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &child))
        return 1;
    CloseHandle(child.hThread);
    auto last = Clock::now();
    int frame = -1;
    long long ticks = 0;
    double seconds = 0;
    bool stalled = false;
    for (;;) {
        const auto result = WaitForSingleObject(child.hProcess, 1000);
        int current;
        long long count;
        double elapsed;
        if (std::ifstream(dir / "progress") >> current >> count >> elapsed && current > frame) {
            seconds = elapsed;
            frame = current;
            ticks = count;
            last = Clock::now();
        }
        if (result == WAIT_OBJECT_0) break;
        if (result == WAIT_FAILED || Clock::now() - last > std::chrono::minutes(3)) {
            stalled = true;
            TerminateProcess(child.hProcess, 6);
            WaitForSingleObject(child.hProcess, 10000);
            break;
        }
    }
    DWORD code = 1;
    GetExitCodeProcess(child.hProcess, &code);
    CloseHandle(child.hProcess);
    const bool incident = stalled || (code != 0 && code != 2 && code != 3 && code != 5 && code != kExitScreenshotFailed);
    nlohmann::json report = {
        {"schema", "dc2repro/1"}, {"driver", driver}, {"timescale", options.timescale}, {"seed", seed},
        {"sample_seconds", seconds}, {"injected_fault", fault ? fault : ""},
        {"window", std::format("{}x{}", options.window_width, options.window_height)},
        {"frame_limit", options.frames}, {"last_frame_sample", frame}, {"last_tick_sample", ticks},
        {"input", "actions.input"}, {"exit_code", code}, {"executable", PathsDisplay(exe)},
        {"data", PathsDisplay(PathsDataRoot())}, {"verified", false},
        {"status", stalled ? "watchdog" : incident ? "abnormal_exit" : code ? "setup_or_controller_error" : "completed"}
    };
    report["capture_requested"] = !options.screenshot.empty();
    if (code == kExitScreenshotFailed) report["status"] = "capture_error";
    bool blank = false;
    for (const std::string color : {"white", "black"}) {
        int at;
        if (std::ifstream(dir / (color + "-frame")) >> at) {
            report[color + "_frame"] = at;
            report["capture"] = color + ".png";
            if (!code) report["status"] = "suspected_" + color + "_screen";
            blank = true;
        }
    }
    // Process completion alone does not imply gameplay progress.
    int floors = 0, defeats = 0, clears = 0, deaths = 0;
    const auto stats = dir / "saves" / "gameplay-stats";
    if (fs::is_directory(stats)) {
        for (const auto &entry : fs::directory_iterator(stats)) {
            if (entry.path().extension() != ".csv") continue;
            std::ifstream input(entry.path());
            std::string row;
            while (std::getline(input, row)) {
                floors += row.find(",floor_enter,") != std::string::npos;
                defeats += row.find(",monster_defeated,") != std::string::npos;
                deaths += row.find(",death,") != std::string::npos;
                clears += row.find(",floor_clear,") != std::string::npos;
            }
        }
    }
    report["progress"] = {{"floor_entries",floors}, {"monster_defeats",defeats}, {"floor_clears",clears}, {"deaths",deaths}};
    if (!code && !blank && deaths && !clears)
        report["status"] = "death_without_clear";
    else if (!code && !blank && options.input.empty() && !options.vision && frame >= 14400 && !defeats)
        report["status"] = "progress_not_observed";
    std::ofstream output(dir / (incident || blank ? "incident.dc2repro" : "run.json"));
    output << report.dump(2) << std::endl;
    return output ? static_cast<int>(code) : 1;
}
} // namespace playtest
