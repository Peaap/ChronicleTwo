#include "platform/ray_gi_areas.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <utility>

#include "log/log.hpp"
#include "platform/paths.hpp"

namespace dc2::render {
namespace {

using Json = nlohmann::json;

RayGiAreaTable area_table;
gfx::RayGiOptions global_options;
std::string previous_area;
gfx::RayGiAreaTuning previous_tuning;

std::optional<float> BoundedNumber(const Json &value, float minimum, float maximum) {
    if (!value.is_number()) {
        return std::nullopt;
    }
    const double number = value.get<double>();
    if (std::isfinite(number) && number >= minimum && number <= maximum) {
        return static_cast<float>(number);
    }
    return std::nullopt;
}

std::optional<std::array<float, 3>> ReadTint(const Json &value) {
    if (!value.is_array() || value.size() != 3) {
        return std::nullopt;
    }
    std::array<float, 3> tint;
    for (size_t index = 0; index < tint.size(); ++index) {
        const auto channel = BoundedNumber(value[index], 0.0f, 2.0f);
        if (!channel) {
            return std::nullopt;
        }
        tint[index] = *channel;
    }
    return tint;
}

gfx::RayGiAreaTuning PublishArea(std::string exact, std::string_view theme = {}) {
    if (previous_tuning.revision != 0 && exact == previous_area) {
        return previous_tuning;
    }
    previous_area = std::move(exact);
    auto [tuning, rule] = area_table.Resolve(previous_area, theme, global_options);
    tuning.revision = previous_tuning.revision + 1;
    previous_tuning = tuning;
    CT_LOG_INFO(Config, "Ray GI area {} uses rule {} (distance {}, strength {}, bands {}, softness {}, cap {}, emitter strength {}, emitter cap {})",
                previous_area, rule, tuning.distance, tuning.strength, tuning.bands, tuning.softness, tuning.contribution_cap,
                tuning.emitter_strength, tuning.emitter_cap);
    return tuning;
}

} // namespace

bool RayGiAreaTable::Load(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return false;
    }
    const auto root = Json::parse(file, nullptr, false);
    if (!root.is_object() || !root.contains("version") || !root["version"].is_number_integer() || root["version"] != 1 ||
        (root.contains("default") && !root["default"].is_object()) ||
        (root.contains("areas") && !root["areas"].is_object())) {
        CT_LOG_WARN(Config, "Ray GI area table {} has an invalid version or structure", PathsDisplay(path));
        return false;
    }

    const auto merge = [&path](Rule &rule, const Json &values, std::string_view key) {
        const auto read = [&]<typename T>(std::string_view name, std::optional<T> &field, const auto &parse) {
            const auto value = values.find(name);
            if (value != values.end()) {
                if (const auto parsed = parse(*value)) {
                    field = *parsed;
                } else {
                    CT_LOG_WARN(Config, "Ray GI area table {} ignored invalid field {} in {}", PathsDisplay(path), name, key);
                }
            }
        };
        const auto multiplier = [](const Json &value) { return BoundedNumber(value, 0.0f, 2.0f); };
        read("strength", rule.strength, multiplier);
        read("tint", rule.tint, ReadTint);
        read("bands", rule.bands, [](const Json &value) -> std::optional<uint32_t> {
            if (value.is_number_integer() && value >= 2 && value <= 6) {
                return value.get<uint32_t>();
            }
            return std::nullopt;
        });
        read("softness", rule.softness, [](const Json &value) { return BoundedNumber(value, 0.0f, 0.49f); });
        read("max_distance", rule.distance, [](const Json &value) { return BoundedNumber(value, 1.0f, 256.0f); });
        read("cap", rule.cap, [](const Json &value) { return BoundedNumber(value, 0.0f, 0.5f); });
        const auto emitter = [](const Json &value) { return BoundedNumber(value, 0.0f, 8.0f); };
        read("emitter_strength", rule.emitter_strength, emitter);
        read("emitter_cap", rule.emitter_cap, emitter);
    };
    if (const auto defaults = root.find("default"); defaults != root.end()) {
        merge(defaults_, *defaults, "default");
    }
    if (const auto areas = root.find("areas"); areas != root.end()) {
        for (const auto &[key, fields] : areas->items()) {
            if (fields.is_object()) {
                merge(areas_[key], fields, key);
            } else {
                CT_LOG_WARN(Config, "Ray GI area table {} ignored invalid rule {}", PathsDisplay(path), key);
            }
        }
    }
    return true;
}

RayGiAreaSelection RayGiAreaTable::Resolve(std::string_view exact, std::string_view theme,
                                          const gfx::RayGiOptions &options) const {
    RayGiAreaSelection selection{
        .tuning = {.tint = options.tint,
                   .distance = options.distance,
                   .strength = options.strength,
                   .softness = options.softness,
                   .contribution_cap = options.contribution_cap,
                   .bands = options.bands,
                   .emitter_strength = options.emitter_strength,
                   .emitter_cap = options.emitter_cap},
        .rule_key = "default",
    };
    const auto apply = [&](const Rule &rule) {
        auto &tuning = selection.tuning;
        tuning.tint = rule.tint.value_or(tuning.tint);
        tuning.distance = rule.distance.value_or(tuning.distance);
        tuning.strength = rule.strength.value_or(tuning.strength);
        tuning.softness = rule.softness.value_or(tuning.softness);
        tuning.contribution_cap = rule.cap.value_or(tuning.contribution_cap);
        tuning.bands = rule.bands.value_or(tuning.bands);
        tuning.emitter_strength = rule.emitter_strength.value_or(tuning.emitter_strength);
        tuning.emitter_cap = rule.emitter_cap.value_or(tuning.emitter_cap);
    };
    apply(defaults_);
    for (const auto key : {theme, exact}) {
        if (const auto rule = areas_.find(key); rule != areas_.end()) {
            apply(rule->second);
            selection.rule_key = rule->first;
        }
    }
    selection.tuning.distance = std::min(options.distance, selection.tuning.distance);
    return selection;
}

void InitRayGiAreas(const gfx::RayGiOptions &options) {
    global_options = options;
    if (options.phase5) {
        constexpr std::string_view file = "rtgi/areas.json";
        area_table.Load(PathsExecutable().parent_path() / file);
        area_table.Load((PathsSaveRoot() / ".." / file).lexically_normal());
    }
}

bool RayGiAreasEnabled() {
    return global_options.phase5 && gfx::RayGiMaterialEnabled();
}

gfx::RayGiAreaTuning TownRayGiArea(const char *map, bool interior) {
    if (map == nullptr || *map == '\0') {
        return PublishArea("unknown town");
    }
    return PublishArea(std::format("{}:{}", interior ? "interior" : "town", map));
}

gfx::RayGiAreaTuning DungeonRayGiArea(int stage, int floor, bool boss) {
    if (stage < 0 || floor < 0) {
        return PublishArea("unknown dungeon");
    }
    return PublishArea(std::format("{}:{}:{}", boss ? "boss" : "dungeon", stage, floor), std::format("dungeon:{}", stage));
}

} // namespace dc2::render
