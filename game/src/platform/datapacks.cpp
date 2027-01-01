#include "platform/georamod_rules.hpp"
#include "party_module.hpp"
#include "platform/datapacks.hpp"
#include "audio/mod_cues.hpp"
#include "platform/pack_manager.hpp"
#include "platform/asset_catalog.hpp"
#include "platform/gameplay_definitions.hpp"
#include "platform/item_definitions.hpp"
#include <set>
#include <tuple>
#include "platform/jobs.hpp"
#include "platform/mod_api.hpp"
#include "platform/texture_report.hpp"

#include <nlohmann/json.hpp>
#include "gamedata.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <format>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <iomanip>
#include <sstream>
#include "platform/files.hpp"
#include <mutex>
#include <ranges>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "kazarov_bridge/rust/lib.h"
#include "stb_image.h"

#include "log/log.hpp"
#include "platform/archive_mount.hpp"
#include "crash/mod_snapshot.hpp"
#include "platform/paths.hpp"

#include "platform/world_packs.hpp"
namespace dc2::mods {
namespace {
using Json = nlohmann::json;

bool ValidName(const std::string &id) {
    return !id.empty() && id.size() <= 64 && id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-") == std::string::npos;
}

Module Parse(const Json &j, const std::vector<Module> &loaded) {
    if (!j.is_object() || !j.at("api").is_number_integer() || j.at("api") != ApiVersion)
        throw std::runtime_error("unsupported native mod API");
    const auto id = j.at("id").get<std::string>();
    const auto &version = j.at("version");
    if (!ValidName(id) || !version.is_number_integer() || version <= 0 || version > 2147483647 ||
        std::ranges::any_of(loaded, [&](const Module &m) { return m.id == id; }))
        throw std::runtime_error("invalid or duplicate module identity");
    if (j.contains("requires")) {
        const auto &deps = j.at("requires");
        if (!deps.is_object()) throw std::runtime_error("requires must map module IDs to minimum versions");
        for (const auto &[name, minimum] : deps.items()) {
            if (!ValidName(name) || !minimum.is_number_integer() || minimum <= 0 || minimum > 2147483647)
                throw std::runtime_error("invalid dependency " + name);
            const auto provider = std::ranges::find(loaded, name, &Module::id);
            const auto required = minimum.get<int>();
            if (provider == loaded.end())
                throw std::runtime_error(std::format("dependency {} v{}+ must be enabled and loaded before {}", name, required, id));
            if (provider->version < required)
                throw std::runtime_error(std::format("dependency {} requires v{}+, found v{}", name, required, provider->version));
        }
    }
    const auto name = j.at("counter").get<std::string>();
    if (!ValidName(name) || j.at("capability") != "event_counter")
        throw std::runtime_error("unsupported module capability or counter");
    const auto &event = j.at("event");
    using events::Kind;
    for (const auto &[key, kind] : {std::pair{"floor_clear", Kind::FloorClear},
             {"monster_defeated", Kind::MonsterDefeated}, {"expedition_collected", Kind::ExpeditionCollected},
             {"spheda_win", Kind::SphedaWin}, {"weapon_level", Kind::WeaponLevel}}) {
        if (event == key) return {id, version.get<int>(), kind, name};
    }
    throw std::runtime_error("unknown gameplay event");
}
} // namespace

void Restore(const std::string &progress) {
    packs::Restore(progress);
    if (modules.empty()) return;
    const auto root = Json::parse(progress, nullptr, false);
    for (auto &mod : modules) {
        mod.count = 0;
        mod.writable = root.is_object();
        if (!root.contains("mods")) continue;
        const auto &entries = root.at("mods");
        mod.writable = entries.is_object();
        if (!entries.contains(mod.id)) continue;
        const auto &entry = entries.at(mod.id);
        mod.writable = entry.is_object() && entry.contains("version") && entry.at("version") == mod.version &&
                       entry.contains("data") && entry.at("data").is_object();
        if (!mod.writable || !entry.at("data").contains(mod.counter)) continue;
        const auto &value = entry.at("data").at(mod.counter);
        mod.writable = value.is_number_unsigned();
        if (mod.writable) mod.count = value.get<std::uint64_t>();
    }
}

std::string Snapshot(const std::string &input) {
    const auto progress = packs::Snapshot(input);
    if (modules.empty()) return progress;
    auto root = Json::parse(progress);
    if (!root.is_object() || (root.contains("mods") && !root.at("mods").is_object())) return progress;
    for (const auto &mod : modules) {
        if (!mod.writable) continue;
        auto &entries = root["mods"];
        if (!entries.contains(mod.id)) entries[mod.id] = {{"version", mod.version}, {"data", Json::object()}};
        auto &entry = entries[mod.id];
        if (entry.contains("version") && entry.at("version") == mod.version &&
            entry.contains("data") && entry.at("data").is_object())
            entry["data"][mod.counter] = mod.count;
    }
    return root.dump();
}
} // namespace dc2::mods

