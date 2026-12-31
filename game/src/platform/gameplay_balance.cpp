#include <unordered_map>
#include "platform/gameplay_balance.hpp"
#include "platform/player_profile.hpp"
#include "platform/profile_document.hpp"
#include "balance_presets.hpp"
#include "gamedata.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <nlohmann/json.hpp>

namespace balance {
namespace {
using Json = nlohmann::json;
const Json &Catalog() {
    static const Json catalog = Json::parse(kBalancePresets);
    return catalog;
}

Rules Resolve(const Json &settings) {
    const auto &catalog = Catalog();
    const auto &presets = catalog.at("presets");
    const auto fallback = catalog.at("default").get<std::string>();
    auto name = settings.value("preset", fallback);
    if (name != "Custom" && !presets.contains(name)) name = fallback;
    auto values = presets.at(name == "Custom" ? fallback : name);
    if (name == "Custom" && settings.contains("custom") && settings.at("custom").is_object()) {
        const auto &custom = settings.at("custom");
        for (const auto &[key, choices] : catalog.at("choices").items()) {
            if (custom.contains(key) && custom.at(key).is_number_integer() &&
                std::find(choices.begin(), choices.end(), custom.at(key)) != choices.end())
                values[key] = custom.at(key);
        }
        if (custom.contains("abs_overflow") && custom.at("abs_overflow").is_boolean())
            values["abs_overflow"] = custom.at("abs_overflow");
    }
    return {name, values.at("fp_percent").get<int>(), values.at("lure_multiplier").get<int>(),
            values.at("abs_growth_percent").get<int>(), values.at("abs_overflow").get<bool>(),
            settings.contains("fast_fishing") && settings.at("fast_fishing") == true,
            settings.contains("guaranteed_spheda") && settings.at("guaranteed_spheda") == true};
}

Rules &Active() {
    static Rules active = Resolve(Json::object());
    return active;
}
} // namespace

const Rules &Get() { return Active(); }

int WeaponModifiers::Attack(int raw) const {
    if (raw <= 0 || (attack_percent == 100 && excess_divisor == 1)) return raw;
    const int effective = std::min(raw, soft_cap) + std::max(0, raw - soft_cap) / excess_divisor;
    return (effective * attack_percent + 50) / 100;
}

Gun GunFor(int item) {
    if (Get().preset != "Enhanced") return {};
    static const auto guns = [] {
        std::unordered_map<int, Gun> rows{};
        for (const auto &rule : Catalog().at("enhanced_guns")) {
            rows[rule.at("item").get<int>()] = {
                {rule.at("attack_percent").get<int>(), rule.at("wear_percent").get<int>(),
                 rule.value("soft_cap", 999), rule.value("excess_divisor", 1)},
                rule.value("interval", 0.0f), rule.value("recovery", -1)};
        }
        return rows;
    }();
    const auto it = guns.find(item);
    if (it == guns.end()) return {};
    return it->second;
}

static auto WeaponTable(const Json &branches) {
    std::unordered_map<int, WeaponModifiers> rows{};
    for (const auto &branch : branches) {
        const WeaponModifiers rule{branch.at("attack_percent").get<int>(), branch.at("wear_percent").get<int>(),
                                   branch.value("soft_cap", 999), branch.value("excess_divisor", 1)};
        for (int id : branch.at("items")) rows[id] = rule;
    }
    return rows;
}

Melee MeleeFor(int item) {
    if (Get().preset != "Enhanced") return {};
    static const auto branches = WeaponTable(Catalog().at("enhanced_melee").at("branches"));
    const auto it = branches.find(item);
    if (it == branches.end()) return {};
    return it->second;
}

WeaponModifiers MonicaFor(int item) {
    if (Get().preset != "Enhanced") return {};
    static const auto branches = WeaponTable(Catalog().at("enhanced_monica"));
    const auto it = branches.find(item);
    if (it == branches.end()) return {};
    return it->second;
}

int BuildUpMinimum(int target, int stat, int base) {
    const int retail = (base * 9 + 9) / 10;
    if (Get().preset != "Enhanced") return retail;
    static const auto caps = [] {
        constexpr const char *names[] = {"attack", "flame", "chill", "lightning", "cyclone",
                                          "smash", "exorcism", "beast", "scale"};
        std::unordered_map<int, std::array<int, 9>> rows{};
        for (const auto &[id, limits] : Catalog().at("enhanced_melee").at("requirements").items()) {
            auto &row = rows[std::stoi(id)];
            for (size_t i = 0; i < row.size(); ++i) row[i] = limits.value(names[i], 0);
        }
        return rows;
    }();
    const auto found = caps.find(target);
    if (found == caps.end() || stat < 0 || stat >= 9) return retail;
    const int cap = found->second[stat];
    return cap > 0 ? std::min(retail, cap) : retail;
}

void Load(const std::filesystem::path &profile) {
    const auto settings = dc2::profile::ReadObject(profile / "balance.json");
    try {
        Active() = Resolve(settings.value_or(Json::object()));
    } catch (const Json::exception &) {
        std::fprintf(stderr, "balance: invalid balance.json, using defaults\n");
        Active() = Resolve(Json::object());
    }
    const auto &r = Get();
    std::fprintf(stderr, "balance: %s FP=%d%% lure=%dx ABS growth=%d%% overflow=%s\n",
                 r.preset.c_str(), r.fp_percent, r.lure_multiplier, r.abs_growth_percent,
                 r.abs_overflow ? "on" : "off");
}

int Requirement(int base, int level, int growth) {
    const int steps = std::max(0, level - 1);
    // Original integer division happened before multiplying by the level.
    const int extra = growth == 50 ? base / 2 * steps : (base * growth * steps + 50) / 100;
    return std::min(99999, base + extra);
}

bool KnownGauge(int base, int level, float maximum) {
    for (const auto &rate : Catalog().at("choices").at("abs_growth_percent"))
        if (Requirement(base, level, rate.get<int>()) == maximum) return true;
    return false;
}
} // namespace balance

