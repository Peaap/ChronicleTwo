#pragma once

#include <filesystem>
#include <optional>
#include <string_view>

namespace dc2::profile {
std::filesystem::path Root();

enum class Apply { Live, NextTrack, NextFloor, NextSession, Restart };
constexpr Apply Timing(std::string_view key) {
    if (key.starts_with("balance.")) return Apply::NextSession;
    if (key == "audio.soundtrack") return Apply::NextTrack;
    if (key == "game.monster_density") return Apply::NextFloor;
    if (key == "launcher.discord_enabled" || key == "launcher.language" || key == "game.debug_mode" ||
        key == "video.render_thread" || key == "video.dlss" ||
        key == "video.ray_traced_shadows" || key == "video.ray_traced_gi" || key.starts_with("video.ray_gi_"))
        return Apply::Restart;
    return Apply::Live;
}

int Language();
bool SetLanguage(int language);
bool DiscordEnabled();
bool SetDiscordEnabled(bool enabled);
enum class BalanceField { Preset, FishingPoints, Lure, AbsGrowth, Overflow, FastFishing, GuaranteedSpheda };
// Home only. Publish the next campaign's rules after the profile edit succeeds.
bool StepBalance(BalanceField field, int direction);
std::optional<std::filesystem::path> BackupSaves();
} // namespace dc2::profile