namespace dc2::content {
namespace {
using Json = nlohmann::json;
struct Placement {
    std::string enemy;
    int every;
};
struct Definitions {
    packs::Registry world;
    Items items;
    std::set<std::string> item_keys;
    balance::Overrides rules;
    std::map<std::string, EnemyDefinition> enemies;
    std::map<std::tuple<int, int, int>, Placement> placements;
};
Definitions active;

void Keys(const Json &obj, std::initializer_list<std::string_view> allowed) {
    if (!obj.is_object()) throw std::runtime_error("expected gameplay object");
    for (const auto &[key, value] : obj.items()) {
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end())
            throw std::runtime_error("unknown gameplay field " + key);
    }
}

int Number(const Json &obj, const char *field, int low, int high) {
    const auto &n = obj.at(field);
    if (!n.is_number_integer() || (n.is_number_unsigned() && n.get<std::uint64_t>() > static_cast<std::uint64_t>(high)) ||
        n < low || n > high)
        throw std::runtime_error(std::string("invalid gameplay value for ") + field);
    return n.get<int>();
}

std::string Id(const Json &value) {
    const auto id = value.get<std::string>();
    if (id.empty() || id.size() > 96 || id.front() < 'a' || id.front() > 'z' ||
        id.find('.') == std::string::npos || id.back() == '.' || id.find("..") != std::string::npos ||
        id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-") != std::string::npos)
        throw std::runtime_error("expected namespaced gameplay ID");
    return id;
}

enemy::Behavior ParseBehavior(const Json &spec) {
    using enemy::Motion;
    static const std::map<std::string, Motion> motions{
        {"native", Motion::Native}, {"hold", Motion::Hold}, {"pursue", Motion::Pursue},
        {"retreat", Motion::Retreat}, {"strafe_left", Motion::Left}, {"strafe_right", Motion::Right}};
    Keys(spec, {"range", "hp_percent", "steps"});
    enemy::Behavior plan;
    if (spec.contains("range")) plan.range = Number(spec, "range", 1, 10000);
    if (spec.contains("hp_percent")) plan.hpPercent = Number(spec, "hp_percent", 1, 100);
    const auto &steps = spec.at("steps");
    if (!steps.is_array() || steps.empty() || steps.size() > 8)
        throw std::runtime_error("enemy behavior requires 1 to 8 steps");
    for (const auto &step : steps) {
        Keys(step, {"motion", "ticks", "speed"});
        const auto it = motions.find(step.at("motion").get<std::string>());
        if (it == motions.end()) throw std::runtime_error("unknown enemy motion");
        const bool moves = it->second != Motion::Native && it->second != Motion::Hold;
        if (moves != step.contains("speed")) throw std::runtime_error("expected speed only for moving steps");
        plan.steps.push_back({it->second, Number(step, "ticks", 1, 3600), moves ? Number(step, "speed", 1, 8) : 0});
    }
    return plan;
}

// Stage each pack as a transaction. Parents may be forward references or
// earlier accepted definitions. Never let an invalid pack reserve a name.
Definitions ParseGameplay(const Json &root, const Definitions &previous, const std::string &source, std::string &identity) {
    auto package = balance::ParsePackage(root,source,previous.rules);
    if (!package.id.empty()) identity = package.id + "@" + package.version;
    Definitions result;
    if (root.contains("world")) result.world = packs::Parse(root.at("world"),package.id,previous.world);
    if (root.contains("items")) {
        const auto &items = root.at("items");
        if (package.id.empty() || !items.is_array() || items.empty())
            throw std::runtime_error("items require package metadata and a nonempty array");
        for (const auto &row : items) {
            Keys(row, {"id","key","name","base","starter","attack","whp","defense","energy","abs","value","build_up"});
            const int id = Number(row, "id", 1024, 32767);
            const auto key = row.at("key").get<std::string>();
            ItemDefinition def;
            def.key = package.id + ":" + key;
            def.name = row.at("name").get<std::string>();
            if (key.empty() || key.size() > 48 || key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-") != key.npos ||
                def.name.empty() || def.name.size() > 31 ||
                std::ranges::any_of(def.name, [](unsigned char c){ return c < 32 || c == 127 || c == '%'; }))
                throw std::runtime_error("invalid item key or display name");
            if (previous.item_keys.contains(def.key) || !result.item_keys.emplace(def.key).second)
                throw std::runtime_error("duplicate item key " + def.key);
            def.base = Number(row, "base", 1, 430);
            const int type = catalog::TemplateType(def.base);
            const bool weapon = type >= ITEM_DATA_MAX_MELEE && type <= ITEM_DATA_MONICA_MAGIC;
            const bool gear = type >= ITEM_DATA_MAX_CLOTHES && type <= ITEM_DATA_MONICA_BOOTS;
            const bool part = type >= ITEM_DATA_ROBO_BODY && type <= ITEM_DATA_ROBO_ENERGY_PACK;
            const bool usable = type == ITEM_DATA_RECOVERY || type == ITEM_DATA_THROWING ||
                                type == ITEM_DATA_POWDER || type == ITEM_DATA_GEORAMA_MATERIAL;
            if (!weapon && !gear && !part && !usable)
                throw std::runtime_error("unsupported item template " + std::to_string(def.base));
            auto stat = [&](const char *field, bool allowed, int min, int max) -> std::optional<int> {
                if (!row.contains(field)) return {};
                if (!allowed) throw std::runtime_error(def.key + ": incompatible " + field);
                return Number(row, field, min, max);
            };
            def.starter = stat("starter", true, 1, usable ? 99 : 1).value_or(0);
            def.attack = stat("attack", weapon || type == ITEM_DATA_ROBO_ARM, 1, 999);
            def.whp = stat("whp", weapon || type == ITEM_DATA_ROBO_ARM, 1, 999);
            def.abs = stat("abs", weapon, 1, 9999);
            def.defense = stat("defense", gear || type == ITEM_DATA_ROBO_BODY, 0, 999);
            def.energy = stat("energy", type == ITEM_DATA_ROBO_ENERGY_PACK, 1, 9999);
            def.value = stat("value", usable, 0, 9999);
            if (row.contains("build_up")) {
                const auto &routes = row.at("build_up");
                if (!weapon || !routes.is_array() || routes.size() > 3)
                    throw std::runtime_error("expected up to three weapon routes");
                for (const auto &ref : routes) {
                    auto target = ref.get<std::string>();
                    const auto sep = target.find(':');
                    if (!sep || sep == target.npos || sep > 64 || target.size() <= sep + 1 ||
                        target.size() > sep + 49 || target.rfind(':') != sep ||
                        target.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-:") != target.npos ||
                        target == def.key || std::ranges::find(def.routes, target) != def.routes.end())
                        throw std::runtime_error("invalid Build Up target " + target);
                    def.routes.push_back(std::move(target));
                }
            }
            if (previous.items.contains(id) || !result.items.emplace(id, std::move(def)).second)
                throw std::runtime_error("duplicate item ID " + std::to_string(id));
        }
    }
    if (root.contains("rules")) {
        result.rules = std::move(package.rules);
    }
    if (!root.contains("enemies") && !root.contains("placements")) return result;
    const auto &rows = root.at("enemies");
    if (!rows.is_array() || rows.empty()) throw std::runtime_error("expected enemy definitions");
    std::map<std::string, const Json *> pending;
    for (const auto &row : rows) {
        Keys(row, {"id", "base", "extends", "name", "stats", "behavior"});
        const auto id = Id(row.at("id"));
        if (previous.enemies.contains(id) || !pending.emplace(id, &row).second)
            throw std::runtime_error("duplicate enemy ID " + id);
        if (row.contains("base") == row.contains("extends"))
            throw std::runtime_error(id + " requires exactly one base or extends");
    }
    // Walk parent chains iteratively so deep input cannot exhaust the C++ stack.
    while (!pending.empty()) {
        std::string id = pending.begin()->first;
        std::vector<std::pair<std::string, const Json *>> chain;
        EnemyDefinition def;
        for (;;) {
            if (auto it = previous.enemies.find(id); it != previous.enemies.end()) {
                def = it->second;
                break;
            }
            if (auto it = result.enemies.find(id); it != result.enemies.end()) {
                def = it->second;
                break;
            }
            auto it = pending.find(id);
            if (it == pending.end()) {
                const bool cycle = std::ranges::any_of(chain, [&](const auto &link) { return link.first == id; });
                throw std::runtime_error((cycle ? "enemy inheritance cycle at " : "unknown enemy parent ") + id);
            }
            const auto &row = *it->second;
            chain.emplace_back(id, &row);
            pending.erase(it);
            if (row.contains("base")) {
                def.base = Number(row, "base", 0, 32767);
                if (!RegularEnemy(def.base)) throw std::runtime_error("unknown or protected enemy base for " + id);
                break;
            }
            id = Id(row.at("extends"));
        }
        for (const auto &[key, ptr] : std::views::reverse(chain)) {
            const auto &row = *ptr;
            def.id = key;
            if (row.contains("behavior")) def.behavior = ParseBehavior(row.at("behavior"));
            if (row.contains("name")) {
                const auto name = row.at("name").get<std::string>();
                if (name.empty() || name.size() > 31 || name.find_first_not_of(
                    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 .'-") != std::string::npos ||
                    name.find_first_not_of(' ') == std::string::npos)
                    throw std::runtime_error("invalid enemy display name for " + key);
                def.name = name;
            }
            if (row.contains("stats")) {
                const auto &s = row.at("stats");
                Keys(s, {"hp", "attack", "defense", "abs", "gilda", "rage_hits", "rage_percent", "rage_duration"});
                if (s.contains("hp")) def.hp = Number(s, "hp", 1, 100000);
                if (s.contains("attack")) def.attack = Number(s, "attack", 0, 4095);
                if (s.contains("defense")) def.defense = Number(s, "defense", 0, 255);
                if (s.contains("abs")) def.abs_reward = Number(s, "abs", 0, 9999);
                if (s.contains("gilda")) def.gilda = Number(s, "gilda", 0, 9999);
                if (s.contains("rage_hits")) def.rage_hits = Number(s, "rage_hits", 1, 255);
                if (s.contains("rage_percent")) def.rage_percent = Number(s, "rage_percent", 100, 300);
                if (s.contains("rage_duration")) def.rage_duration = Number(s, "rage_duration", 1, 3600);
            }
            result.enemies.emplace(key, def);
        }
    }
    if (root.contains("placements")) {
        const auto &rules = root.at("placements");
        if (!rules.is_array()) throw std::runtime_error("expected placements array");
        for (const auto &rule : rules) {
            Keys(rule, {"enemy", "dungeon", "floor", "every"});
            const auto id = Id(rule.at("enemy"));
            auto it = result.enemies.find(id);
            if (it == result.enemies.end()) throw std::runtime_error("unknown local placement " + id);
            const int dungeon = Number(rule, "dungeon", 0, 6);
            const int floor = Number(rule, "floor", 0, 161);
            const int every = rule.contains("every") ? Number(rule, "every", 1, 65535) : 1;
            const auto key = std::tuple{dungeon, floor, it->second.base};
            if (previous.placements.contains(key) || !result.placements.emplace(key, Placement{id, every}).second)
                throw std::runtime_error("conflicting enemy placement " + id);
        }
    }
    return result;
}
} // namespace

const Items &MountedItems() { return active.items; }

std::optional<EnemyDefinition> FloorEnemy(int dungeon, int floor, int base, int occurrence) {
    auto it = active.placements.find({dungeon, floor, base});
    if (it == active.placements.end() || occurrence < 0 || occurrence % it->second.every != 0)
        return std::nullopt;
    return active.enemies.at(it->second.enemy);
}
} // namespace dc2::content

const dc2::packs::Registry &dc2::packs::Active() { return content::active.world; }

namespace dc2::assets {
namespace {
struct Entry {
    std::string kind;
    std::string path;
};
using Catalog = std::unordered_map<std::string, Entry>;
Catalog catalog;

// The compiler emits dependencies first. This also rules out cycles without recursion.
Catalog Parse(const std::shared_ptr<const vfs::Mount> &mount, const Catalog &previous,
              datapacks::manager::Review *review, const std::string &pack,
              std::unordered_set<std::string> &model_textures) {
    Catalog local;
    auto manifest = vfs::Find(mount, "chronicle.assets.json");
    if (!manifest) return local;
    std::vector<uint8_t> bytes;
    if (!datapacks::ReadFileBytes(manifest, bytes, 4 * 1024 * 1024))
        throw std::runtime_error("unreadable or oversized asset catalog");
    const auto root = nlohmann::json::parse(bytes);
    const auto &rows = root.at("assets");
    if (root.at("schema_version") != 1 || !rows.is_array() || rows.empty())
        throw std::runtime_error("invalid asset catalog");
    std::unordered_set<std::string> paths;
    for (const auto &row : rows) {
        const auto id = row.at("id").get<std::string>();
        const auto kind = row.at("kind").get<std::string>();
        const auto path = row.at("path").get<std::string>();
        const auto &deps = row.at("dependencies");
        if (id.empty() || id.size() > 128 || id.front() < 'a' || id.front() > 'z' ||
            id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-") != std::string::npos ||
            previous.contains(id) || local.contains(id))
            throw std::runtime_error("invalid or duplicate asset ID " + id);
        if (!deps.is_array() || (kind != "npc" && kind != "data" && kind != "texture" && kind != "model") ||
            (id == Coordinator && kind != "npc") || !vfs::SafeRelative(path) ||
            !paths.insert(vfs::FoldKey(path)).second || !vfs::Find(mount, path))
            throw std::runtime_error("invalid or missing asset " + id + " at " + path);
        for (const auto &dep : deps) {
            const auto name = dep.get<std::string>();
            if (review) review->dependencies.push_back({id + "   /   " + name,
                local.contains(name) ? "Ready" : "Missing or out of order",
                pack + "\n" + id + " needs " + name + " earlier in this catalog"});
            const auto dependency = local.find(name);
            if (dependency == local.end())
                throw std::runtime_error(id + " requires missing or out-of-order asset " + name);
            if (review && (kind == "npc" || kind == "model") && dependency->second.kind == "texture")
                model_textures.insert(vfs::FoldKey(dependency->second.path));
        }
        if (kind == "npc") {
            auto stem = path.substr(0, path.rfind('.'));
            auto linked = [&](const std::string &file) {
                return std::ranges::any_of(deps, [&](const auto &key) {
                    return local.at(key.template get<std::string>()).path == file;
                });
            };
            if (!path.ends_with(".gltf") || !linked(stem + ".game.json") ||
                !linked("gameplay/" + stem + ".character.json"))
                throw std::runtime_error("missing character metadata for " + id);
        }
        local.emplace(id, Entry{kind, path});
    }
    return local;
}
} // namespace

std::optional<std::string> Resolve(const std::string &id, const std::string &kind) {
    const auto it = catalog.find(id);
    if (it == catalog.end() || it->second.kind != kind) return std::nullopt;
    return it->second.path;
}
} // namespace dc2::assets

namespace datapacks {
namespace {

/**
 * Holds one enabled pack's mounted files.
 */
struct Pack {
    std::filesystem::path             location; /**< Pack folder or ZIP archive. */
    std::shared_ptr<const vfs::Mount> mount;    /**< Pack contents. */
    // Review only. A model in one pack must not hide an unmatched file in another.
    std::unordered_set<std::string> model_textures{};
};

/** Converted-data location given to Load. */
std::filesystem::path retail_root;
/** Mount holding the converted original data. */
std::shared_ptr<const vfs::Mount> base;
/** Enabled packs in increasing priority order. */
std::vector<Pack> packs;
/** Folded relative names mapped to every pack file replacing them, highest priority first. */
std::unordered_map<std::string, std::vector<vfs::Ref>> overrides;
/** Largest accepted physical texture extent on either axis. */
constexpr uint32_t kMaxDimension = 16384;
/** Maximum RGBA storage occupied by one decoded mip chain. */
constexpr uint64_t kMaxDecodedBytes = 256ull * 1024 * 1024;
/** Maximum compressed PNG size accepted before reading its contents. */
constexpr uint64_t kMaxFileBytes = 256ull * 1024 * 1024;
/** RGBA storage the decode cache keeps, least recently used first out. */
constexpr std::size_t kDecodeCacheBytes = 512ull * 1024 * 1024;


/**
 * One decoded catalog variant, kept so re-entering a texture copies it instead of re-decoding its PNGs,
 * which upscaled packs make slow enough to stall a frame.
 */
struct CachedDecode {
    std::shared_ptr<const DecodedTexture> texture;   /**< Immutable decoded pixels shared with readers. */
    std::size_t                           bytes = 0; /**< RGBA bytes counted against the cache budget. */
    std::list<std::string>::iterator      use;       /**< Position of this key in the recency list. */
};

/** Guards the decode cache, its recency list and byte total. */
std::mutex decode_mutex;
/** Cached decodes keyed by identity. */
std::unordered_map<std::string, CachedDecode> decode_cache;
/** Cache keys, most recently used first. */
std::list<std::string> decode_uses;
/** RGBA bytes currently held by the decode cache. */
std::size_t decode_cache_bytes = 0;

/** Guards the path memos and the stamp memo. */
std::mutex memo_mutex;
/** Candidates results per relative path for the current pack configuration. */
std::unordered_map<std::string, std::vector<vfs::Ref>> candidates_memo;
/** Host file stamps per display name while a StampScope is alive. */
std::unordered_map<std::string, std::string> stamp_memo;
/** Number of live StampScope objects. */
unsigned stamp_scopes = 0;

/**
 * Accumulates named load counters and logs them at exit.
 */
struct TraceCounters {
    std::mutex                                        mutex;  /**< Guards totals. */
    std::map<std::string, std::uint64_t, std::less<>> totals; /**< Counter totals sorted by name. */

