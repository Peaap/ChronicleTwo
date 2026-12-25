#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "gfx/gfx.hpp"

namespace dc2::render {

struct RayGiAreaSelection {
    gfx::RayGiAreaTuning tuning;
    std::string_view rule_key;
};

class RayGiAreaTable {
public:
    // Applies valid fields from a version 1 table over any already loaded rules.
    bool Load(const std::filesystem::path &path);
    RayGiAreaSelection Resolve(std::string_view exact, std::string_view theme, const gfx::RayGiOptions &options) const;

private:
    struct Rule {
        std::optional<float> strength;
        std::optional<std::array<float, 3>> tint;
        std::optional<uint32_t> bands;
        std::optional<float> softness;
        std::optional<float> distance;
        std::optional<float> cap;
        std::optional<float> emitter_strength;
        std::optional<float> emitter_cap;
    };

    Rule defaults_;
    std::map<std::string, Rule, std::less<>> areas_;
};

void InitRayGiAreas(const gfx::RayGiOptions &options);
bool RayGiAreasEnabled();
gfx::RayGiAreaTuning TownRayGiArea(const char *map, bool interior);
gfx::RayGiAreaTuning DungeonRayGiArea(int stage, int floor, bool boss);

} // namespace dc2::render
