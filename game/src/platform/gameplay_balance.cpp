#include <variant>
#include <set>
#include "platform/georamod_rules.hpp"
#include "platform/weapon_ids.hpp"
#include <unordered_map>
#include "platform/gameplay_balance.hpp"
#include "platform/player_profile.hpp"
#include "platform/profile_document.hpp"
#include "balance_presets.hpp"
#include "gamedata.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <nlohmann/json.hpp>

namespace balance {
namespace {
using Json = nlohmann::json;
const Json &Catalog() {
    static const Json catalog = Json::parse(kBalancePresets);
    return catalog;
}

struct Field {
    const char *key, *label;
    std::variant<bool Rules::*, int Rules::*> member;
    int low = 0, high = 1, step = 1;
    const char *suffix = "";

    bool Valid(const Json &value) const {
        if (std::holds_alternative<bool Rules::*>(member)) return value.is_boolean();
        if (!value.is_number_integer() || (value.is_number_unsigned() && value.get<uint64_t>() > uint64_t(high))
            || value < low || value > high) return false;
        const auto &choices = Catalog().at("choices");
        return !choices.contains(key) || std::find(choices.at(key).begin(), choices.at(key).end(), value) != choices.at(key).end();
    }

    int Read(const Rules &rules) const {
        return std::visit([&](auto ptr) -> int { return rules.*ptr; }, member);
    }
    Json Next(const Rules &rules, int direction) const {
        if (std::holds_alternative<bool Rules::*>(member)) return !Read(rules);
        const auto &choices = Catalog().at("choices");
        if (choices.contains(key)) {
            const auto &list = choices.at(key);
            const auto n = int(list.size());
            const auto index = std::find(list.begin(), list.end(), Read(rules)) - list.begin();
            return list.at((index + direction + n) % n);
        }
        int next = Read(rules) + direction * step;
        return next < low ? high : next > high ? low : next;
    }
};

constexpr Field fields[] = {
    {"town_run_percent", "Town sprint", &Rules::town_run_percent, 0, 100, 5, "%"},
    {"auto_fishing", "Auto Fishing (L3)", &Rules::auto_fishing},
    {"easy_fishing", "Easy Fishing", &Rules::easy_fishing},
    {"fast_fishing", "Fast Fishing", &Rules::fast_fishing},
    {"fish_wait_rate", "Bait and lure speed", &Rules::fish_wait_rate, 1, 8, 1, "x"},
    {"fish_fight_rate", "Reeling speed", &Rules::fish_fight_rate, 1, 4, 1, "x"},
    {"fish_result_rate", "Catch speed", &Rules::fish_result_rate, 1, 4, 1, "x"},
    {"fp_percent", "Fishing points", &Rules::fp_percent, 50, 1000, 1, "%"},
    {"lure_multiplier", "Lure points", &Rules::lure_multiplier, 1, 4, 1, "x"},
    {"guaranteed_spheda", "Guaranteed Spheda", &Rules::guaranteed_spheda},
    {"spheda_revisit", "Spheda revisit", &Rules::spheda_revisit},
    {"fill_ideas", "Fill Idea Book", &Rules::fill_ideas},
    {"complete_scoops", "Complete scoops", &Rules::complete_scoops},
    {"abs_ground_seconds", "ABS lifetime", &Rules::abs_ground_seconds, 1, 60, 1, "s"},
    {"abs_growth_percent", "ABS growth", &Rules::abs_growth_percent, 0, 100, 1, "%"},
    {"abs_overflow", "Carry excess ABS", &Rules::abs_overflow},
    {"melee", "Wrenches and hammers", &Rules::melee},
    {"guns", "Gun balance", &Rules::guns},
    {"monica", "Monica's weapons", &Rules::monica},
    {"instant_cast", "Instant spells", &Rules::instant_cast},
    {"macho_sword", "Macho Sword", &Rules::macho_sword},
    {"aga_sword", "Aga's Sword", &Rules::aga_sword},
    {"aquarium", "Aquarium and races", &Rules::aquarium},
    {"companions", "Companion team", &Rules::companions},
    {"expeditions", "Expeditions", &Rules::expeditions},
    {"back_rooms", "Back rooms", &Rules::back_rooms},
    {"new_game_plus", "New Game Plus", &Rules::new_game_plus},
    {"train_shortcut", "World map train", &Rules::train_shortcut},
    {"perfect_dodge", "Perfect dodge", &Rules::perfect_dodge},
    {"qol_planner", "Weapon planner", &Rules::qol_planner},
    {"qol_repair", "Automatic repair", &Rules::qol_repair, 5, 50, 5, "%"},
    {"qol_tracker", "Dungeon checklist", &Rules::qol_tracker},
    {"qol_inventory", "Inventory organizer", &Rules::qol_inventory},
    {"qol_magnet", "Loot magnet", &Rules::qol_magnet, 2, 12, 1, "m"},
    {"qol_shopping", "Crafting shopping list", &Rules::qol_shopping},
    {"qol_photos", "Photo checklist", &Rules::qol_photos},
    {"qol_backups", "Autosave history", &Rules::qol_backups, 2, 10, 1, " slots"},
    {"qol_history", "Georama history", &Rules::qol_history},
    {"wrench_speed_percent", "Combo speed", &Rules::wrench_speed_percent, 100, 150, 5, "%"},
    {"skip_chest_scene", "Skip chest scene", &Rules::skip_chest_scene},
    {"qol_speed", "Faster animations", &Rules::qol_speed, 2, 4, 1, "x"},
    {"charge_armor", "Charge armor", &Rules::charge_armor},
};

struct Snapshot {
    Rules rules{"Original",100,2,50,false};
    std::map<std::string, std::string> sources;
    void Set(const Field &field, const Json &value, const std::string &source) {
        std::visit([&](auto ptr) {
            rules.*ptr = value.get<std::remove_reference_t<decltype(rules.*ptr)>>();
        }, field.member);
        sources[field.key] = source;
    }
};

struct Context {
    Json profile = Json::object();
    Overrides mounted;
    std::string party_provider;
    size_t revision = 0;
    bool safe = false;
};
Context &Current() {
    static Context ctx;
    return ctx;
}

const Json &Values(const Json &profile, const char *group, const std::string &name) {
    static const auto empty = Json::object();
    if (!profile.contains(group) || !profile.at(group).contains(name)) return empty;
    return profile.at(group).at(name);
}
bool Disabled(const Json &profile, const std::string &preset, const std::string &id) {
    const auto &off = Values(profile,"disabled_packages",preset);
    return off.contains(id) ? off.at(id) == true : id.starts_with("qol-");
}
std::vector<Package> Packages(const std::string &name, const Json &profile) {
    std::vector<Package> result;
    const auto &catalog = Catalog();
    Overrides seen;
    for (const auto *set : {"shared",name.c_str()}) {
        for (const auto &entry : catalog.at("playsets").at(set)) {
            const auto id = entry.get<std::string>();
            auto pkg = ParsePackage(catalog.at(id),id,seen);
            pkg.bundled = true;
            pkg.enabled = !Disabled(profile,name,id);
            if (id == "expeditions" && !Values(profile,"disabled_packages",name).contains(id))
                pkg.enabled = !Disabled(profile,name,"training");
            seen.insert(pkg.rules.begin(),pkg.rules.end());
            result.push_back(std::move(pkg));
        }
    }
    return result;
}

Snapshot Resolve(const Json &settings) {
    Snapshot result;
    const auto &ctx = Current();
    if (ctx.safe) return result;
    const auto &catalog = Catalog();
    const auto &sets = catalog.at("playsets");
    const auto fallback = catalog.at("default").get<std::string>();
    auto name = settings.value("preset", fallback);
    if (name == "shared" || !sets.contains(name)) name = fallback;
    result.rules.preset = name;
    Overrides values;
    std::set<std::string> disabled;
    for (auto &pkg : Packages(name,settings)) {
        if (pkg.enabled) values.merge(pkg.rules);
        else for (const auto &[key,row] : pkg.rules) disabled.insert(key);
    }
    const auto apply = [&](const Json &doc, const std::string &source, bool legacy) {
        if (!doc.is_object()) return;
        for (const auto &field : fields) {
            if (legacy && !catalog.at("choices").contains(field.key) && std::string_view(field.key) != "abs_overflow") continue;
            if (doc.contains(field.key) && field.Valid(doc.at(field.key)))
                result.Set(field, doc.at(field.key), source);
        }
    };
    for (const auto &field : fields) {
        if (const auto it = values.find(field.key); it != values.end())
            result.Set(field, it->second.value, it->second.source);
        if ((std::string_view(field.key) == "fast_fishing" ||
             std::string_view(field.key) == "guaranteed_spheda") &&
            settings.contains(field.key) && field.Valid(settings.at(field.key)))
            result.Set(field, settings.at(field.key), "Gameplay");
    }
    if (name == "Custom" && settings.contains("custom")) apply(settings.at("custom"), "Custom", true);
    if (settings.contains("georamod") && settings.at("georamod").contains(name))
        apply(settings.at("georamod").at(name), name + " overrides", false);
    // A migrated external provider replaces the embedded compatibility copy.
    // Preserve pre-migration playset defaults and explicit per-playset choices.
    for (const auto &field : fields) {
        const std::string_view key = field.key;
        if (!ctx.party_provider.empty() && (key=="companions" || key=="expeditions")) {
            const auto owner = ctx.mounted.find("expeditions");
            if (owner==ctx.mounted.end() || owner->second.source!=ctx.party_provider ||
                owner->second.table.is_null() || !ctx.mounted.contains("companions")) {
                result.Set(field,false,"Package disabled");
                continue;
            }
            const auto &saved = Values(settings,"package_settings",ctx.party_provider);
            const auto &overrides = Values(settings,"georamod",name);
            if (!saved.contains(field.key) && (disabled.contains(field.key) || !values.contains(field.key) ||
                                                overrides.contains(field.key))) {
                if (disabled.contains(field.key)) result.Set(field,false,"Disabled");
                continue;
            }
        }
        if (auto it = ctx.mounted.find(field.key); it != ctx.mounted.end()) {
            const auto &saved = Values(settings,"package_settings",it->second.source);
            const auto &value = saved.contains(field.key) && field.Valid(saved.at(field.key))
                ? saved.at(field.key) : it->second.value;
            result.Set(field, value, it->second.source);
        } else if (disabled.contains(field.key)) {
            const int base = field.Read(Snapshot{}.rules);
            result.Set(field, std::holds_alternative<bool Rules::*>(field.member) ? Json(bool(base)) : Json(base), "Disabled");
        }
    }
    return result;
}

Snapshot &Active() {
    static Snapshot active = Resolve(Json::object());
    return active;
}

bool Commit(Json doc) {
    auto next = Resolve(doc);
    if (!dc2::profile::WriteObject(dc2::profile::Root() / "balance.json", doc)) return false;
    Current().profile = std::move(doc);
    Active() = std::move(next);
    return true;
}
} // namespace

namespace {
void Require(bool ok, const std::string &what) {
    if (!ok) throw std::runtime_error("Invalid " + what);
}
void Keys(const Json &doc, std::initializer_list<std::string_view> keys) {
    Require(doc.is_object(), "object");
    for (const auto &[k, v] : doc.items())
        Require(std::ranges::find(keys, k) != keys.end(), "field " + k);
}
int Number(const Json &v, int lo, int hi) {
    Require(v.is_number_integer() && (!v.is_number_unsigned() || v.get<uint64_t>() <= uint64_t(hi)) &&
            v >= lo && v <= hi, "table value");
    return v.get<int>();
}
void ValidateTable(std::string_view key, const Json &table) {
    if (key == "macho_sword" || key == "aga_sword") {
        Keys(table, {"target", "sources"});
        const int target = key == "macho_sword" ? dc2::weapon_id::MachoSword : dc2::weapon_id::AgaSword;
        Require(Number(table.at("target"), 1, 9999) == target, "route target");
        const auto &sources = table.at("sources");
        Require(sources.is_array() && !sources.empty(), "route sources");
        for (const auto &source : sources)
            Require(Number(source, 1, 9999) != target, "self route");
        return;
    }
    if (key == "melee") {
        Keys(table, {"branches","requirements"});
        const auto &caps = table.at("requirements");
        Require(caps.is_object(), "requirements");
        for (const auto &[id, stats] : caps.items()) {
            Require(!id.empty() && id.size() <= 4 && id.find_first_not_of("0123456789") == id.npos &&
                    id.front() != '0', "requirement id");
            Keys(stats, {"attack","flame","chill","lightning","cyclone","smash","exorcism","beast","scale"});
            for (const auto &cap : stats) Number(cap,1,999);
        }
    }
    const auto &rows = key == "melee" ? table.at("branches") : table;
    Require(rows.is_array(), "weapon list");
    std::set<int> seen;
    auto item = [&](const Json &id) { Require(seen.insert(Number(id,1,9999)).second,"duplicate weapon"); };
    for (const auto &row : rows) {
        if (key == "guns") {
            Keys(row, {"item","interval","recovery","attack_percent","wear_percent","soft_cap","excess_divisor"});
            item(row.at("item"));
            if (row.contains("interval")) {
                const auto &v = row.at("interval");
                Require(v.is_number() && v >= 1 && v <= 600, "gun interval");
            }
            if (row.contains("recovery")) Number(row.at("recovery"),0,600);
        } else {
            Keys(row, {"items","attack_percent","wear_percent","soft_cap","excess_divisor"});
            Require(row.at("items").is_array() && !row.at("items").empty(), "weapon ids");
            for (const auto &id : row.at("items")) item(id);
        }
        Number(row.at("attack_percent"),1,500);
        Number(row.at("wear_percent"),1,500);
        if (row.contains("soft_cap")) Number(row.at("soft_cap"),1,999);
        if (row.contains("excess_divisor")) Number(row.at("excess_divisor"),1,100);
    }
}
} // namespace

Package ParseMetadata(const Json &meta) {
    Package pkg;
    Keys(meta, {"id","name","author","version","description","tags"});
    auto text = [](const Json &v, size_t limit) {
        auto str = v.get<std::string>();
        Require(!str.empty() && str.size() <= limit &&
            std::ranges::none_of(str, [](unsigned char c){return c < 32;}), "package text");
        return str;
    };
    pkg.id = text(meta.at("id"),64);
    Require(pkg.id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-") == pkg.id.npos, "package id");
    pkg.title = text(meta.at("name"),80);
    pkg.author = text(meta.at("author"),64);
    pkg.version = text(meta.at("version"),24);
    pkg.description = text(meta.at("description"),512);
    if (meta.contains("tags")) {
        const auto &tags = meta.at("tags");
        Require(tags.is_array() && tags.size() <= 8, "tags");
        for (const auto &tag : tags) pkg.tags.push_back(text(tag,24));
    }
    return pkg;
}

Package ParsePackage(const Json &doc, const std::string &source, const Overrides &previous) {
    Keys(doc, {"schema_version","metadata","rules","party","balance","build-up","enemies","placements","items","world"});
    Number(doc.at("schema_version"),1,1);
    Package pkg;
    if (doc.contains("metadata")) pkg = ParseMetadata(doc.at("metadata"));
    else pkg.title = source;
    pkg.source = source;
    Require(doc.contains("rules") || doc.contains("enemies") || doc.contains("items") || doc.contains("world"), "empty gameplay document");
    if (doc.contains("rules")) {
        const auto &rules = doc.at("rules");
        Require(rules.is_object() && !rules.empty(),"gameplay rules");
        for (const auto &[key,value] : rules.items()) {
            auto it = std::ranges::find(fields,key,&Field::key);
            Require(it != std::end(fields) && it->Valid(value), "gameplay rule " + key);
            if (auto owner = previous.find(key); owner != previous.end())
                throw std::runtime_error(key + " already supplied by " + owner->second.source);
            pkg.rules.emplace(key,Override{value,source,{}});
        }
    }
    if (doc.contains("party")) {
        Require(pkg.rules.contains("companions") && pkg.rules.contains("expeditions"),"party rules");
        const auto &party = doc.at("party");
        Keys(party, {"abi","policy","name","weights","coordinates","jobs","dialogue"});
        Number(party.at("abi"),1,1);
        auto text = [](const Json &v, size_t limit, bool multiline = false) {
            const auto &str = v.get_ref<const std::string &>();
            Require(!str.empty() && str.size() <= limit && std::ranges::none_of(str,
                [=](unsigned char c){return c < 32 && !(multiline && c == '\n');}), "party text");
        };
        text(party.at("name"),32);
        text(party.at("policy"),64);
        auto numbers = [&](const char *key,int length,int low,int high) {
            const auto &values = party.at(key);
            Require(values.is_array() && values.size()==size_t(length),key);
            for (auto &v : values) Number(v,low,high);
        };
        numbers("weights",5,1,1000);
        numbers("coordinates",6,-50000,50000);
        const auto &base = Catalog().at("expeditions").at("party");
        const auto &rows = party.at("jobs");
        Require(rows.is_array() && rows.size()==45,"party jobs");
        int id = 0;
        for (const auto &row : rows) {
            Keys(row,{"id","name","floors","rewards"});
            Number(row.at("id"),id,id);
            text(row.at("name"),48);
            Number(row.at("floors"),id<3?0:1,id<3?0:255);
            auto &options = row.at("rewards");
            Require(options.is_array() && options.size()==base.at("jobs")[id].at("rewards").size(),"job choices");
            for (const auto &reward : options) {
                Keys(reward,{"label","item","quantity"});
                text(reward.at("label"),48);
                // Only allow already supported stackable expedition items.
                const int item = Number(reward.at("item"),1,9999);
                Require(std::ranges::any_of(base.at("jobs"),[&](const Json &job) {
                    return std::ranges::any_of(job.at("rewards"),[&](const Json &r){return r.at("item")==item;});
                }),"unsupported expedition item");
                Number(reward.at("quantity"),1,99);
            }
            ++id;
        }
        const auto &dialogue = party.at("dialogue");
        Require(dialogue.is_object() && dialogue.size()==base.at("dialogue").size(),"dialogue");
        for (const auto &[key,row] : dialogue.items()) {
            Require(base.at("dialogue").contains(key),"dialogue key");
            Keys(row,{"pose","text"});
            text(row.at("text"),192,true);
            text(row.at("pose"),24);
        }
        pkg.rules.at("expeditions").table = party;
    }
    auto attach = [&](const std::string &key, const Json &table) {
        Require(pkg.rules.contains(key), "table without rule " + key);
        ValidateTable(key,table);
        pkg.rules.at(key).table = table;
    };
    if (doc.contains("balance")) {
        const auto &table = doc.at("balance");
        Keys(table, {"enhanced_guns","enhanced_melee","enhanced_monica"});
        for (const auto &[name,rows] : table.items()) attach(name.substr(9),rows);
    }
    if (doc.contains("build-up")) {
        const auto &route = doc.at("build-up");
        attach(route.at("target") == dc2::weapon_id::MachoSword ? "macho_sword" : "aga_sword", route);
    }
    return pkg;
}

std::vector<Package> Defaults() {
    auto result = Packages(Get().preset, Current().profile);
    if (!Current().party_provider.empty())
        std::erase_if(result,[](const Package &pkg){return pkg.source == "expeditions";});
    return result;
}

const Json &PartyDefinition() {
    const auto &packs = Current().mounted;
    auto it = packs.find("expeditions");
    if (it != packs.end() && !it->second.table.is_null()) return it->second.table;
    return Catalog().at("expeditions").at("party");
}
std::vector<unsigned char> PartyModule() {
    const auto &packs = Current().mounted;
    auto it = packs.find("expeditions");
    if (it != packs.end()) return it->second.module;
    return {};
}
size_t PartyRevision() { return Current().revision; }

void Control::Change(int direction) {
    if (!locked.empty()) return;
    if (toggle) value = !value;
    else if (!choices.empty()) {
        auto n = int(choices.size());
        auto at = std::ranges::find(choices,value) - choices.begin();
        value = choices[(at+n+direction)%n];
    } else {
        value += direction * step;
        if (value > maximum) value = minimum;
        if (value < minimum) value = maximum;
    }
}
std::string Control::Text() const {
    if (toggle) return value ? "On" : "Off";
    return std::to_string(value) + suffix;
}

std::vector<Control> Controls(const Package &pkg) {
    std::vector<Control> rows;
    const auto &choices = Catalog().at("choices");
    const auto &ctx = Current();
    const auto &saved = Values(ctx.profile,pkg.bundled ? "georamod" : "package_settings",
                               pkg.bundled ? Get().preset : pkg.source);
    for (const auto &f : fields) {
        auto it = pkg.rules.find(f.key);
        if (it == pkg.rules.end()) continue;
        bool toggle = std::holds_alternative<bool Rules::*>(f.member);
        auto number = [toggle](const Json &v) -> int { return toggle ? int(v.get<bool>()) : v.get<int>(); };
        int initial = number(it->second.value);
        Control c{f.key,f.label,f.suffix,{},initial,initial,f.low,f.high,f.step,toggle,{}};
        if (choices.contains(f.key)) c.choices = choices.at(f.key).get<std::vector<int>>();
        if (saved.contains(f.key) && f.Valid(saved.at(f.key))) c.value = number(saved.at(f.key));
        else if (!pkg.bundled && pkg.source==ctx.party_provider && ctx.mounted.contains(f.key))
            c.value = f.Read(Get());
        if (ctx.safe) c.locked = "Safe mode";
        else if (pkg.bundled) {
            if (auto owner = ctx.mounted.find(f.key); owner != ctx.mounted.end()) c.locked = owner->second.source;
            else if (pkg.enabled) c.value = f.Read(Get());
        }
        rows.push_back(std::move(c));
    }
    return rows;
}

bool SaveControls(const Package &pkg, const std::vector<Control> &controls) {
    if (Current().safe) return false;
    auto doc = dc2::profile::ReadObject(dc2::profile::Root() / "balance.json");
    if (!doc || *doc != Current().profile) return false;
    const auto before = Controls(pkg);
    if (before.size() != controls.size()) return false;
    try {
        if (pkg.bundled)
            (*doc)["disabled_packages"][Get().preset][pkg.source] = !pkg.enabled;
        for (size_t i = 0; i < controls.size(); ++i) {
            const auto &row = before[i];
            if (row.key != controls[i].key) return false;
            if (!row.locked.empty() || row.value == controls[i].value) continue;
            auto field = std::ranges::find(fields,row.key,&Field::key);
            Json value = row.toggle ? Json(bool(controls[i].value)) : Json(controls[i].value);
            if (!field->Valid(value)) return false;
            (*doc)[pkg.bundled ? "georamod" : "package_settings"]
                  [pkg.bundled ? Get().preset : pkg.source][row.key] = value;
        }
        return Commit(std::move(*doc));
    } catch (const Json::exception &) { return false; }
}
void PublishRules(Overrides rules, bool safe, std::string provider) {
    auto &ctx = Current();
    ctx.mounted = std::move(rules);
    ctx.party_provider = std::move(provider);
    ++ctx.revision;
    ctx.safe = safe;
    Active() = Resolve(ctx.profile);
    if (!ctx.safe && !ctx.mounted.empty() && std::getenv("DC2_TRACE_BALANCE"))
        std::fprintf(stderr,"balance: mounted %zu external rules, effective FP=%d%%\n",ctx.mounted.size(),Get().fp_percent);
}

const Rules &Get() { return Active().rules; }

namespace {
const Json &Table(const std::string &key) {
    const auto &mounted = Current().mounted;
    auto row = mounted.find(key);
    if (row != mounted.end() && !row->second.table.is_null()) return row->second.table;
    return Catalog().at("weapons").at("balance").at("enhanced_" + key);
}
// Reindex only at publication, never in the weapon hot path.
template<class Build>
const auto &Cached(Build build) {
    static size_t revision = size_t(-1);
    static decltype(build()) result;
    if (revision != Current().revision) {
        result = build();
        revision = Current().revision;
    }
    return result;
}
}
const std::vector<int> &RouteSources(int target) {
    const auto &routes = Cached([] {
        std::map<int, std::vector<int>> result;
        for (const auto *id : {"macho-sword", "aga-sword"}) {
            const auto it = Current().mounted.find(std::string_view(id) == "aga-sword" ? "aga_sword" : "macho_sword");
            const auto &recipe = it != Current().mounted.end() && !it->second.table.is_null()
                ? it->second.table : Catalog().at(id).at("build-up");
            auto &sources = result[recipe.at("target").get<int>()];
            for (int source : recipe.at("sources"))
                if (std::ranges::find(sources, source) == sources.end()) sources.push_back(source);
        }
        return result;
    });
    return routes.at(target);
}

bool AcquisitionAllowed(int source, int target) {
    using namespace dc2::weapon_id;
    if (target != MachoSword && target != AgaSword) return true;
    if (!(target == MachoSword ? Get().macho_sword : Get().aga_sword)) return false;
    const auto &sources = RouteSources(target);
    return std::ranges::find(sources, source) != sources.end();
}

std::vector<Option> Options() {
    const auto &active = Active();
    std::vector<Option> rows;
    for (const auto &field : fields) {
        const auto value = field.Read(active.rules);
        auto text = std::holds_alternative<bool Rules::*>(field.member)
            ? std::string(value ? "On" : "Off") : std::to_string(value) + field.suffix;
        const auto it = active.sources.find(field.key);
        rows.push_back({std::string(field.label) + "     " + text,
                        it == active.sources.end() ? "Base game" : it->second,
                        Current().safe || Current().mounted.contains(field.key)});
    }
    return rows;
}

bool StepOption(size_t index, int direction) {
    if (!direction || index > std::size(fields) || Current().safe) return false;
    auto doc = dc2::profile::ReadObject(dc2::profile::Root() / "balance.json");
    if (!doc) return false;
    try {
        const auto &rules = Get();
        auto &group = (*doc)["georamod"][rules.preset];
        if (!group.is_null() && !group.is_object()) return false;
        if (index == std::size(fields)) {
            (*doc)["georamod"].erase(rules.preset);
        } else {
            const auto &field = fields[index];
            if (Current().mounted.contains(field.key)) return false;
            group[field.key] = field.Next(rules, direction > 0 ? 1 : -1);
        }
        return Commit(std::move(*doc));
    } catch (const Json::exception &) { return false; }
}

int WeaponModifiers::Attack(int raw) const {
    if (raw <= 0 || (attack_percent == 100 && excess_divisor == 1)) return raw;
    const int effective = std::min(raw, soft_cap) + std::max(0, raw - soft_cap) / excess_divisor;
    return (effective * attack_percent + 50) / 100;
}

Gun GunFor(int item) {
    if (!Get().guns) return {};
    const auto &guns = Cached([] {
        std::unordered_map<int, Gun> rows{};
        for (const auto &rule : Table("guns")) {
            rows[rule.at("item").get<int>()] = {
                {rule.at("attack_percent").get<int>(), rule.at("wear_percent").get<int>(),
                 rule.value("soft_cap", 999), rule.value("excess_divisor", 1)},
                rule.value("interval", 0.0f), rule.value("recovery", -1)};
        }
        return rows;
    });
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
    if (!Get().melee) return {};
    const auto &branches = Cached([] { return WeaponTable(Table("melee").at("branches")); });
    const auto it = branches.find(item);
    if (it == branches.end()) return {};
    return it->second;
}

WeaponModifiers MonicaFor(int item) {
    if (!Get().monica) return {};
    const auto &branches = Cached([] { return WeaponTable(Table("monica")); });
    const auto it = branches.find(item);
    if (it == branches.end()) return {};
    return it->second;
}

int BuildUpMinimum(int target, int stat, int base) {
    const int retail = (base * 9 + 9) / 10;
    if (!Get().melee) return retail;
    const auto &caps = Cached([] {
        constexpr const char *names[] = {"attack", "flame", "chill", "lightning", "cyclone",
                                          "smash", "exorcism", "beast", "scale"};
        std::unordered_map<int, std::array<int, 9>> rows{};
        for (const auto &[id, limits] : Table("melee").at("requirements").items()) {
            auto &row = rows[std::stoi(id)];
            for (size_t i = 0; i < row.size(); ++i) row[i] = limits.value(names[i], 0);
        }
        return rows;
    });
    const auto found = caps.find(target);
    if (found == caps.end() || stat < 0 || stat >= 9) return retail;
    const int cap = found->second[stat];
    return cap > 0 ? std::min(retail, cap) : retail;
}

void Load(const std::filesystem::path &profile) {
    const auto settings = dc2::profile::ReadObject(profile / "balance.json");
    try {
        Current().profile = settings.value_or(Json::object());
        Active() = Resolve(Current().profile);
    } catch (const Json::exception &) {
        std::fprintf(stderr, "balance: invalid balance.json, using defaults\n");
        Current().profile = Json::object();
        Active() = Resolve(Current().profile);
    }
    if (!std::getenv("DC2_TRACE_BALANCE")) return;
    const auto &r = Get();
    const int active = int(r.qol_repair > 0) + int(r.qol_magnet > 0) + int(r.qol_speed > 0) +
        int(r.qol_backups > 0) + r.qol_planner + r.qol_tracker + r.qol_inventory +
        r.qol_shopping + r.qol_photos + r.qol_history + r.skip_chest_scene + int(r.wrench_speed_percent > 100);
    std::fprintf(stderr, "GeoraMod: %d QoL modules active\n", active);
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
    if (!direction || balance::Current().safe) return false;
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
        const auto rules = balance::Resolve(doc).rules;
        static constexpr const char *keys[] = {"", "fp_percent", "lure_multiplier", "abs_growth_percent",
                                               "abs_overflow", "fast_fishing", "guaranteed_spheda"};
        const auto *key = keys[static_cast<size_t>(field)];
        if (balance::Current().mounted.contains(key)) return false;
        if (*key && doc.contains("georamod") && doc.at("georamod").contains(rules.preset))
            doc["georamod"][rules.preset].erase(key);
        if (field == BalanceField::Preset) {
            static const std::array<std::string, 4> presets{"Enhanced", "Original", "Hardcore", "Custom"};
            const auto next = step(presets, rules.preset);
            if (next == "Custom" && !doc.contains("custom")) {
                const auto base = catalog.at("playsets").at(rules.preset).front().get<std::string>();
                doc["custom"] = catalog.at(base).at("rules");
            }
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
        return balance::Commit(std::move(doc));
    } catch (const nlohmann::json::exception &) {
        return false;
    }
}