    ~TraceCounters() {
        const std::scoped_lock lock(mutex);
        for (const auto &[name, total] : totals) {
            CT_LOG_INFO(Data, "texture-trace: {} = {}", name, static_cast<unsigned long long>(total));
        }
    }
};

/**
 * Returns the process-wide trace counters, constructed on first use.
 */
TraceCounters &Counters() {
    static TraceCounters counters;
    return counters;
}

void ClearDecodeCache() {
    const std::scoped_lock lock(decode_mutex);
    decode_cache.clear();
    decode_uses.clear();
    decode_cache_bytes = 0;
}

/**
 * Forgets every path memo so the next lookups observe the current pack configuration.
 */
void ClearMemos() {
    const std::scoped_lock lock(memo_mutex);
    candidates_memo.clear();
    stamp_memo.clear();
}

/**
 * Returns a cached decode and marks it most recently used, or null when it is not cached.
 */
std::shared_ptr<const DecodedTexture> CacheFind(const std::string &key) {
    const std::scoped_lock lock(decode_mutex);
    const auto             found = decode_cache.find(key);
    if (found == decode_cache.end()) {
        return nullptr;
    }
    decode_uses.splice(decode_uses.begin(), decode_uses, found->second.use);
    return found->second.texture;
}

/**
 * Reports whether a decode is cached without changing its recency.
 */
bool CacheContains(const std::string &key) {
    const std::scoped_lock lock(decode_mutex);
    return decode_cache.contains(key);
}

/**
 * Returns the RGBA bytes a decode would occupy in the cache, or zero when it is empty or too large to keep.
 */
std::size_t CacheBytes(const DecodedTexture &texture) {
    std::size_t bytes = 0;
    for (const auto &level : texture.levels) {
        bytes += level.size();
    }
    return bytes > kDecodeCacheBytes / 4 ? 0 : bytes;
}

/**
 * Stores a decode under its identity, evicting least recently used decodes to stay within the budget.
 */
void CacheInsert(const std::string &key, std::shared_ptr<const DecodedTexture> texture) {
    const std::size_t bytes = CacheBytes(*texture);
    if (bytes == 0) {
        return;
    }
    std::uint64_t          evictions = 0;
    const std::scoped_lock lock(decode_mutex);
    if (const auto found = decode_cache.find(key); found != decode_cache.end()) {
        decode_uses.splice(decode_uses.begin(), decode_uses, found->second.use);
        return;
    }
    while (decode_cache_bytes + bytes > kDecodeCacheBytes && !decode_uses.empty()) {
        const auto oldest = decode_cache.find(decode_uses.back());
        decode_cache_bytes -= oldest->second.bytes;
        decode_cache.erase(oldest);
        decode_uses.pop_back();
        ++evictions;
    }
    decode_uses.push_front(key);
    decode_cache.emplace(key, CachedDecode{.texture = std::move(texture), .bytes = bytes, .use = decode_uses.begin()});
    decode_cache_bytes += bytes;
    Trace("decode cache inserts");
    if (evictions) {
        Trace("decode cache evictions", evictions);
    }
}

/**
 * Returns a file's stamp; host files are queried once while a StampScope is alive and archive stamps are fixed.
 */
std::string FileStamp(const vfs::Ref &file, const std::string &name) {
    if (!vfs::HostPath(file)) {
        return vfs::Stamp(file);
    }
    {
        const std::scoped_lock lock(memo_mutex);
        if (stamp_scopes) {
            if (const auto found = stamp_memo.find(name); found != stamp_memo.end()) {
                Trace("stamp memo hits");
                return found->second;
            }
        }
    }
    auto                   stamp = vfs::Stamp(file);
    const std::scoped_lock lock(memo_mutex);
    if (stamp_scopes) {
        Trace("stamp memo misses");
        stamp_memo.insert_or_assign(name, stamp);
    }
    return stamp;
}

/**
 * Converts a filesystem path to UTF-8 for keys and diagnostics.
 */
std::string Display(const std::filesystem::path &path) {
    const auto utf8 = path.generic_u8string();
    return {utf8.begin(), utf8.end()};
}

/**
 * Returns the replacements of a folded name, highest priority first, or null when no pack replaces it.
 */
const std::vector<vfs::Ref> *Overrides(std::string_view relative) {
    if (overrides.empty()) {
        return nullptr;
    }
    const auto found = overrides.find(vfs::FoldKey(relative));
    return found == overrides.end() ? nullptr : &found->second;
}

/**
 * Mounts one load_order entry: an archive named by the entry or by the entry plus .zip, else a folder.
 */
// An enabled ZIP already has an immutable index. Reuse it across Home
// browsing and review, without extending its lifetime or caching loose files.
std::shared_ptr<const vfs::Mount> OpenPackArchive(const std::filesystem::path &path) {
    namespace fs = std::filesystem;
    struct Entry {
        fs::file_time_type time;
        uintmax_t size;
        std::weak_ptr<const vfs::Mount> mount;
    };
    static std::mutex guard;
    static std::map<fs::path,Entry> recent;
    const auto time = fs::last_write_time(path);
    const auto size = fs::file_size(path);
    {
        const std::scoped_lock lock(guard);
        auto it = recent.find(path);
        if (it != recent.end() && it->second.time == time && it->second.size == size)
            if (auto existing = it->second.mount.lock()) return existing;
    }
    auto mount = ArchiveMountOpen(path);
    if (fs::last_write_time(path) != time || fs::file_size(path) != size)
        throw std::runtime_error("Pack changed while opening. Try again.");
    const std::scoped_lock lock(guard);
    std::erase_if(recent, [](const auto &row) { return row.second.mount.expired(); });
    recent[path] = {time,size,mount};
    return mount;
}

std::optional<Pack> OpenFrom(const std::filesystem::path &directory, const std::filesystem::path &name) {
    std::error_code error;
    const auto      path = directory / name;
    if (vfs::FoldKey(Display(name)).ends_with(".zip") && std::filesystem::is_regular_file(path, error)) {
        return Pack{.location = path, .mount = OpenPackArchive(path)};
    }
    auto archive = path;
    archive += ".zip";
    if (std::filesystem::is_regular_file(archive, error)) {
        return Pack{.location = archive, .mount = OpenPackArchive(archive)};
    }
    if (std::filesystem::is_directory(path, error)) {
        return Pack{.location = path, .mount = vfs::OpenDirectory(path, true)};
    }
    return std::nullopt;
}

// The two folders share one order. An ambiguous name must never silently
// replace an approved package when a player installs a texture pack.
std::optional<Pack> OpenPack(const std::filesystem::path &directory, const std::filesystem::path &name) {
    auto mod = OpenFrom(directory, name);
    auto textures = OpenFrom(manager::TextureDirectory(directory), name);
    if (!textures) return mod;
    if (mod) throw std::runtime_error("Same pack name in GeoraMod and TexturePacks. Rename one.");
    for (size_t i = 0; i < textures->mount->Count(); ++i) {
        const auto key = vfs::FoldKey(textures->mount->Name(i));
        if (key!="preview.png" && (!key.starts_with("textures/") || !key.ends_with(".png")))
            throw std::runtime_error("Place mixed content packs in GeoraMod. TexturePacks accepts textures/*.png.");
    }
    return textures;
}

/**
 * Reports a rejected configuration or asset with its path.
 */
void Diagnostic(const std::filesystem::path &path, const std::string &message) {
    CT_LOG_WARN(Data, "datapacks: {}: {}", Display(path), message);
}

/**
 * Reports whether a catalog entry is an RGBA texture within the accepted dimensions.
 */
bool ValidRgbaEntry(const texture_catalog::Entry &entry) {
    return entry.type == "texture" && entry.bpp == 32 && entry.width > 0 && entry.height > 0 &&
           std::cmp_less_equal(entry.width, kMaxDimension) && std::cmp_less_equal(entry.height, kMaxDimension);
}

/**
 * Rounds a validated logical extent up to the retail GS canvas size.
 */
uint32_t PowerOfTwo(uint32_t value) {
    uint32_t result = 1;
    while (result < value) {
        result <<= 1;
    }
    return result;
}

/**
 * Checks physical texture dimensions and cumulative RGBA mip storage.
 */
bool ChainFits(uint32_t width, uint32_t height, std::size_t count) {
    if (!width || !height || width > kMaxDimension || height > kMaxDimension) {
        return false;
    }
    uint64_t total = 0;
    for (std::size_t mip = 0; mip < count; ++mip) {
        total += uint64_t{std::max(1u, width >> mip)} * std::max(1u, height >> mip) * 4;
    }
    return total <= kMaxDecodedBytes && total <= std::numeric_limits<std::size_t>::max();
}

} // namespace

namespace {
std::mutex report_mutex;
std::ofstream report;
std::unordered_set<std::string> reported;
}

std::vector<Replacement> manager::Uploaded() {
    const std::scoped_lock lock(report_mutex);
    std::vector<Replacement> result;
    for (const auto &key : reported) {
        const auto split = key.find('\0');
        result.push_back({key.substr(0, split), key.substr(split + 1)});
    }
    std::ranges::sort(result, [](const auto &a, const auto &b) {
        return std::tie(a.pack, a.path) < std::tie(b.pack, b.path);
    });
    return result;
}

void BeginTextureReport(const std::filesystem::path &root) {
    const std::scoped_lock lock(report_mutex);
    reported.clear();
    report = std::ofstream(root / "texture-uploads.jsonl", std::ios::trunc);
    if (report) report << "{\"session\":1}" << std::endl;
}

// Carry provenance through prefetch and cache hits. Only the renderer confirms uploads.
void TrackReplacement(DecodedTexture &image, const vfs::Ref &file) {
    if (file.mount() == base) return;
    for (const auto &pack : packs) {
        if (file.mount() != pack.mount) continue;
        auto name = Display(pack.location.filename());
        if (vfs::FoldKey(name).ends_with(".zip")) name.resize(name.size() - 4);
        image.replacements.push_back({std::move(name), file.Name()});
        return;
    }
}

void ReportUploads(std::span<const Replacement> replacements) {
    if (replacements.empty()) return;
    const std::scoped_lock lock(report_mutex);
    for (const auto &entry : replacements) {
        if (!reported.insert(entry.pack + '\0' + entry.path).second) continue;
        if (!report.is_open()) continue;
        report << nlohmann::json{{"pack", entry.pack}, {"path", entry.path}}
                      .dump(-1, ' ', false, nlohmann::json::error_handler_t::replace) << std::endl;
    }
}

bool DecodePng(std::span<const uint8_t> bytes, uint32_t &width, uint32_t &height, std::vector<uint8_t> &rgba,
               std::string &error) {
    if (bytes.size() < 33) {
        error = "expected a PNG image";
        return false;
    }
    const auto                             header = bytes.first<33>();
    constexpr std::array<unsigned char, 8> signature{137, 80, 78, 71, 13, 10, 26, 10};
    if (!std::equal(signature.begin(), signature.end(), header.begin()) ||
        header[8] || header[9] || header[10] || header[11] != 13 ||
        !std::equal(header.begin() + 12, header.begin() + 16, "IHDR") ||
        header[26] || header[27] || header[28] > 1) {
        error = "expected a PNG image";
        return false;
    }
    const auto word = [&](std::size_t offset) {
        return (uint32_t{header[offset]} << 24) | (uint32_t{header[offset + 1]} << 16) |
               (uint32_t{header[offset + 2]} << 8) | header[offset + 3];
    };
    width = word(16);
    height = word(20);
    if (!ChainFits(width, height, 1)) {
        error = "PNG dimensions exceed the texture or memory limit";
        return false;
    }
    // The bridge's decoder inflates several times faster than stb_image; stb_image still reads what it rejects.
    rgba.resize(static_cast<std::size_t>(width) * height * 4);
    try {
        kazarov::png_decode_rgba(rust::Slice<const uint8_t>(bytes.data(), bytes.size()), width, height,
                                 rust::Slice<uint8_t>(rgba.data(), rgba.size()));
        Trace("png decodes");
        Trace("png decoded bytes", rgba.size());
        return true;
    } catch (const std::exception &) {
        Trace("png bridge rejections");
    }
    int            decoded_width = 0;
    int            decoded_height = 0;
    int            channels = 0;
    unsigned char *pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()),
                                                  &decoded_width, &decoded_height, &channels, 4);
    if (!pixels || std::cmp_not_equal(decoded_width, width) || std::cmp_not_equal(decoded_height, height)) {
        stbi_image_free(pixels);
        rgba.clear();
        error = "cannot decode PNG";
        return false;
    }
    std::copy_n(pixels, rgba.size(), rgba.begin());
    stbi_image_free(pixels);
    Trace("stbi decodes");
    Trace("stbi decoded bytes", rgba.size());
    return true;
}