bool dc2::profile::StepBalance(BalanceField field, int direction) {
    if (!direction) return false;
    const auto path = Root() / "balance.json";
    auto document = ReadObject(path);
    if (!document) return false;
    auto &doc = *document;
    const auto &catalog = balance::Catalog();
    const auto step = [direction](const auto &list, const auto &current) {
        auto it = std::find(list.begin(), list.end(), current);
        if (it == list.end()) return list.front();
        if (direction > 0) return ++it == list.end() ? list.front() : *it;
        return it == list.begin() ? list.back() : *--it;
    };
    try {
        const auto rules = balance::Resolve(doc);
        if (field == BalanceField::Preset) {
            static const std::array<std::string, 4> presets{"Enhanced", "Original", "Hardcore", "Custom"};
            const auto next = step(presets, rules.preset);
            if (next == "Custom" && !doc.contains("custom")) doc["custom"] = catalog.at("presets").at(rules.preset);
            doc["preset"] = next;
        } else if (field == BalanceField::FastFishing) {
            doc["fast_fishing"] = !rules.fast_fishing;
        } else if (field == BalanceField::GuaranteedSpheda) {
            doc["guaranteed_spheda"] = !rules.guaranteed_spheda;
        } else {
            if (rules.preset != "Custom") return false;
            auto &custom = doc["custom"];
            if (field == BalanceField::Overflow) custom["abs_overflow"] = !rules.abs_overflow;
            else {
                const auto set = [&](const char *key, int value) {
                    custom[key] = step(catalog.at("choices").at(key), value);
                };
                switch (field) {
                    case BalanceField::FishingPoints: set("fp_percent", rules.fp_percent); break;
                    case BalanceField::Lure: set("lure_multiplier", rules.lure_multiplier); break;
                    case BalanceField::AbsGrowth: set("abs_growth_percent", rules.abs_growth_percent); break;
                    default: return false;
                }
            }
        }
        auto next = balance::Resolve(doc);
        if (!WriteObject(path, doc)) return false;
        balance::Active() = std::move(next);
        return true;
    } catch (const nlohmann::json::exception &) {
        return false;
    }
}
