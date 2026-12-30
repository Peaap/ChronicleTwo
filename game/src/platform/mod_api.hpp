#pragma once

#include "platform/gameplay_events.hpp"
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace dc2::mods {

// API 1 is an in-process, compile-time interface. Packs can select only
// registered capabilities. No code from a directory or ZIP is executed.
inline constexpr int ApiVersion = 1;
struct Module {
    std::string id;
    int version;
    events::Kind event;
    std::string counter;
    std::uint64_t count = 0;
    bool writable = true;
};

inline std::vector<Module> modules;

inline void Observe(const events::Event &event) noexcept {
    for (auto &mod : modules) {
        if (!mod.writable || mod.event != event.kind) continue;
        if (event.kind == events::Kind::MonsterDefeated && !event.credited) continue;
        if (mod.count != std::numeric_limits<std::uint64_t>::max()) ++mod.count;
    }
}

inline std::optional<std::uint64_t> Counter(std::string_view id) {
    for (const auto &mod : modules)
        if (mod.id == id && mod.writable) return mod.count;
    return {};
}

// These hooks operate on the PC progression envelope. Absent modules and
// unknown versions retain their data across a load and subsequent save.
void Restore(const std::string &progress);
std::string Snapshot(const std::string &progress);

} // namespace dc2::mods