namespace {
/**
 * Reads a PNG file within the file-size limit and decodes it to RGBA.
 */
bool ReadPng(const vfs::Ref &path, uint32_t &width, uint32_t &height, std::vector<uint8_t> &rgba, std::string &error) {
    std::vector<uint8_t> bytes;
    if (!ReadFileBytes(path, bytes, kMaxFileBytes)) {
        error = "PNG is unreadable or exceeds the file-size limit";
        return false;
    }
    Trace("png files read");
    Trace("png bytes read", bytes.size());
    return DecodePng(bytes, width, height, rgba, error);
}

/**
 * Copies logical image pixels into a transparent physical canvas.
 */
std::vector<uint8_t> Pad(std::vector<uint8_t> pixels, uint32_t width, uint32_t height,
                         uint32_t canvas_width, uint32_t canvas_height) {
    if (width == canvas_width && height == canvas_height) {
        return pixels;
    }
    std::vector<uint8_t> canvas(static_cast<std::size_t>(canvas_width) * canvas_height * 4);
    for (uint32_t row = 0; row < height; ++row) {
        std::copy_n(pixels.begin() + static_cast<std::size_t>(row) * width * 4, width * 4,
                    canvas.begin() + static_cast<std::size_t>(row) * canvas_width * 4);
    }
    return canvas;
}

/**
 * Builds the next physical mip canvas with a two-by-two box filter.
 */
std::vector<uint8_t> Downsample(const std::vector<uint8_t> &pixels, uint32_t width, uint32_t height) {
    TraceTimer           timer("datapacks.downsample_us");
    const uint32_t       next_width = std::max(1u, width / 2);
    const uint32_t       next_height = std::max(1u, height / 2);
    std::vector<uint8_t> next(static_cast<std::size_t>(next_width) * next_height * 4);
    for (uint32_t y = 0; y < next_height; ++y) {
        for (uint32_t x = 0; x < next_width; ++x) {
            for (uint32_t channel = 0; channel < 4; ++channel) {
                unsigned sum = 0;
                for (uint32_t dy = 0; dy < 2; ++dy) {
                    for (uint32_t dx = 0; dx < 2; ++dx) {
                        const auto offset = (static_cast<std::size_t>(std::min(height - 1, y * 2 + dy)) * width +
                                             std::min(width - 1, x * 2 + dx)) *
                                                4 +
                                            channel;
                        sum += pixels[offset];
                    }
                }
                next[(static_cast<std::size_t>(y) * next_width + x) * 4 + channel] = (sum + 2) / 4;
            }
        }
    }
    return next;
}

} // namespace

static void ClearOverrides() {
    crash_detail::active_packs.Set({});
    balance::PublishRules({}, manager::SafeMode());
    dc2::content::active = {};
    dc2::packs::Restore("{}");
    dc2::assets::catalog.clear();
    dc2::mods::modules.clear();
    ClearDecodeCache();
    ClearMemos();
    packs.clear();
    overrides.clear();
    game_audio::MountMusic({});
}

