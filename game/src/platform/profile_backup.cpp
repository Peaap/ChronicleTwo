#include "kazarov_bridge/rust/lib.h"
#include "platform/player_profile.hpp"
#include "platform/paths.hpp"
#include "save_slots.hpp"
#include <chrono>
#include <cstdio>
#include <format>

namespace dc2::profile {
std::optional<std::filesystem::path> BackupSaves() {
    namespace fs = std::filesystem;
    std::error_code error;
    const auto source = SaveSlotsRoot();
    if (!fs::is_directory(source, error) || fs::is_empty(source, error) || error) return std::nullopt;
    const auto dir = Root() / "backups";
    fs::create_directories(dir, error);
    if (error) return std::nullopt;
    const auto stamp = std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    const auto path = dir / std::format("Dark-Chronicle-{:%Y%m%d-%H%M%S}.zip", stamp);
    try {
        const auto from = PathsDisplay(source), to = PathsDisplay(path);
        // Publishes a new ZIP from a sibling temporary file. Never replace a prior backup.
        kazarov::pack_directory_stored(rust::Str(from), rust::Str(to), 1);
        return path;
    } catch (const std::exception &e) {
        std::fprintf(stderr, "profile: backup failed: %s\n", e.what());
        return std::nullopt;
    }
}
} // namespace dc2::profile
