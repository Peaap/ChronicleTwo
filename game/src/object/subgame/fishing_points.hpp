#pragma once
#include "platform/gameplay_balance.hpp"

namespace fishing {
// Round the bonus on the original whole-point reward before doubling for lures.
inline int CatchPoints(float size, float width_rate, float species_rate, bool lure) {
    const auto &rules = balance::Get();
    const int base = static_cast<int>(width_rate * (species_rate * size));
    const int points = (base * rules.fp_percent + 50) / 100;
    return points * (lure ? rules.lure_multiplier : 1);
}
} // namespace fishing
