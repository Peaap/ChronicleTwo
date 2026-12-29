#pragma once

#include "colprim.hpp"

namespace dc2::combat {

// Separate from authored stun, which also drives visual shake and knockback reactions.
inline constexpr int MinimumRecoveryFields = 30;

// Program values shared with lib/action/{attack,movement}. The action timer
// advances before collision, so the sixth field of a 20-step dodge reads 17.
inline constexpr int ChargeRelease = 1202;
inline constexpr int Backflip = 1300;
inline constexpr int PerfectBackflip = 1301;
inline constexpr bool PerfectWindow(int program, float remaining) {
    return program == Backflip && remaining >= 17.0f && remaining < 20.0f;
}

// A single-use attack that already touched the recovering player must not queue a
// delayed hit. Probe a copy so immunity never reports a successful hit to the
// projectile owner, moves its contact point, or consumes another target's hit.
inline bool TrackProtectedContacts(CColPrimMan &manager, bool detect_repeating = false) {
    constexpr int player = 0;
    bool touched = false;
    for (auto &attack : manager.prim) {
        if (!attack.active || !(attack.target & DAMAGE_TARGET_PLAYER) || !attack.param ||
            (attack.param->multi_hit && !detect_repeating) || attack.hit_characters.test(player)) {
            continue;
        }
        auto probe = attack;
        if (probe.IsHit(manager.scene, player)) {
            touched = true;
            if (!attack.param->multi_hit) attack.hit_characters.set(player);
        }
    }
    return touched;
}

} // namespace dc2::combat
