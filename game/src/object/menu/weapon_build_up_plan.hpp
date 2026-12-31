#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "gamedata.hpp"
#include "mainloop.hpp"
#include "platform/gameplay_balance.hpp"
#include "userdata.hpp"

namespace dc2::weapon_build_up {

struct Route {
    int goal;
    // Each evolution from the current weapon, ending at goal.
    std::vector<int> steps;
};

template <typename WeaponLookup>
std::vector<Route> FindRoutes(int current_weapon_id, WeaponLookup get_weapon) {
    if (get_weapon(current_weapon_id) == nullptr) {
        return {};
    }

    std::vector<Route> routes{{current_weapon_id, {}}};
    std::unordered_set<int> seen{current_weapon_id};
    // Walking the result as a queue preserves authored branch order among equally short routes.
    for (std::size_t index = 0; index < routes.size(); ++index) {
        const auto *source = get_weapon(routes[index].goal);
        for (int next : source->buildup_weapon) {
            if (next <= 0 || !balance::AcquisitionAllowed(routes[index].goal, next) || seen.contains(next) || get_weapon(next) == nullptr) {
                continue;
            }
            seen.insert(next);
            auto steps = routes[index].steps;
            steps.push_back(next);
            routes.push_back({next, std::move(steps)});
        }
    }
    routes.erase(routes.begin()); // The current weapon is the starting point, not a selectable goal.
    return routes;
}

// Unlike the goal list, two paths may visit the same intermediate weapon.
// Keep the shortest path first and retain authored order within each length.
template <typename Lookup>
std::vector<Route> Alternatives(int source, int goal, Lookup lookup) {
    std::vector<Route> result;
    std::unordered_set<int> ancestors{source};
    std::vector<int> steps;
    auto visit = [&](auto &self, int id) -> void {
        const auto *data = lookup(id);
        if (!data) return;
        if (id == goal) {
            if (!steps.empty()) result.push_back({goal, steps});
            return;
        }
        std::unordered_set<int> siblings;
        for (int next : data->buildup_weapon) {
            if (next <= 0 || !balance::AcquisitionAllowed(id, next) || !siblings.insert(next).second || !ancestors.insert(next).second) continue;
            steps.push_back(next);
            self(self, next);
            steps.pop_back();
            ancestors.erase(next);
        }
    };
    visit(visit, source);
    std::stable_sort(result.begin(), result.end(), [](const Route &a, const Route &b) {
        return a.steps.size() < b.steps.size();
    });
    return result;
}

inline int CrystalsNeeded(int minimum, int current, int gain) {
    return gain > 0 ? (std::max(0, minimum - current) + gain - 1) / gain : 0;
}

inline bool FollowsPin(const std::vector<int> &pin, int source, const Route &route) {
    auto start = std::ranges::find(pin, source);
    return start != pin.end() && std::equal(start + 1, pin.end(), route.steps.begin(), route.steps.end());
}

inline std::vector<Route> FindRoutes(int current_weapon_id) {
    return FindRoutes(current_weapon_id, GetWeaponInfoData);
}

struct TreeNode {
    int item_id;
    int column{};
    int row{};
};

struct TreeEdge {
    int source;
    int target;
};

struct TreeLayout {
    std::vector<TreeNode> nodes;
    std::vector<TreeEdge> edges;
    std::vector<int> column_counts;
};

template <typename WeaponLookup>
TreeLayout BuildTree(int source, const std::vector<Route> &routes, WeaponLookup get_weapon) {
    const auto *root = get_weapon(source);
    if (root == nullptr) {
        return {};
    }

    TreeLayout result;
    result.nodes.push_back({source});
    std::vector<const CDataWeapon *> definitions{root};
    std::unordered_map<int, std::size_t> indices{{source, 0}};
    for (const auto &route : routes) {
        const auto *weapon = get_weapon(route.goal);
        if (weapon != nullptr && indices.emplace(route.goal, result.nodes.size()).second) {
            result.nodes.push_back({route.goal});
            definitions.push_back(weapon);
        }
    }

    std::vector<std::vector<std::size_t>> outgoing(result.nodes.size());
    for (std::size_t i = 0; i < result.nodes.size(); ++i) {
        for (int target : definitions[i]->buildup_weapon) {
            if (!balance::AcquisitionAllowed(result.nodes[i].item_id, target)) continue;
            const auto entry = indices.find(target);
            if (entry == indices.end() || std::ranges::find(outgoing[i], entry->second) != outgoing[i].end()) {
                continue;
            }
            result.edges.push_back({result.nodes[i].item_id, target});
            outgoing[i].push_back(entry->second);
        }
    }

    // Keep every authored edge in the diagram. Ignore cycle-closing edges only when assigning columns.
    enum class Visit { New, Visiting, Finished };
    std::vector<Visit> visits(result.nodes.size(), Visit::New);
    std::vector<std::size_t> postorder;
    const auto visit = [&](const auto &self, std::size_t index) -> void {
        visits[index] = Visit::Visiting;
        std::erase_if(outgoing[index], [&](std::size_t target) {
            if (visits[target] == Visit::Visiting) {
                return true;
            }
            if (visits[target] == Visit::New) {
                self(self, target);
            }
            return false;
        });
        visits[index] = Visit::Finished;
        postorder.push_back(index);
    };
    for (std::size_t i = 0; i < visits.size(); ++i) {
        if (visits[i] == Visit::New) {
            visit(visit, i);
        }
    }
    for (auto i = postorder.rbegin(); i != postorder.rend(); ++i) {
        for (std::size_t target : outgoing[*i]) {
            auto &column = result.nodes[target].column;
            column = std::max(column, result.nodes[*i].column + 1);
        }
    }

    for (auto &node : result.nodes) {
        const auto column = static_cast<std::size_t>(node.column);
        if (column >= result.column_counts.size()) {
            result.column_counts.resize(column + 1);
        }
        node.row = result.column_counts[column]++;
    }
    return result;
}

inline TreeLayout BuildTree(int source, const std::vector<Route> &routes) {
    return BuildTree(source, routes, GetWeaponInfoData);
}

struct Requirements {
    // Attack followed by the eight weapon attributes. Durability does not gate evolution.
    std::array<int, 9> required{};
    std::optional<std::array<int, 9>> current;
    std::array<int, 3> monsters{};
    std::array<bool, 3> defeated{};
};

inline std::array<int, 9> StatRequirements(const CDataWeapon &target, int target_id = -1) {
    std::array<int, 9> values{};
    values[0] = balance::BuildUpMinimum(target_id, 0, target.status[WEAPON_STAT_ATTACK]);
    for (int i = 0; i < 8; ++i)
        values[i + 1] = balance::BuildUpMinimum(target_id, i + 1, target.attribute[i]);
    return values;
}

inline std::optional<Requirements> GetRequirements(int target_id, const CGameDataUsed *current_weapon = nullptr) {
    const auto *target = GetWeaponInfoData(target_id);
    if (target == nullptr) {
        return std::nullopt;
    }

    Requirements result;
    result.required = StatRequirements(*target, target_id);
    if (current_weapon != nullptr && current_weapon->used_type == USED_ITEM_TYPE_WEAPON) {
        const auto &weapon = current_weapon->data.weapon;
        auto &current = result.current.emplace();
        current[0] = weapon.status[WEAPON_STAT_ATTACK];
        std::ranges::copy(weapon.attribute, current.begin() + 1);
    }
    const bool has_save = GetSaveData() != nullptr;
    for (std::size_t i = 0; i < result.monsters.size(); ++i) {
        const int monster = target->buildup_monster[i];
        result.monsters[i] = monster;
        result.defeated[i] = monster < 0 || !has_save || KillMonsterCount(monster, 0) > 0;
    }
    return result;
}

} // namespace dc2::weapon_build_up
