#pragma once
#include "platform/gameplay_events.hpp"
#include <filesystem>
#include <cstdint>
#include <string>
#include <vector>

class CUserDataManager;
class CSaveData;
class CScene;
namespace dc2::plugins {
struct Setting {
    std::string key, label;
    unsigned type = 0;
    int minimum = 0, maximum = 1, step = 1, initial = 0, value = 0;
    std::vector<std::string> choices;
    std::string Text() const;
    void Change(int direction);
};
// Owned by MainLoop. Same thread as gameplay event delivery and Home.
struct Status {
    std::string id, detail;
    bool loaded = false;
    int version = 1;
    std::vector<std::string> dependencies;
    std::vector<Setting> settings;
    bool wasm = false;
    std::uint64_t events = 0, total_ns = 0, peak_ns = 0;
};
const std::vector<Status> &Report();
void ResetTiming();
void SaveSettings(size_t row, const std::vector<Setting> &settings);
void Start(const std::filesystem::path &profile);
void Shutdown() noexcept;
void RestoreCampaign(const std::string &progress);
std::string SnapshotCampaign(const std::string &progress);
void Enter(bool dungeon) noexcept;
void BeginTick() noexcept;
bool StateRequested() noexcept;
void PublishState(CSaveData &save, const CScene &scene, bool back_room, bool trial) noexcept;
void Observe(const events::Event &event) noexcept;
bool PendingRewards() noexcept;
void Flush(CUserDataManager &user) noexcept;
void Retire() noexcept;
void Leave() noexcept;
} // namespace dc2::plugins