void Clear() {
    ClearOverrides();
    base.reset();
    retail_root.clear();
    vfs::SetBase(nullptr);
}

/**
 * Mounts the converted data at native_root, a directory or a ZIP archive, and loads its sibling packs.
 */
void Load(const std::filesystem::path &native_root) {
    Clear();
    if (native_root.empty()) {
        return;
    }
    std::error_code                   error;
    std::shared_ptr<const vfs::Mount> mount;
    try {
        mount = std::filesystem::is_regular_file(native_root, error) ? ArchiveMountOpen(native_root) : vfs::OpenDirectory(native_root);
    } catch (const std::exception &exception) {
        Diagnostic(native_root, std::string(exception.what()) + "; data unavailable");
        return;
    }
    Load(std::move(mount), native_root);
}

namespace {
struct Prepared {
    std::string load_order;
    dc2::assets::Catalog catalog;
    dc2::content::Definitions definitions;
    std::vector<Pack> configured;
    std::vector<dc2::mods::Module> accepted;
};

// Only merge a pack after all three manifests pass. Dependencies see lower priority packs first.
Prepared Prepare(const std::filesystem::path &directory, const manager::Order &priority,
                 manager::Review *review) {
    Prepared result;
    result.configured.reserve(priority.size());
    result.accepted.reserve(priority.size());
    struct Need { std::string pack, id, provider; int version; bool earlier; };
    std::vector<Need> needs;
    for (const auto &folder : std::views::reverse(priority)) {
        try {
            if (!vfs::SafeRelative(folder) || folder.find('/') != std::string::npos)
                throw std::runtime_error("unsafe pack name");
            auto pack = OpenPack(directory, PathsFromUtf8(folder));
            if (!pack) throw std::runtime_error("missing pack");
            auto entries = dc2::assets::Parse(pack->mount, result.catalog, review, folder, pack->model_textures);
            std::string identity = folder;
            std::optional<dc2::mods::Module> module;
            dc2::content::Definitions additions;
            if (auto file = vfs::Find(pack->mount, "chronicle.gameplay.json")) {
                std::vector<uint8_t> bytes;
                if (!ReadFileBytes(file, bytes, 1024 * 1024))
                    throw std::runtime_error("unreadable or oversized gameplay definitions");
                additions = dc2::content::ParseGameplay(nlohmann::json::parse(bytes), result.definitions, folder, identity);
                for (const auto &[id,npc] : additions.world.npcs) {
                    if (npc.asset.empty()) continue;
                    auto valid = [&](const auto &catalog) {
                        auto it = catalog.find(npc.asset);
                        return it!=catalog.end() && it->second.kind=="npc";
                    };
                    if (!valid(entries) && !valid(result.catalog))
                        throw std::runtime_error("missing NPC asset " + npc.asset);
                }
                if (auto it = additions.rules.find("expeditions"); it != additions.rules.end() &&
                    !it->second.table.is_null() && it->second.table.at("policy") == "standard") {
                    // The public standard policy can be distributed with the art.
                    // Arbitrary code still requires the pinned plugin loader.
                    if (auto program = vfs::Find(pack->mount, "party.wasm")) {
                        if (!ReadFileBytes(program, it->second.module, sizeof(kPartyModule)) ||
                            !std::ranges::equal(it->second.module,kPartyModule))
                            throw std::runtime_error("Unrecognized party.wasm. Use an approved plugin ID for custom policy.");
                    }
                }
            }
            if (auto manifest = vfs::Find(pack->mount, "chronicle.mod.json")) {
                std::vector<uint8_t> bytes;
                if (!ReadFileBytes(manifest, bytes, 65536))
                    throw std::runtime_error("unreadable or oversized chronicle.mod.json");
                const auto doc = nlohmann::json::parse(bytes);
                if (review && doc.contains("requires") && doc["requires"].is_object()) {
                    for (const auto &[provider, min] : doc["requires"].items()) {
                        if (!min.is_number_integer() || min < 1 || min > INT_MAX) continue;
                        needs.push_back({folder, doc.at("id").get<std::string>(), provider, min.get<int>(),
                            std::ranges::find(result.accepted, provider, &dc2::mods::Module::id) != result.accepted.end()});
                    }
                }
                module = dc2::mods::Parse(doc, result.accepted);
                const auto label = std::format("{}@{}", module->id, module->version);
                if (identity == folder) identity = label;
                else if (identity != label) identity += " + " + label;
            }
            result.definitions.rules.merge(additions.rules);
            result.definitions.items.merge(additions.items);
            result.definitions.item_keys.merge(additions.item_keys);
            result.definitions.enemies.merge(additions.enemies);
            result.definitions.world.Merge(std::move(additions.world));
            result.definitions.placements.merge(additions.placements);
            result.catalog.merge(entries);
            result.configured.push_back(std::move(*pack));
            if (module) result.accepted.push_back(std::move(*module));
            if (!result.load_order.empty()) result.load_order += ", ";
            result.load_order += identity;
        } catch (const std::exception &e) {
            if (review) {
                std::string reason = e.what();
                // Archive errors include the absolute filename. Home already names the pack.
                if (reason.starts_with(Display(directory) + "/")) {
                    const auto separator = reason.find(": ", Display(directory).size());
                    if (separator != std::string::npos) reason.erase(0, separator + 2);
                }
                if (reason.starts_with("unsupported compression method"))
                    reason = "Repack the ZIP using Store or Zstandard.";
                review->errors.push_back(folder + " - " + reason);
            } else Diagnostic(directory / PathsFromUtf8(folder), std::string(e.what()) + "; pack skipped");
        }
    }
    for (const auto &need : needs) {
        auto provider = std::ranges::find(result.accepted, need.provider, &dc2::mods::Module::id);
        const auto status = provider == result.accepted.end() ? "Missing, disabled or invalid" :
            provider->version < need.version ? "Update provider" :
            !need.earlier ? "Move provider below this mod" : "Ready";
        review->dependencies.push_back({need.id + "   /   " + need.provider, status,
            std::format("{}\nNeeds {} v{}+\n{}\n{}", need.pack, need.provider, need.version,
                provider == result.accepted.end() ? "Unavailable" : std::format("Found v{}", provider->version), status)});
    }
    return result;
}

// Review stores only successful data checks. Never persist decisions about mod
// identity, trust, dependencies, order, model ownership or conflicts. The ZIP
// stamp includes archive path, size, mtime and the entry's CRC, size and offset.
struct SizePair { uint32_t w = 0, h = 0; };

class ReviewCache {
    static constexpr size_t limit = 24 * 1024 * 1024;
    std::filesystem::path path;
    std::unordered_map<std::string, SizePair> known;
    bool changed = false;
public:
    explicit ReviewCache(const std::filesystem::path &dir)
        : path(dir.parent_path() / "georamod-review-v1.cache") {
        std::error_code ec;
        auto size = std::filesystem::file_size(path, ec);
        if (ec || !size || size > limit) return;
        std::string data(size, '\0');
        if (FilesRead(path, data.data(), size) != size) return;
        std::istringstream input(std::move(data));
        std::string key;
        SizePair dims;
        while (input >> std::quoted(key) >> dims.w >> dims.h) {
            if (!key.empty() && ChainFits(dims.w, dims.h, 1))
                known.emplace(key, dims);
        }
    }
    static std::string Key(char kind, const vfs::Ref &file) {
        if (!file || vfs::HostPath(file)) return {};
        auto stamp = vfs::Stamp(file);
        return stamp.empty() ? std::string{} : kind + stamp;
    }
    SizePair Get(const std::string &key) const {
        const auto pos = known.find(key);
        return pos == known.end() ? SizePair{} : pos->second;
    }
    void Put(const std::string &key, SizePair dims) {
        if (!key.empty() && known.emplace(key, dims).second) changed = true;
    }
    void Flush() const {
        if (!changed) return;
        std::ostringstream out;
        for (const auto &[key, dims] : known) {
            out << std::quoted(key) << ' ' << dims.w << ' ' << dims.h << '\n';
            if (out.tellp() > static_cast<std::streamoff>(limit)) return;
        }
        const auto text = std::move(out).str();
        FilesWrite(path, text.data(), text.size(), true);
    }
};

struct TextureCheck {
    size_t asset;
    bool model;
    std::string key;
    SizePair png, original;
    std::string error;
};

// Separate the two archives to avoid seeking back and forth between the base
// game and a multi-GB replacement ZIP for every single texture.
void CheckTextures(manager::Review &review, std::vector<TextureCheck> &checks, ReviewCache &cache,
                   const std::atomic_bool &cancel, manager::ScanProgress *progress) {
    std::vector<TextureCheck *> headers, pending;
    for (auto &check : checks) {
        if (cancel) return;
        const auto &asset = review.assets[check.asset];
        check.key = ReviewCache::Key('P',asset.file);
        check.png = cache.Get(check.key);
        if (check.png.w) ++review.cached_files;
        else pending.push_back(&check);
        if (asset.original) headers.push_back(&check);
    }
    std::ranges::sort(headers, {}, [&](const TextureCheck *check) {
        return review.assets[check->asset].original.index();
    });
    if (progress) progress->phase = manager::ScanProgress::Headers;
    for (const auto check : headers) {
        if (cancel) return;
        const auto &file = review.assets[check->asset].original;
        const auto key = ReviewCache::Key('B',file);
        check->original = cache.Get(key);
        if (check->original.w) continue;
        std::array<uint8_t, 24> header{};
        if (!vfs::ReadPrefix(file, header)) continue;
        const auto word = [&](int i) {
            return uint32_t(header[i]) << 24 | uint32_t(header[i+1]) << 16 |
                   uint32_t(header[i+2]) << 8 | header[i+3];
        };
        check->original = {word(16), word(20)};
        if (ChainFits(check->original.w,check->original.h,1)) cache.Put(key,check->original);
    }
    if (progress) {
        progress->total = pending.size();
        progress->phase = manager::ScanProgress::Textures;
    }
    // Limit parallelism independently of the general worker count. Decode
    // large images serially to keep transient allocations under control.
    for (size_t i = 0; i < pending.size() && !cancel;) {
        size_t count = 0;
        while (count < 3 && i + count < pending.size()) {
            const auto &file = review.assets[pending[i+count]->asset].file;
            if (vfs::Size(file).value_or(kMaxFileBytes) > 8 * 1024 * 1024) break;
            ++count;
        }
        count = std::max<size_t>(1,count);
        dc2::jobs::Compute().ParallelFor(count, [&](size_t j) {
            if (cancel) return;
            auto &check = *pending[i+j];
            std::vector<uint8_t> pixels;
            ReadPng(review.assets[check.asset].file,check.png.w,check.png.h,pixels,check.error);
        });
        i += count;
        if (progress) progress->done = i;
    }
    for (const auto &check : checks) {
        if (cancel) return;
        auto &asset = review.assets[check.asset];
        const auto label = [&] { return asset.pack + " / " + asset.path; };
        if (!check.error.empty()) {
            review.errors.push_back(label() + " - " + check.error);
            continue;
        }
        cache.Put(check.key,check.png);
        const auto [w,h] = check.png;
        const auto [x,y] = check.original;
        asset.summary = std::format("PNG   {} x {}", w, h);
        if (!asset.original && check.model) {
            asset.summary += "   /   Model texture";
        } else if (!x || !y) {
            review.warnings.push_back(label() + " - no base PNG");
        } else {
            const auto scale = w / x;
            if (!scale || (scale & (scale - 1)) || x * scale != w || uint64_t(y) * scale != h)
                review.warnings.push_back(label() + " - unusual scale, may fall back");
        }
    }
}
} // namespace

