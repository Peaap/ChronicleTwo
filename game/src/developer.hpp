#pragma once
#include "platform/gameplay_events.hpp"
#include <array>
#include <filesystem>
#include <string>
#include <vector>

struct INIT_LOOP_ARG;

namespace dc2::dev {
inline constexpr std::array names{"Underground Channel", "Rainbow Butterfly Wood", "Starlight Canyon",
    "Ocean's Roar Cave", "Mount Gundor", "Moon Flower Palace", "Zelmite Mine"};
struct Run {
    int stage = 0;
    bool invincible = false;
    int limit = 0;
    std::filesystem::path replay;
    std::string loadout = "progressive-v2";
};
inline bool enabled{}, trace{}, profile_ticks{}, pending{}, running{}, returning{};
inline std::string result;
std::filesystem::path Root();
void Request(Run run);
void Begin(INIT_LOOP_ARG &arg);
void Poll();
void Finish();
std::string Banner();
void Observe(const events::Event &event) noexcept;
void BreakInterval();
void StartFrame();
struct PlaybackControls {
    bool paused{}, step{}, stop{};
    void Toggle() { paused=!paused; step=false; }
    bool Wait() {
        if (stop || !paused) return false;
        if (!step) return true;
        step=false;
        return false;
    }
};
void EndFrame();
void ResetTiming();
void ClearTrace();
std::vector<std::string> Events(bool actors);
std::vector<std::string> Stats();
std::vector<std::string> AudioStats();
void Export();
} // namespace dc2::dev
