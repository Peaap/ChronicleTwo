#pragma once
#include <filesystem>
#include <string>

namespace balance {
struct Rules {
    std::string preset;
    int fp_percent;
    int lure_multiplier;
    int abs_growth_percent;
    bool abs_overflow;
    bool fast_fishing = false;
    bool guaranteed_spheda = false;
};

// Loaded once before the first save and held constant for the whole session.
const Rules &Get();
struct WeaponModifiers {
    int attack_percent = 100;
    int wear_percent = 100;
    int soft_cap = 999;
    int excess_divisor = 1;
    int Attack(int raw) const;
    float Wear(float raw) const { return raw * (wear_percent / 100.0f); }
};
using Melee = WeaponModifiers;
Melee MeleeFor(int item);
WeaponModifiers MonicaFor(int item);
struct Gun : WeaponModifiers {
    // Authored steps. Automatic weapons use interval, single shots use recovery.
    float interval = 0;
    int recovery = -1;
};
Gun GunFor(int item);
// Stat 0 is raw attack. Stats 1 through 8 are the Build Up attributes in table order.
int BuildUpMinimum(int target, int stat, int base);
void Load(const std::filesystem::path &profile);
int Requirement(int base, int level, int growth);
bool KnownGauge(int base, int level, float maximum);
} // namespace balance