std::vector<manager::Listing> manager::Browse(const Draft &draft, const std::atomic_bool &cancel) {
    std::vector<Listing> out;
    for (const auto *group : {&draft.priority,&draft.disabled}) {
        for (const auto &name : *group) {
            if (cancel) return {};
            auto &row = out.emplace_back();
            auto &pkg = row.package;
            pkg.source = pkg.title = name;
            try {
                if (!vfs::SafeRelative(name) || name.find('/') != name.npos)
                    throw std::runtime_error("Unsafe package name");
                auto pack = OpenPack(draft.directory,PathsFromUtf8(name));
                if (!pack) throw std::runtime_error("Missing package");
                std::error_code ec;
                const auto modified = std::filesystem::last_write_time(pack->location,ec);
                if (!ec) row.modified = std::chrono::duration_cast<std::chrono::seconds>(
                    decltype(modified)::clock::to_sys(modified).time_since_epoch()).count();
                row.cover = vfs::Find(pack->mount,"preview.png");
                // Embedded art and audio belong to the gameplay mod that ships them.
                const bool gameplay = vfs::Find(pack->mount,"chronicle.gameplay.json") ||
                                      vfs::Find(pack->mount,"chronicle.mod.json");
                bool media = bool(vfs::Find(pack->mount,"chronicle.assets.json"));
                auto manifest = [&](const char *key, size_t max) {
                    auto file = vfs::Find(pack->mount,key);
                    if (!file) return nlohmann::json{};
                    std::vector<uint8_t> bytes;
                    if (!ReadFileBytes(file,bytes,max)) throw std::runtime_error("Unreadable manifest");
                    return nlohmann::json::parse(bytes);
                };
                if (auto doc = manifest("chronicle.gameplay.json",1048576); !doc.is_null())
                    pkg = balance::ParsePackage(doc,name,{});
                if (auto mod = manifest("chronicle.mod.json",65536); !mod.is_null()) {
                    if (pkg.id.empty()) pkg.id = mod.at("id").get<std::string>();
                    if (pkg.version.empty()) pkg.version = std::to_string(mod.at("version").get<int>());
                    if (pkg.description.empty()) pkg.description = "Event counter for " + mod.at("event").get<std::string>();
                }
                row.files = pack->mount->Count();
                for (size_t i=0; i<row.files; ++i) {
                    if (cancel) return {};
                    const auto key = vfs::FoldKey(pack->mount->Name(i));
                    row.textures += key.ends_with(".png") && key!="preview.png";
                    row.recordings += key.ends_with(".wav");
                    media |= key.starts_with("movie/") || key.starts_with("chara/") ||
                             key.starts_with("audio/") || key.starts_with("sound/");
                    row.bytes += vfs::Size(vfs::Ref(pack->mount,i)).value_or(0);
                }
                row.asset_pack = !gameplay && (media || row.textures || row.recordings);
                if (!row.files) row.issue = "Empty package";
            } catch (const std::exception &e) { row.issue = e.what(); }
            pkg.enabled = group == &draft.priority;
        }
    }
    return out;
}

manager::Review manager::Validate(const Draft &draft, std::shared_ptr<const vfs::Mount> originals,
                                  const std::atomic_bool &cancel, ScanProgress *progress) {
    Review review;
    if (cancel) return review;
    ReviewCache cache(draft.directory);
    std::vector<TextureCheck> textures;
    review.priority = draft.priority;
    review.directory = draft.directory;
    const auto remember = [&](const std::filesystem::path &path) {
        if (!review.modified.contains(path))
            review.modified.emplace(path, std::filesystem::last_write_time(path));
    };
    if (!draft.priority.empty()) {
        for (const auto &dir : {draft.directory, TextureDirectory(draft.directory)})
            if (std::filesystem::exists(dir)) remember(dir);
    }
    const auto prepared = Prepare(draft.directory, draft.priority, &review);
    std::map<std::string, int> templates;
    for (const auto &[id, item] : prepared.definitions.items)
        templates.emplace(item.key, dc2::catalog::TemplateType(item.base));
    for (const auto &[id, item] : prepared.definitions.items) {
        if (cancel) return review;
        auto detail = std::format("{}\nTemplate {}\nStarter quantity {}", item.key, item.base, item.starter);
        for (const auto &key : item.routes) {
            auto target = templates.find(key);
            const bool available = target != templates.end() && target->second == templates.at(item.key);
            const char *status = available ? "Ready" : "Route unavailable";
            review.dependencies.push_back({item.key, status, "Build Up to " + key});
            if (!available) review.warnings.push_back(item.key + " - unavailable Build Up target " + key);
            detail += "\nBuild Up to " + key + " (" + status + ")";
        }
        review.items.push_back({item.name, std::format("New item #{}", id), std::move(detail)});
    }
    for (const auto &[id,npc] : prepared.definitions.world.npcs)
        review.dependencies.push_back({id,"Ready",std::format("{} / {} dialogue pages / {} placements",npc.name,npc.pages.size(),npc.places.size())});
    for (const auto &[key, floor] : prepared.definitions.world.floors)
        review.dependencies.push_back({std::format("Dungeon {} / floor {}",key.first,key.second),"Ready",
            std::format("{} rooms / {} links / {} branches",floor.rooms,floor.links,floor.branches)});
    for (const auto &[map, scene] : prepared.definitions.world.scenes)
        review.dependencies.push_back({map,"Ready",std::format("Scene lighting / {} emitters",scene.emitters.size())});
    for (const auto &[id, definition] : prepared.definitions.enemies) {
        if (cancel) return review;
        review.dependencies.push_back({id, "Ready", std::format("Enemy base {} / {} behavior steps",
            definition.base, definition.behavior.steps.size())});
    }
    game_audio::AudioReview audio_review;
    std::unordered_map<std::string, std::string> owners;
    std::unordered_set<std::string> locations;
    // Build provenance without touching the active override index or any decode cache.
    for (const auto &pack : std::views::reverse(prepared.configured)) {
        const auto name = Display(pack.location.filename());
        if (!locations.insert(vfs::FoldKey(name)).second) {
            review.errors.push_back(name + " - enabled twice");
            continue;
        }
        if (!pack.mount->Count()) review.errors.push_back(name + " - empty pack");
        remember(pack.location);
        for (size_t i = 0; i < pack.mount->Count(); ++i) {
            if (cancel) return review;
            ++review.files;
            const auto path = pack.mount->Name(i);
            auto key = vfs::FoldKey(path);
            if (!vfs::SafeRelative(path)) {
                review.errors.push_back(name + " - unsafe file path");
                continue;
            }
            const vfs::Ref file(pack.mount, i);
            if (auto loose = vfs::HostPath(file)) {
                remember(*loose);
                remember(loose->parent_path());
            }
            if (key == "preview.png" || key == "chronicle.assets.json" || key == "chronicle.gameplay.json" ||
                key == "chronicle.mod.json") continue;
            const auto label = name + " / " + path;
            const auto original = vfs::Find(originals, path);
            review.assets.push_back({name, path, file, original, std::format("{} bytes", vfs::Size(file).value_or(0))});
            std::string audio_error;
            review.recordings += key.ends_with(".wav");
            if (audio_review.Inspect(key, file, review.assets.back().summary, audio_error)) {
                if (!audio_error.empty()) review.errors.push_back(label + " - " + audio_error);
            } else if (key.ends_with(".png")) {
                ++review.textures;
                textures.push_back({.asset = review.assets.size()-1, .model = pack.model_textures.contains(key)});
            } else if (vfs::Size(file).value_or(0) > kMaxFileBytes) {
                review.warnings.push_back(label + " - streaming asset exceeds scan limit");
            } else if (key.ends_with(".mp4")) {
                const auto stamp = ReviewCache::Key('V',file);
                std::vector<uint8_t> bytes;
                if (cache.Get(stamp).w) ++review.cached_files;
                else if (ReadFileBytes(file, bytes, kMaxFileBytes)) cache.Put(stamp,{1,1});
                else review.errors.push_back(label + " - unreadable entry");
            } else {
                std::vector<uint8_t> bytes;
                if (!ReadFileBytes(file, bytes, kMaxFileBytes))
                    review.errors.push_back(label + " - unreadable entry");
                else if ((key.ends_with(".json") || key.ends_with(".gltf")) && !nlohmann::json::accept(bytes))
                    review.errors.push_back(label + " - invalid JSON");
                else if (key.ends_with(".gltf") && bytes.size() <= 4*1024*1024) {
                    const auto model = nlohmann::json::parse(bytes);
                    const auto count = [&](const char *tag) { return model.contains(tag) ? model.at(tag).size() : 0u; };
                    review.assets.back().summary = std::format("{} meshes, {} nodes, {} clips",
                        count("meshes"), count("nodes"), count("animations"));
                }
            }
            // GameplayCandidates accepts both gameplay/foo and legacy foo.
            if (key.starts_with("gameplay/")) key.erase(0, 9);
            auto [owner, added] = owners.try_emplace(key, name);
            if (!added && owner->second != name)
                review.conflicts.push_back({path, owner->second, name});
        }
    }
    CheckTextures(review,textures,cache,cancel,progress);
    if (cancel) return review;
    if (progress) progress->phase = ScanProgress::Finishing;
    audio_review.Finish(review, originals, cancel);
    CompareItems(review, originals, cancel);
    if (!cancel) cache.Flush();
    review.complete = !cancel;
    return review;
}

