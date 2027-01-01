#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace balance {
struct Rules {
    std::string preset;
    int fp_percent;
    int lure_multiplier;
    int abs_growth_percent;
    bool abs_overflow;
    bool fast_fishing = false;
    bool guaranteed_spheda = false;
    int town_run_percent = 0;
    int abs_ground_seconds = 6;
    bool auto_fishing = false, easy_fishing = false;
    int fish_wait_rate = 1, fish_fight_rate = 1, fish_result_rate = 1;
    bool spheda_revisit = false, fill_ideas = false, complete_scoops = false;
    bool melee = false, guns = false, monica = false, instant_cast = false;
    bool macho_sword = false, aga_sword = false;
    bool aquarium = false, back_rooms = false, companions = false, expeditions = false;
    bool new_game_plus = false;
    bool qol_planner = false;
    int qol_repair = 0;
    bool qol_tracker = false;
    bool qol_inventory = false;
    int qol_magnet = 0;
    bool qol_shopping = false;
    bool qol_photos = false;
    int qol_backups = 0;
    bool qol_history = false;
    int qol_speed = 0;
    int wrench_speed_percent = 100;
    bool skip_chest_scene = false;
    bool train_shortcut = false, perfect_dodge = false, charge_armor = false;
};

// Published at mount or in Home. Campaign code only reads the snapshot.
struct Option { std::string label, source; bool locked; };
std::vector<Option> Options();
bool StepOption(size_t index, int direction);
// The identity and base stats survive when an acquisition route is disabled.
const std::vector<int> &RouteSources(int target);
bool AcquisitionAllowed(int source, int target);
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
