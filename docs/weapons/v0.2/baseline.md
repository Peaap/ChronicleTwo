# Weapon progression baseline

110 weapons, 129 resolved upgrades, 19 terminal weapons.

Each row uses the lowest modeled Enhanced ABS route. Original uses that same path.

| Route | Alternatives including selected | Levels | Crystals | Enhanced ABS | Original ABS |
|---|---:|---:|---:|---:|---:|
| Battle Wrench → True Battle Wrench → Drill Wrench → Smash Wrench → Stinger Wrench → Poison Wrench → Sigma Breaker → Grade Zero | 2 | 39 | 164 | 15032 | 32960 |
| Turtle Shell Hammer → Frozen Tuna → Cubic Hammer → Digi Hammer → Heavy Hammer → LEGEND | 1 | 36 | 161 | 16024 | 77968 |
| Classic Gun → Trumpet Gun → Bell Trigger → Magic Gun → Question Shooter → Steal Gun → Supernova | 1 | 56 | 260 | 49226 | 81699 |
| Long Sword → Broad Sword → Sax → Brave Ark → Ruler's Sword → Chronicle Sword → Chronicle 2 | 1 | 44 | 191 | 20072 | 29520 |
| Gladius → Cliff Knife → Chopper → Dusack → Claymore → Cross Heinder → Sword of Zeus → Island King | 3 | 46 | 215 | 23120 | 33408 |
| Magic Brassard → Gold Brassard → Crystal Brassard → Platinum Brassard → Destruction Brassard → Satan Brassard → Mobius Bangle → Love | 17 | 53 | 262 | 35851 | 56038 |

Across all trees, 90 paths connect starting weapons to final upgrades. Fishing rods use FP and are excluded.

Standalone entries without incoming or outgoing upgrades are Handy Stick (9), Royal Sword (110), Wrench (387).

## Enhanced melee

Both paths below begin with Battle Wrench → Drill Wrench → Smash Wrench. The benchmark above also considers the True Battle Wrench detour.

| Destination | Previous Enhanced ABS | Current Enhanced ABS | Levels | Crystals |
|---|---:|---:|---:|---:|
| Grade Zero | 21728 | 15912 | 40 | 164 |
| LEGEND | 44104 | 15904 | 40 | 173 |

Attack below is physical attack before defense and elemental modifiers. Wear is the branch multiplier on normal WHP loss. Stored stats, synthesis and monster gates are unchanged.
LEGEND gains one effective point per three raw points over 300 before its branch modifier. The other presets use raw attack and the original requirements.

| Weapon | Base → effective attack | Max effective attack | Wear |
|---|---:|---:|---:|
| Stinger Wrench | 55 → 69 | 138 | 125% |
| Cubic Hammer | 57 → 54 | 104 | 75% |
| Poison Wrench | 88 → 110 | 156 | 125% |
| Digi Hammer | 90 → 86 | 119 | 75% |
| Sigma Breaker | 101 → 126 | 188 | 125% |
| Heavy Hammer | 101 → 96 | 143 | 75% |
| Grade Zero | 150 → 188 | 375 | 125% |
| LEGEND | 150 → 143 | 348 | 75% |

## Enhanced guns

Automatic rates assume uninterrupted fire. Single-shot recovery is added after the animation. Wear scales the existing WHP cost, including the projectile's hit divisor.

| Gun | Base → effective attack | Max effective attack | Cadence | Wear |
|---|---:|---:|---|---:|
| Steal Gun | 105 → 105 | 150 | 33 ms recovery | 85% |
| Supernova | 150 → 150 | 366 | 67 ms recovery | 70% |
| ↳ Above 300 raw attack | 1 per 3 points | | | |
| Desperado | 110 → 99 | 135 | 10.91 shots/s | 105% |
| Last Resort | 150 → 120 | 241 | 12.00 shots/s | 110% |
| Twin Buster | 101 → 121 | 180 | 267 ms recovery | 120% |
| Sigma Bazooka | 149 → 216 | 452 | 333 ms recovery | 140% |

## Monica's swords and armbands

Enhanced casts at full power on every release. Attack here excludes the spell multiplier and innate abilities.

| Weapon | Base → effective attack | Max effective attack | Wear |
|---|---:|---:|---:|
| Ama no Murakumo | 99 → 114 | 178 | 120% |
| Dark Cloud | 150 → 158 | 315 | 110% |
| Big Bang | 101 → 101 | 152 | 85% |
| Atlamillia Sword | 149 → 142 | 285 | 70% |
| Garayan Sword | 53 → 56 | 117 | 75% |
| Mardan Garayan | 102 → 107 | 159 | 75% |
| 7 Branch Sword | 88 → 97 | 187 | 80% |
| Cross Heinder | 100 → 95 | 147 | 85% |
| 7th Heaven | 123 → 135 | 330 | 115% |
| Sword of Zeus | 147 → 162 | 330 | 115% |
| Chronicle Sword | 111 → 111 | 152 | 105% |
| Chronicle 2 | 150 → 150 | 300 | 115% |
| Muramasa | 149 → 194 | 390 | 135% |
| Shining Bravado | 99 → 94 | 143 | 85% |
| Island King | 150 → 180 | 439 | 150% |
| Griffon Fork | 148 → 163 | 330 | 115% |
| Goddess Brassard | 101 → 106 | 158 | 110% |
| Satan Brassard | 101 → 111 | 165 | 120% |
| Mobius Bangle | 150 → 135 | 270 | 70% |
| Angel Shooter | 150 → 180 | 360 | 120% |
| Star Armlet | 101 → 111 | 165 | 120% |
| Sun Armlet | 101 → 96 | 143 | 85% |
| Five-Star Armlet | 150 → 173 | 575 | 145% |
| Love | 150 → 143 | 348 | 85% |

## Interpretation

Start from a fresh weapon with its initial synthesis points. Spend one point per crystal, level until each upgrade is affordable and carry surplus points forward. Assume exact ABS gains, all monster gates met, unlimited crystals and no specialist, gems or sacrificed weapons. Results model this strategy only. Play time and damage dealt require gameplay measurements. Edge requirements and step costs use Enhanced.

Edge gaps start from factory stats. Routes carry capped stats forward. See [weapons](weapons.csv) for terminal weapons and stat caps, [edges](edges.csv) for requirements and monster IDs, [routes](routes.csv) for alternative paths and supplies, and [steps](steps.csv) for individual Enhanced upgrades on the six selected routes.

## Checks

No missing targets, cycles, family changes, impossible stat gates or blocked benchmark routes detected.