/**
 * Loads and validates ordered packs beside the converted-data location and builds the merged override index.
 */
void Load(std::shared_ptr<const vfs::Mount> base_mount, const std::filesystem::path &native_root) {
    Clear();
    const TraceTimer timer("datapacks load us");
    base = std::move(base_mount);
    vfs::SetBase(base);
    std::error_code error;
    retail_root = PathsWeaklyCanonical(native_root, error);
    if (error) {
        Diagnostic(native_root, "cannot establish the converted-data location; packs disabled");
        return;
    }
    if (manager::SafeMode()) return;
    const auto directory = manager::Directory();
    try {
        auto prepared = Prepare(directory, manager::ReadOrder(directory), nullptr);
        std::unordered_map<std::string, std::vector<vfs::Ref>> merged;
        for (const auto &pack : std::views::reverse(prepared.configured)) {
            for (std::size_t i = 0; i < pack.mount->Count(); ++i) {
                auto key = vfs::FoldKey(pack.mount->Name(i));
                if (key!="preview.png") merged[key].emplace_back(pack.mount,i);
            }
        }
        balance::PublishRules(std::move(prepared.definitions.rules), false, manager::PartyProvider(directory));
        dc2::content::active = std::move(prepared.definitions);
        dc2::assets::catalog = std::move(prepared.catalog);
        dc2::mods::modules = std::move(prepared.accepted);
        packs = std::move(prepared.configured);
        overrides = std::move(merged);
        game_audio::MountMusic(overrides);
        crash_detail::active_packs.Set(prepared.load_order);
    } catch (const std::exception &exception) {
        // Publication may have already changed balance, content or music.
        // Retain the base mount and remove all partially published overrides.
        ClearOverrides();
        Diagnostic(directory / "mods.json", std::string(exception.what()) + "; packs disabled");
    }
}

const std::shared_ptr<const vfs::Mount> &Base() {
    return base;
}

/**
 * Resolves a relative game-data asset from the highest-priority pack.
 */
std::optional<vfs::Ref> Resolve(const std::filesystem::path &relative) {
    const auto name = vfs::RelativeName(relative);
    if (!name) {
        return std::nullopt;
    }
    const auto *replacements = Overrides(*name);
    if (!replacements) {
        return std::nullopt;
    }
    return replacements->front();
}

const std::filesystem::path &Root() {
    return retail_root;
}

std::vector<vfs::Ref> Candidates(const std::filesystem::path &relative) {
    const auto name = vfs::RelativeName(relative);
    if (!name) {
        return {};
    }
    {
        const std::scoped_lock lock(memo_mutex);
        if (const auto found = candidates_memo.find(*name); found != candidates_memo.end()) {
            Trace("candidates memo hits");
            return found->second;
        }
    }
    Trace("candidates memo misses");
    std::vector<vfs::Ref> candidates;
    if (const auto *replacements = Overrides(*name)) {
        candidates = *replacements;
    }
    if (auto original = vfs::Find(base, *name)) {
        candidates.push_back(std::move(original));
    }
    const std::scoped_lock lock(memo_mutex);
    candidates_memo.insert_or_assign(*name, candidates);
    return candidates;
}

std::vector<vfs::Ref> GameplayCandidates(const std::filesystem::path &relative) {
    const auto name = vfs::RelativeName(relative);
    if (!name) {
        return {};
    }
    const std::string     logical = name->starts_with("gameplay/") ? name->substr(9) : *name;
    const std::string     physical = "gameplay/" + logical;
    std::vector<vfs::Ref> candidates;
    const auto            append = [&](const std::shared_ptr<const vfs::Mount> &mount) {
        if (auto file = vfs::Find(mount, physical)) {
            candidates.push_back(std::move(file));
        } else if (auto file = vfs::Find(mount, logical)) {
            candidates.push_back(std::move(file));
        }
    };
    for (const auto &pack : std::views::reverse(packs)) {
        append(pack.mount);
    }
    append(base);
    return candidates;
}

std::optional<vfs::Ref> Asset(const std::filesystem::path &relative) {
    auto candidates = Candidates(relative);
    if (candidates.empty()) {
        return std::nullopt;
    }
    return candidates.front();
}

bool IsReplacement(const vfs::Ref &file) {
    return file && file.mount() != base;
}

std::vector<vfs::Member> Browse(std::string_view directory) {
    std::map<std::string, vfs::Member> entries;
    auto collect = [&](const auto &mount) {
        if (!mount) return;
        for (const auto &child : mount->List(directory)) {
            entries.insert_or_assign(vfs::FoldKey(child.name), child);
        }
    };
    collect(base);
    for (const auto &pack : packs) collect(pack.mount);
    std::vector<vfs::Member> result;
    for (auto &[_, member] : entries) result.push_back(std::move(member));
    std::ranges::stable_sort(result, std::greater{}, &vfs::Member::directory);
    return result;
}

std::vector<std::filesystem::path> DirectoryMembers(const std::filesystem::path &relative) {
    const auto name = vfs::RelativeName(relative);
    if (!name) {
        return {};
    }
    std::unordered_map<std::string, std::string> members;
    auto                                         collect = [&](const std::shared_ptr<const vfs::Mount> &mount, bool is_pack) {
        if (!mount) {
            return;
        }
        for (const auto &member : mount->List(*name)) {
            const auto path = *name + '/' + member.name;
            if (!member.directory || is_pack || mount->Find(path + "/pack.json")) {
                members.insert_or_assign(vfs::FoldKey(member.name), path);
            }
        }
    };
    collect(base, false);
    for (const auto &pack : packs) {
        collect(pack.mount, true);
    }
    std::vector<std::pair<std::string, std::filesystem::path>> sorted;
    sorted.reserve(members.size());
    for (const auto &[key, path] : members) {
        sorted.emplace_back(vfs::FoldKey(path), std::filesystem::path(std::u8string(path.begin(), path.end())));
    }
    std::ranges::sort(sorted, {}, &std::pair<std::string, std::filesystem::path>::first);
    std::vector<std::filesystem::path> result;
    result.reserve(sorted.size());
    for (auto &[key, path] : sorted) {
        result.push_back(std::move(path));
    }
    return result;
}

