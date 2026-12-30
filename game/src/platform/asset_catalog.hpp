#pragma once

#include <optional>
#include <string>

namespace dc2::assets {
// Available between datapacks::Load and Clear. Return an owning virtual path.
std::optional<std::string> Resolve(const std::string &id, const std::string &kind);
inline constexpr char Coordinator[] = "npc.expedition.coordinator";
} // namespace dc2::assets
