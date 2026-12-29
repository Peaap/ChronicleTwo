#include <array>

#include <gtest/gtest.h>

#include "object/menu/weapon_build_up_plan.hpp"

namespace dc2::weapon_build_up {
namespace {

TEST(WeaponBuildUpPlan, CompareMergedPathsRetainsDetoursAndIgnoresCycles) {
    std::array<CDataWeapon, 6> weapons{};
    weapons[1].buildup_weapon[0] = 2;
    weapons[1].buildup_weapon[1] = 3;
    weapons[1].buildup_weapon[2] = 3;
    weapons[2].buildup_weapon[0] = 3;
    weapons[3].buildup_weapon[0] = 1;
    weapons[3].buildup_weapon[1] = 5;
    weapons[3].buildup_weapon[2] = 99;
    auto lookup = [&](int id) { return id > 0 && id < 6 ? &weapons[id] : nullptr; };
    const auto routes = Alternatives(1, 5, lookup);
    ASSERT_EQ(routes.size(), 2u);
    EXPECT_EQ(routes[0].steps, (std::vector<int>{3, 5}));
    EXPECT_EQ(routes[1].steps, (std::vector<int>{2, 3, 5}));
    const std::vector<int> pin{1, 2, 3, 5};
    EXPECT_FALSE(FollowsPin(pin, 1, routes[0]));
    EXPECT_TRUE(FollowsPin(pin, 1, routes[1]));
    EXPECT_TRUE(FollowsPin(pin, 2, routes[0]));
    EXPECT_FALSE(FollowsPin(pin, 4, routes[0]));
    EXPECT_TRUE(Alternatives(1, 4, lookup).empty());
    EXPECT_EQ(CrystalsNeeded(42, 0, 3), 14);
    EXPECT_EQ(CrystalsNeeded(42, 41, 3), 1);
    EXPECT_EQ(CrystalsNeeded(42, 43, 3), 0);
    EXPECT_EQ(CrystalsNeeded(42, 0, 0), 0);
}

TEST(WeaponBuildUpPlan, FollowsShortestRoutesInAuthoredOrder) {
    std::array<CDataWeapon, 5> weapons;
    for (auto &weapon : weapons) {
        std::ranges::fill(weapon.buildup_weapon, -1);
    }
    weapons[0].buildup_weapon[0] = 1;
    weapons[0].buildup_weapon[2] = 2;
    weapons[1].buildup_weapon[0] = 3;
    weapons[2].buildup_weapon[0] = 4;
    weapons[2].buildup_weapon[1] = 3;
    weapons[3].buildup_weapon[0] = 0;
    weapons[3].buildup_weapon[1] = 4;
    weapons[4].buildup_weapon[0] = 99;
    const auto get_weapon = [&](int item_id) -> const CDataWeapon * {
        if (item_id < 0 || item_id >= static_cast<int>(weapons.size())) {
            return nullptr;
        }
        return &weapons[item_id];
    };

    const auto routes = FindRoutes(0, get_weapon);

    ASSERT_EQ(routes.size(), 4u);
    EXPECT_EQ(routes[0].goal, 1);
    EXPECT_EQ(routes[0].steps, (std::vector<int>{1}));
    EXPECT_EQ(routes[1].goal, 2);
    EXPECT_EQ(routes[1].steps, (std::vector<int>{2}));
    EXPECT_EQ(routes[2].goal, 3);
    EXPECT_EQ(routes[2].steps, (std::vector<int>{1, 3}));
    EXPECT_EQ(routes[3].goal, 4);
    EXPECT_EQ(routes[3].steps, (std::vector<int>{2, 4}));
    EXPECT_TRUE(FindRoutes(99, get_weapon).empty());
}

TEST(WeaponBuildUpPlan, RoundsFractionalThresholdsUpToRequiredIntegerStats) {
    CDataWeapon target;
    target.status[WEAPON_STAT_ATTACK] = 31;
    target.attribute[0] = 10;
    target.attribute[1] = 11;

    const auto values = StatRequirements(target);

    EXPECT_EQ(values, (std::array<int, 9>{28, 9, 10, 0, 0, 0, 0, 0, 0}));
}

TEST(WeaponBuildUpPlan, LayersMergesAfterBothBranchesAndKeepsShortcutEdges) {
    std::array<CDataWeapon, 5> weapons;
    constexpr int links[][3] = {{1, 2, 3}, {3, -1, -1}, {3, -1, -1}, {0, 4, 4}, {-1, -1, -1}};
    for (std::size_t i = 0; i < weapons.size(); ++i) {
        std::ranges::copy(links[i], weapons[i].buildup_weapon);
    }
    const auto get_weapon = [&](int id) -> const CDataWeapon * {
        return id >= 0 && id < static_cast<int>(weapons.size()) ? &weapons[id] : nullptr;
    };

    const auto tree = BuildTree(0, FindRoutes(0, get_weapon), get_weapon);

    ASSERT_EQ(tree.nodes.size(), 5u);
    EXPECT_EQ(tree.column_counts, (std::vector<int>{1, 2, 1, 1}));
    for (std::size_t i = 0; i < tree.nodes.size(); ++i) {
        EXPECT_EQ(tree.nodes[i].item_id, static_cast<int>(i));
    }
    EXPECT_EQ(tree.nodes[1].row, 0);
    EXPECT_EQ(tree.nodes[2].row, 1);
    EXPECT_EQ(tree.nodes[3].column, 2);
    EXPECT_EQ(tree.nodes[4].column, 3);
    constexpr int expected_edges[][2] = {{0, 1}, {0, 2}, {0, 3}, {1, 3}, {2, 3}, {3, 0}, {3, 4}};
    ASSERT_EQ(tree.edges.size(), std::size(expected_edges));
    for (std::size_t i = 0; i < tree.edges.size(); ++i) {
        EXPECT_EQ(tree.edges[i].source, expected_edges[i][0]);
        EXPECT_EQ(tree.edges[i].target, expected_edges[i][1]);
    }
}

} // namespace
} // namespace dc2::weapon_build_up