namespace {

/**
 * Lists the files that can supply one mip, highest-priority pack first and the converted original last.
 */
std::vector<vfs::Ref> DecodeCandidates(const texture_catalog::Entry::Level &level) {
    std::vector<vfs::Ref> result;
    if (vfs::SafeRelative(level.path)) {
        if (const auto *replacements = Overrides(level.path)) {
            result = *replacements;
        }
    }
    if (level.file) {
        result.push_back(level.file);
    }
    return result;
}

/**
 * Names a variant's decode by every file that can supply it, with each file's stamp, so a replaced or edited
 * PNG makes a new key.
 */
std::string DecodeKey(const texture_catalog::Entry &entry, std::size_t variant_index) {
    std::vector<vfs::Ref> sources;
    for (const auto &level : entry.variants[variant_index].levels) {
        const auto candidates = DecodeCandidates(level);
        sources.insert(sources.end(), candidates.begin(), candidates.end());
    }
    return ImageDecodeKey("texture|" + std::to_string(variant_index) + '|' + std::to_string(entry.width) + 'x' + std::to_string(entry.height), sources);
}

bool DecodeUncached(const texture_catalog::Entry &entry, std::size_t variant_index, DecodedTexture &decoded,
                    std::string &error) {
    decoded = {};
    if (!ValidRgbaEntry(entry) || variant_index >= entry.variants.size()) {
        error = "invalid texture entry or RGBA variant";
        return false;
    }
    const auto &variant = entry.variants[variant_index];
    if (variant.levels.size() > 4 || (!entry.no_image && variant.levels.empty())) {
        error = "missing or invalid PNG mip chain";
        return false;
    }
    const uint32_t retail_width = PowerOfTwo(entry.width);
    const uint32_t retail_height = PowerOfTwo(entry.height);
    decoded.width = retail_width;
    decoded.height = retail_height;
    if (variant.levels.empty()) {
        error.clear();
        return true;
    }
    const auto candidates = [&](std::size_t mip) { return DecodeCandidates(variant.levels[mip]); };
    uint32_t   scale = 0;
    for (std::size_t mip = 0; mip < variant.levels.size(); ++mip) {
        bool selected = false;
        for (const auto &path : candidates(mip)) {
            uint32_t             width = 0;
            uint32_t             height = 0;
            std::vector<uint8_t> pixels;
            std::string          reason;
            if (!ReadPng(path, width, height, pixels, reason)) {
                Diagnostic(path.Display(), reason + "; trying lower-priority asset");
                continue;
            }
            if (mip == 0) {
                const auto     logical_width = static_cast<uint32_t>(entry.width);
                const auto     logical_height = static_cast<uint32_t>(entry.height);
                const uint32_t candidate_scale = width / logical_width;
                if (width % logical_width || height % logical_height || candidate_scale == 0 ||
                    candidate_scale != height / logical_height || (candidate_scale & (candidate_scale - 1)) ||
                    !ChainFits(retail_width * uint64_t{candidate_scale}, retail_height * uint64_t{candidate_scale},
                               variant.levels.size())) {
                    Diagnostic(path.Display(), "expected original dimensions or uniform power-of-two upscale; trying lower-priority asset");
                    continue;
                }
                scale = candidate_scale;
                decoded.width = retail_width * scale;
                decoded.height = retail_height * scale;
            } else if (width != std::max(1u, (static_cast<uint32_t>(entry.width) * scale) >> mip) ||
                       height != std::max(1u, (static_cast<uint32_t>(entry.height) * scale) >> mip)) {
                Diagnostic(path.Display(), "mip dimensions do not match the selected base; trying lower-priority asset");
                continue;
            }
            decoded.levels.push_back(Pad(std::move(pixels), width, height,
                                         std::max(1u, decoded.width >> mip), std::max(1u, decoded.height >> mip)));
            TrackReplacement(decoded, path);
            selected = true;
            break;
        }
        if (!selected) {
            if (mip == 0) {
                decoded = {};
                error = "cannot load a valid base texture PNG";
                return false;
            }
            decoded.levels.push_back(Downsample(decoded.levels.back(), std::max(1u, decoded.width >> (mip - 1)),
                                                std::max(1u, decoded.height >> (mip - 1))));
        }
    }
    error.clear();
    return true;
}

} // namespace

/**
 * Decodes a catalog texture, from the decode cache when the same variant was decoded before.
 */
bool Decode(const texture_catalog::Entry &entry, std::size_t variant_index, DecodedTexture &decoded,
            std::string &error) {
    if (!ValidRgbaEntry(entry) || variant_index >= entry.variants.size() || entry.variants[variant_index].levels.empty()) {
        return DecodeUncached(entry, variant_index, decoded, error);
    }
    return DecodeCached(DecodeKey(entry, variant_index), [&](DecodedTexture &out, std::string &failure) { return DecodeUncached(entry, variant_index, out, failure); }, decoded, error);
}

std::string DecodeIdentity(const texture_catalog::Entry &entry, std::size_t variant) {
    if (entry.no_image) {
        return "no image";
    }
    if (!ValidRgbaEntry(entry) || variant >= entry.variants.size() || entry.variants[variant].levels.empty()) {
        return {};
    }
    return DecodeKey(entry, variant);
}

void PrefetchEntries(std::span<const texture_catalog::Entry *const> entries) {
    std::vector<DecodeJob> jobs;
    for (const auto *entry : entries) {
        if (entry->no_image || !ValidRgbaEntry(*entry)) {
            continue;
        }
        for (std::size_t variant = 0; variant < entry->variants.size(); ++variant) {
            if (entry->variants[variant].levels.empty()) {
                continue;
            }
            jobs.push_back({.identity = DecodeKey(*entry, variant), .decoder = [entry, variant](DecodedTexture &out, std::string &failure) {
                                return DecodeUncached(*entry, variant, out, failure);
                            }});
        }
    }
    if (!jobs.empty()) {
        Prefetch(jobs);
    }
}

std::string ImageDecodeKey(std::string_view identity, std::span<const vfs::Ref> sources) {
    std::string key = std::to_string(identity.size()) + ':' + std::string(identity);
    for (const auto &file : sources) {
        const auto name = file.Display();
        key += '|' + std::to_string(name.size()) + ':' + name + '|' + FileStamp(file, name);
    }
    return key;
}

bool DecodeCached(std::string_view identity, const std::function<bool(DecodedTexture &, std::string &)> &decoder,
                  DecodedTexture &decoded, std::string &error) {
    if (identity.empty()) {
        return decoder(decoded, error);
    }
    const std::string key(identity);
    if (const auto found = CacheFind(key)) {
        Trace("decode cache hits");
        decoded = *found;
        error.clear();
        return true;
    }
    Trace("decode cache misses");
    DecodedTexture fresh;
    if (!decoder(fresh, error)) {
        decoded = std::move(fresh);
        return false;
    }
    if (CacheBytes(fresh) == 0) {
        decoded = std::move(fresh);
        return true;
    }
    auto shared = std::make_shared<const DecodedTexture>(std::move(fresh));
    CacheInsert(key, shared);
    decoded = *shared;
    return true;
}

std::shared_ptr<const DecodedTexture> DecodeShared(std::string_view                                            identity,
                                                   const std::function<bool(DecodedTexture &, std::string &)> &decoder,
                                                   std::string                                                &error) {
    const std::string key(identity);
    if (!key.empty()) {
        if (auto found = CacheFind(key)) {
            Trace("decode cache hits");
            error.clear();
            return found;
        }
        Trace("decode cache misses");
    }
    DecodedTexture fresh;
    if (!decoder(fresh, error)) {
        return nullptr;
    }
    auto shared = std::make_shared<const DecodedTexture>(std::move(fresh));
    if (!key.empty()) {
        CacheInsert(key, shared);
    }
    return shared;
}

bool ReadFileBytes(const std::filesystem::path &path, std::vector<uint8_t> &bytes, std::uint64_t max_bytes) {
    bytes.clear();
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return false;
    }
    const auto end = static_cast<std::streamoff>(file.tellg());
    if (end < 0 || std::cmp_greater(end, max_bytes) ||
        static_cast<std::uint64_t>(end) > std::numeric_limits<std::size_t>::max()) {
        return false;
    }
    file.seekg(0);
    bytes.resize(static_cast<std::size_t>(end));
    if (!bytes.empty() && !file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
        bytes.clear();
        return false;
    }
    Trace("files read");
    Trace("file bytes read", bytes.size());
    return true;
}

bool ReadFileBytes(const vfs::Ref &file, std::vector<uint8_t> &bytes, std::uint64_t max_bytes) {
    if (!vfs::Read(file, bytes, max_bytes)) {
        bytes.clear();
        return false;
    }
    Trace("files read");
    Trace("file bytes read", bytes.size());
    return true;
}

void Prefetch(std::span<DecodeJob> jobs) {
    const TraceTimer timer("prefetch wall us");
    // Each identity is decoded at most once per batch, and only when the cache does not hold it already.
    std::vector<DecodeJob *>        pending;
    std::unordered_set<std::string> seen;
    for (auto &job : jobs) {
        if (job.identity.empty() || !job.decoder || !seen.insert(job.identity).second || CacheContains(job.identity)) {
            continue;
        }
        pending.push_back(&job);
    }
    Trace("prefetch jobs", pending.size());
    if (pending.empty()) {
        return;
    }
    std::atomic<std::size_t> decoded = 0;
    dc2::jobs::Compute().ParallelFor(pending.size(), [&](std::size_t index) {
        const auto    &job = *pending[index];
        DecodedTexture fresh;
        std::string    error;
        bool           succeeded = false;
        try {
            succeeded = job.decoder(fresh, error);
        } catch (...) {
            // Not cached; a later DecodeCached call reruns it and reports the error.
        }
        if (succeeded) {
            CacheInsert(job.identity, std::make_shared<const DecodedTexture>(std::move(fresh)));
            ++decoded;
        }
    });
    Trace("prefetch decoded", decoded);
}

StampScope::StampScope() {
    const std::scoped_lock lock(memo_mutex);
    ++stamp_scopes;
}

StampScope::~StampScope() {
    const std::scoped_lock lock(memo_mutex);
    if (--stamp_scopes == 0) {
        stamp_memo.clear();
    }
}

bool Tracing() {
    static const bool enabled = [] {
        const char *value = std::getenv("KZ_TEXTURE_TRACE");
        return value && std::string_view(value) == "1";
    }();
    return enabled;
}

void Trace(std::string_view counter, std::uint64_t value) {
    if (!Tracing()) {
        return;
    }
    auto                  &counters = Counters();
    const std::scoped_lock lock(counters.mutex);
    if (const auto found = counters.totals.find(counter); found != counters.totals.end()) {
        found->second += value;
    } else {
        counters.totals.emplace(std::string(counter), value);
    }
}

TraceTimer::TraceTimer(std::string_view counter) : counter(counter), start(std::chrono::steady_clock::now()) {}

TraceTimer::~TraceTimer() {
    Stop();
}

void TraceTimer::Stop() {
    if (!stopped && Tracing()) {
        Trace(counter, static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                                      std::chrono::steady_clock::now() - start)
                                                      .count()));
    }
    stopped = true;
}

} // namespace datapacks
