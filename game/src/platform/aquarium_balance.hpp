#pragma once

#include "platform/gameplay_balance.hpp"
#include <algorithm>

int FinnyCrystalCount();

namespace balance {
struct Aquarium {
    bool enhanced;

    // Early training accelerates only the stat targeted by this meal or bout.
    constexpr int Gain(int current, int amount = 1) const {
        return enhanced && amount == 1 && current < 40 ? std::min(2, 40 - current) : amount;
    }

    constexpr int Inherit(int a, int b) const {
        return std::clamp(std::max(a, b) + std::min(a, b) / (enhanced ? 5 : 7), 0, 100);
    }

    constexpr int RaceStamina(int stamina, int entries) const {
        if (!enhanced) {
            return static_cast<int>(float(stamina) - 0.1f * float(entries - 1) * float(stamina));
        }
        const int penalty = std::clamp(entries - 1, 0, 8) * 5;
        return (stamina * (100 - penalty) + 50) / 100;
    }

    // Ranking has already credited this final. The second win saturates the counter.
    constexpr int CrystalCount(int race, int rank, int wins) const {
        return enhanced && race >= 0 && race < 4 && rank == 0 && wins == 2 ? 3 + race : 0;
    }

    // Only the unlimited first-place group. Never alter first/second wins, other
    // placements or unrelated prizes supplied by a data pack.
    constexpr int RepeatStack(int race, int wins, int item, int quantity) const {
        if (!enhanced || wins != 2) return quantity;
        if (race == 1 && item == 182) return std::min(quantity, 4); // Sea Dragon Crystal
        if (race == 2 && item == 183) return std::min(quantity, 7); // Power Crystal
        if (race == 3 && item == 391) return std::min(quantity, 1); // Final Bomb
        return quantity;
    }
};

inline Aquarium AquariumRules() { return {Get().preset == "Enhanced"}; }
} // namespace balance
