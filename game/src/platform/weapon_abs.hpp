#pragma once
#include "platform/gameplay_balance.hpp"

class CUserDataManager;

namespace weapon_abs {
// Level 0 and +1 cost the base amount. Round once after applying the full slope.
inline int Requirement(int base, int level) {
    return balance::Requirement(base, level, balance::Get().abs_growth_percent);
}

void UpdateLegacyGauges(CUserDataManager &user);
} // namespace weapon_abs
