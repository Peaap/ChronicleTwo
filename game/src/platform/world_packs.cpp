#include "platform/world_packs.hpp"
#include "platform/gameplay_services.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <stdexcept>

namespace dc2::packs {
namespace {
using J = nlohmann::json;
void Require(bool ok, const std::string &what) {
    if (!ok)
        throw std::runtime_error("world content: " + what);
}
void Fields(const J &v, std::initializer_list<std::string_view> allowed) {
    Require(v.is_object(), "expected object");
    for (const auto &[k, _] : v.items())
        Require(std::ranges::find(allowed, k) != allowed.end(), "unknown field " + k);
}
int Num(const J &v, const char *key, int lo, int hi) {
    const auto &n = v.at(key);
    Require(n.is_number_integer() && (!n.is_number_unsigned() || n.get<uint64_t>() <= uint64_t(hi)) &&
                n.get<int64_t>() >= lo && n.get<int64_t>() <= hi,
            key);
    return n.get<int>();
}
std::string Token(const std::string &s) {
    Require(!s.empty() && s.size() <= 64 && s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-") == s.npos,
            "identifier");
    return s;
}
std::string Text(const J &v, size_t max) {
    auto s = v.get<std::string>();
    Require(!s.empty() && s.size() <= max &&
                std::ranges::none_of(s, [](unsigned char c) { return c < 32 || c == '%' || c == 127; }),
            "invalid or oversized text");
    return s;
}
void Rows(const J &v, size_t limit) {
    Require(v.is_array() && !v.empty() && v.size() <= limit, "array size");
}
std::map<std::string, Progress> progress;
constexpr auto bucket = "georamod_quests";
} // namespace

bool Placement::Matches(std::string_view location, int chapter, int hour) const {
    return location == map && chapter >= first && chapter <= last &&
           (start < end ? hour >= start && hour < end : hour >= start || hour < end);
}

Registry Parse(const J &doc, const std::string &package, const Registry &prior) {
    Registry reg;
    Require(!package.empty(), "metadata required");
    Fields(doc, {"npcs", "floors", "scenes", "panels"});
    Require(doc.contains("npcs") || doc.contains("floors") || doc.contains("scenes"), "empty world");
    const auto panels = doc.value("panels", J::object());
    Require(panels.is_object() && panels.size() <= 32, "panel count");
    for (const auto &[id, panel] : panels.items()) {
        Token(id);
        Fields(panel, {"columns", "align", "width"});
        Num(panel, "columns", 1, 2);
        Num(panel, "width", 320, 600);
        auto alignment = panel.at("align").get<std::string>();
        Require(alignment == "left" || alignment == "center" || alignment == "right", "panel alignment");
    }
    if (doc.contains("floors")) {
        Rows(doc.at("floors"), 64);
        for (auto &r : doc.at("floors")) {
            Fields(r, {"dungeon", "floor", "rooms", "links", "branches", "healing"});
            auto key = std::pair{Num(r, "dungeon", 0, 6), Num(r, "floor", 0, 161)};
            Floor floor{Num(r, "rooms", 3, 6), Num(r, "links", 0, 4), Num(r, "branches", 1, 4),
                        r.at("healing").get<bool>()};
            Require(!prior.floors.contains(key) && reg.floors.emplace(key, floor).second, "duplicate floor");
        }
    }
    if (doc.contains("scenes")) {
        Rows(doc.at("scenes"), 64);
        auto rgb = [](const J &color, int limit) {
            std::array<int, 3> v{};
            Require(color.is_array() && color.size() == 3, "RGB");
            for (int i = 0; i < 3; ++i) {
                Require(color[i].is_number_integer() && color[i] >= 0 && color[i] <= limit, "color channel");
                v[i] = color[i].get<int>();
            }
            return v;
        };
        for (auto &r : doc.at("scenes")) {
            Fields(r, {"map", "daylight", "night", "fog", "emitters"});
            auto map = Token(r.at("map").get<std::string>());
            Environment env;
            if (r.contains("daylight"))
                env.daylight = rgb(r.at("daylight"), 200);
            env.night = r.contains("night") ? rgb(r.at("night"), 200) : env.daylight;
            if (r.contains("fog")) {
                auto &f = r.at("fog");
                Fields(f, {"near", "far", "color"});
                env.nearDistance = Num(f, "near", 1, 49999);
                env.farDistance = Num(f, "far", env.nearDistance + 1, 50000);
                env.fog = rgb(f.at("color"), 255);
            }
            if (r.contains("emitters")) {
                Rows(r.at("emitters"), 8);
                for (auto &e : r.at("emitters")) {
                    Fields(e, {"x", "y", "z", "count", "radius", "ticks", "size", "rise", "color"});
                    env.emitters.push_back({Num(e, "x", -50000, 50000), Num(e, "y", -50000, 50000),
                                            Num(e, "z", -50000, 50000), Num(e, "count", 1, 64), Num(e, "radius", 1, 500),
                                            Num(e, "ticks", 2, 3600), Num(e, "size", 1, 12), Num(e, "rise", -1000, 1000),
                                            rgb(e.at("color"), 255)});
                }
            }
            Require(!prior.scenes.contains(map) && reg.scenes.emplace(map, env).second, "duplicate scene");
        }
    }
    if (doc.contains("npcs")) {
        Rows(doc.at("npcs"), 32);
        for (auto &r : doc.at("npcs")) {
            Fields(r, {"id", "name", "villager", "asset", "placements", "pages", "quest"});
            Npc n;
            n.key = package + ":" + Token(r.at("id").get<std::string>());
            n.name = Text(r.at("name"), 24);
            Require(r.contains("villager") != r.contains("asset"), "choose one actor source");
            if (r.contains("villager"))
                n.model = Num(r, "villager", 1, 255);
            else
                n.asset = Token(r.at("asset").get<std::string>());
            Rows(r.at("placements"), 16);
            for (auto &p : r.at("placements")) {
                Fields(p, {"map", "x", "y", "z", "yaw", "first", "last", "start", "end"});
                Placement place{Token(p.at("map").get<std::string>()),
                                Num(p, "x", -50000, 50000),
                                Num(p, "y", -50000, 50000),
                                Num(p, "z", -50000, 50000),
                                Num(p, "yaw", -360, 360),
                                Num(p, "first", 0, 8),
                                Num(p, "last", 0, 8),
                                Num(p, "start", 0, 23),
                                Num(p, "end", 1, 24)};
                Require(place.first <= place.last && place.start != place.end, "schedule");
                n.places.push_back(place);
            }
            if (r.contains("quest")) {
                auto &q = r.at("quest");
                Fields(q, {"event", "count", "item", "quantity"});
                using K = events::Kind;
                static const std::map<std::string, K> kinds{{"floor_clear", K::FloorClear},
                                                            {"monster_defeated", K::MonsterDefeated},
                                                            {"expedition_collected", K::ExpeditionCollected},
                                                            {"spheda_win", K::SphedaWin},
                                                            {"weapon_level", K::WeaponLevel}};
                n.objective = kinds.at(q.at("event").get<std::string>());
                n.goal = Num(q, "count", 1, 9999);
                n.reward = Num(q, "item", 175, 209);
                n.quantity = Num(q, "quantity", 1, 99);
            }
            const auto &pages = r.at("pages");
            Require(pages.is_object() && pages.contains("start") && pages.size() <= 32,
                    "missing start or too many pages");
            if (n.goal)
                Require(pages.contains("active") && pages.contains("ready") && pages.contains("done"),
                        "missing quest pages");
            for (auto &[id, page] : pages.items()) {
                Fields(page, {"text", "motion", "expression", "choices", "columns", "align", "clip", "panel"});
                Page out{Text(page.at("text"), 92), page.value("motion", "talk"), page.value("expression", "")};
                Require(out.motion == "talk" || out.motion == "stand" || out.motion == "special" || out.motion == "sit",
                        "motion");
                if (!out.expression.empty())
                    Token(out.expression);
                if (page.contains("clip"))
                    out.clip = Token(page.at("clip").get<std::string>());
                Rows(page.at("choices"), 4);
                out.columns = page.contains("columns") ? Num(page, "columns", 1, 2) : 1;
                out.align = page.value("align", "center");
                Require(out.align == "left" || out.align == "right" || out.align == "center", "alignment");
                if (page.contains("panel")) {
                    Require(!page.contains("align") && !page.contains("columns"), "mixed panel overrides");
                    const auto &panel = panels.at(page.at("panel").get<std::string>());
                    out.align = panel.at("align").get<std::string>();
                    out.columns = panel.at("columns").get<int>();
                    out.width = panel.at("width").get<int>();
                }
                for (auto &c : page.at("choices")) {
                    Fields(c, {"label", "next", "action"});
                    Choice choice{Text(c.at("label"), 26), c.at("next").get<std::string>(), c.value("action", "")};
                    Require(choice.next == "exit" || pages.contains(choice.next), "unknown dialogue target");
                    Require(choice.action.empty() || (n.goal && (choice.action == "accept" || choice.action == "claim")),
                            "unknown action");
                    out.choices.push_back(choice);
                }
                Require(id != "exit", "reserved page");
                n.pages.emplace(Token(id), std::move(out));
            }
            Require(!prior.npcs.contains(n.key) && reg.npcs.emplace(n.key, n).second, "duplicate NPC " + n.key);
        }
    }
    return reg;
}
void Registry::Merge(Registry &&other) {
    npcs.merge(other.npcs);
    floors.merge(other.floors);
    scenes.merge(other.scenes);
}
void Restore(const std::string &input) {
    progress.clear();
    if (Active().npcs.empty())
        return;
    const auto root = J::parse(input, nullptr, false);
    for (auto &[key, n] : Active().npcs) {
        if (!n.goal)
            continue;
        auto &p = progress[key];
        if (!root.is_object() || (root.contains(bucket) && !root.at(bucket).is_object())) {
            p.writable = false;
            continue;
        }
        if (!root.contains(bucket) || !root.at(bucket).contains(key))
            continue;
        const auto &v = root.at(bucket).at(key);
        try {
            Num(v, "version", 1, 1);
            p.stage = Stage(Num(v, "stage", 0, 3));
            p.count = Num(v, "count", 0, 9999);
            if (p.stage == Stage::Active && p.count >= n.goal)
                p.stage = Stage::Ready;
        } catch (const std::exception &) {
            p = {Stage::Offered, 0, false};
        }
    }
}
std::string Snapshot(const std::string &input) {
    if (progress.empty())
        return input;
    auto root = J::parse(input, nullptr, false);
    if (!root.is_object() || (root.contains(bucket) && !root.at(bucket).is_object()))
        return input;
    for (auto &[key, p] : progress) {
        if (!p.writable || p.stage == Stage::Offered)
            continue;
        auto &v = root[bucket][key];
        v["version"] = 1;
        v["stage"] = int(p.stage);
        v["count"] = p.count;
    }
    return root.dump();
}
Progress Status(const Npc &n) {
    auto it = progress.find(n.key);
    return it == progress.end() ? Progress{Stage::Offered, 0, !n.goal} : it->second;
}
void Observe(const events::Event &event) noexcept {
    if (event.kind == events::Kind::MonsterDefeated && !event.credited)
        return;
    for (auto &[key, p] : progress) {
        if (!p.writable || p.stage != Stage::Active)
            continue;
        auto it = Active().npcs.find(key);
        if (it != Active().npcs.end() && event.kind == it->second.objective && ++p.count >= it->second.goal)
            p.stage = Stage::Ready;
    }
}
bool Choose(const Npc &n, const Choice &c, CUserDataManager *user) {
    if (c.action.empty())
        return true;
    auto it = progress.find(n.key);
    if (it == progress.end() || !it->second.writable)
        return false;
    auto &p = it->second;
    if (c.action == "accept" && p.stage == Stage::Offered) {
        p.stage = Stage::Active;
        return true;
    }
    if (c.action != "claim" || !user || p.stage != Stage::Ready)
        return false;
    p.stage = Stage::Claimed;
    if (gameplay::GrantReward(*user, n.reward, n.quantity))
        return true;
    p.stage = Stage::Ready;
    return false;
}
} // namespace dc2::packs
