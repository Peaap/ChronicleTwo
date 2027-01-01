#pragma once
#include "platform/gameplay_events.hpp"
#include <nlohmann/json_fwd.hpp>
#include <array>
#include <map>
#include <string>
#include <string_view>
#include <vector>
class CUserDataManager;
class CScene;

namespace dc2::packs {
struct Placement {
    std::string map;
    int x{}, y{}, z{}, yaw{}, first{}, last{}, start{}, end{};
    bool Matches(std::string_view location, int chapter, int hour) const;
};
struct Choice {
    std::string label, next, action;
};
struct Page {
    std::string text, motion, expression;
    std::vector<Choice> choices;
    int columns = 1;
    std::string align = "center";
    std::string clip;
    int width = 440;
};
struct Npc {
    std::string key, name, asset;
    int model{};
    std::vector<Placement> places;
    std::map<std::string, Page> pages;
    events::Kind objective{};
    int goal{}, reward{}, quantity{};
};
struct Floor {
    int rooms, links, branches;
    bool healing;
};
struct Effect {
    int x, y, z, count, radius, lifetime, size, rise;
    std::array<int, 3> color;
};
struct Environment {
    std::vector<Effect> emitters;
    std::array<int, 3> daylight{100, 100, 100}, night{100, 100, 100}, fog{};
    int nearDistance = 0, farDistance = 0;
};
struct Registry {
    std::map<std::string, Npc> npcs;
    std::map<std::pair<int, int>, Floor> floors;
    std::map<std::string, Environment, std::less<>> scenes;
    void Merge(Registry &&other);
};
Registry Parse(const nlohmann::json &doc, const std::string &package, const Registry &prior);
const Registry &Active();
enum class Stage { Offered, Active, Ready, Claimed };
struct Progress {
    Stage stage{};
    int count{};
    bool writable = true;
};
Progress Status(const Npc &npc);
bool Choose(const Npc &npc, const Choice &choice, CUserDataManager *user);
void Observe(const events::Event &event) noexcept;
void Restore(const std::string &progress);
std::string Snapshot(const std::string &progress);
bool Tick(CScene &scene, CUserDataManager *user, int chapter, bool available);
void SceneTick();
void ResetEffects();
void BeginLighting(CScene &scene);
void EndLighting();
void DrawEffects(CScene &scene);
void DrawActors();
void DrawPanel();
void ResetWorld();
} // namespace dc2::packs
