#pragma once
#include "georamod_party.h"
#include <array>
#include <initializer_list>
#include <string_view>

namespace party {
struct Reward { const char *label; int item; int quantity; };
struct Assignment { const char *name; int floors; Reward choices[3]; };
struct Catalog {
    const Assignment &operator[](int job) const;
};
inline constexpr Catalog jobs{};
using Result = std::array<unsigned,8>;
Result Query(gm_party_query op, std::initializer_list<int> args);
Result Board(unsigned period, int taken);
const char *CoordinatorName();
const char *Dialogue(std::string_view key, bool pose);
int Coordinate(int index);
int Recovery(gm_ap_reason reason, int count = 1);
int Bonus(int clears);
bool Ready();
} // namespace party
