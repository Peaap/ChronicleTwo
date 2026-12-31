#pragma once

#include <filesystem>
#include <optional>
#include <nlohmann/json.hpp>

namespace dc2::profile {
// Missing documents start empty. Never overwrite an unreadable or malformed profile.
std::optional<nlohmann::json> ReadObject(const std::filesystem::path &path);
bool WriteObject(const std::filesystem::path &path, const nlohmann::json &document);
} // namespace dc2::profile
