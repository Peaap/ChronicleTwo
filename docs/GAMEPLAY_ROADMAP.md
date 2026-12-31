# Windows-native gameplay roadmap

> This planning record includes earlier implementations and proposed features. Check the [changelog](../CHANGELOG.md) for shipped versions and the [Home guide](PC.md) for current controls.

Proposed release order. Version numbers mark milestones, with no dates promised. Each milestone should be playable on its own. Targets marked (proposed) are starting points to adjust after the first measurements.

## Where we are
The Enhanced preset awards 115% fishing points, keeps the 2x lure multiplier, uses linear ABS growth (+0 and +1 cost the base amount, then each level adds 25% of the base, rounded once on the total increase) and carries excess ABS forward. The Build Up planner finds shortest routes, and the tree layout supports merging branches. All of this stays.


## Before v0.2 — Safety and baselines (automated checks passed, playtime baselines pending)
**Player goal** — Try new features without risking a save.

- Route campaign saves, autosaves and launcher loads directly through PC slot operations. Keep the checksummed JSON format and isolate historical import and compatibility code.
- Define versioned, per-slot data for anything new, with a recovery path.
- Keep developer statistics opt-in, local and separate from saves. Record session time and preset, floor entry and exit, ABS earned and weapon levels, fishing points, Spheda attempts and outcomes, durability, damage, companion usage and bonuses, clear times and deaths. Distinguish floor exits from victories. Report totals and rates only for measured activity.
- Compare identical runs across presets and verify that enabling statistics leaves rewards and save state unchanged.
- Back up each existing slot before its first overwrite under a new progression schema. Reading a slot leaves it unchanged.
- Preserve progression under Original and disabled features. Refuse future progression versions. Decide how to display unavailable gear before introducing new IDs.
- Record baselines on Enhanced: time to reach a few benchmark weapons, fishing and Spheda rewards per hour, and ABS per floor.
- Verify a return to a partly explored floor through both replays below. Keep entrances gated until the real bonus-floor design is ready.

**Done when** — an older save survives upgrade, preset change and recovery, and the back floor test has a yes or no answer.

### First implementation

The campaign menu, launcher load and autosave path use the PC slot catalog. The JSON document keeps the existing checksum and adds `pc.progression` with a version and data object. Old files start with empty data. Legacy imports, the title's Extras checks and separate photo albums still have compatibility code.

**Recovery** — The Phase 23 Windows test build checks the rolling copy in `saves/save-recovery/` when a slot is truncated or fails its checksum. The first-overwrite archive remains in `saves/before-progress-v1/`. Keep a separate copy of the profile before manual repairs. See [campaign save recovery](port/save-recovery.md) for the restart rules and test procedure.

**Developer statistics** — Set `$env:DC2_GAMEPLAY_STATS = '1'` in PowerShell before launching the game from that shell. Remove the variable with `Remove-Item Env:DC2_GAMEPLAY_STATS` to turn recording off for subsequent launches. Each run writes a local CSV under `saves/gameplay-stats/`. From the checkout, run `./tools/pc-build/gameplay_report.ps1 -Path <session.csv>` for per-visit totals.

The CSV records the active rules, companion at entry, ABS pickups, weapon levels, fusion points, specialist bonuses, repair uses, wear, Build Ups, monster HP loss, hit knockouts, death transitions, credited FP and Spheda results. A weapon ID of -1 means unattributed. A visit ends on mode change or normal shutdown. Only the dungeon clear event sets a clear time. Spheda results distinguish a win, running out of strokes and leaving with strokes remaining. Medals count the dungeon award event. A course setup alone never counts as a win.

Use `-View Session` for the whole run including fishing outside dungeons, `-View Weapons` for weapon totals, `-View Damage` to group damaging hits by weapon, level and monster type, or `-View Upgrades` for timestamps and intervals between consecutive Build Ups. Intervals include other activities. Weapon IDs group copies of the same model. Damage measures HP removed, excluding overkill. Ended attempts exclude holes still underway. Use `-RealTime` only for complete, normal-speed sessions dedicated to the activity. Rates use the whole session including menus. Accelerated replays verify behavior but cannot establish player hours.

**Regression checks** — After a Windows build, run `python tools/pc-build/verify_progression.py` for isolated three-process excursions with statistics off and on under Enhanced, Original, Custom and Hardcore. Each pair compares both complete save documents and requires a single 3 ABS event across the logged launches. This small reward stays below the first threshold. The NativeGame tests exercise level crossings, surplus ABS and preset conversions. The SaveSlotTest suite cycles an older slot across presets, restores the first backup and reloads it. Run `./tools/pc-build/test_gameplay_report.ps1` to check the five report views. Add `--stats` to `tools/timing_replay.py` to retain each replay CSV.

**Weapon baseline** — Keep the [six pre-v0.2 benchmark routes](weapons/baseline/baseline.md) as a historical reference. Regenerate the current comparison with `python tools/weapons/balance.py --out docs/weapons/v0.2`. Run `python tools/weapons/test_balance.py` to check rounding, gates, routes and the Battle Wrench upgrade. The crystal model gives a reproducible ABS comparison. Normal-speed Enhanced play sessions are still needed for real route times and reward rates.

**Unavailable equipment policy for future IDs** — Retain the item ID and all earned stats when its feature is disabled. Mark it unavailable and block equipping, sale and synthesis until re-enabled. No new gear IDs are introduced in this milestone.

**Verification results** — With seed 1234 the eight excursion runs produced identical file hashes for each corresponding slot. Each logged run awarded 3 ABS once. The separate in-memory return passed 120 further updates. The weapon combat replay produced the same swap, sound, damage and charge checkpoints with statistics enabled and disabled. The Enhanced fishing replay landed one fish for 56 FP. The bonus Spheda replay recorded one win and score 9. The bounce replay returned to the ball without counting a completed hole. The bonus score is separate from dungeon medal rewards.

**Back floor feasibility** — The in-memory snapshot is separate from arrival autosaves. Run `pwsh -File tools/pc-build/test_floor_snapshot.ps1 -Seed 1234` after building. This uses an isolated profile under `windows-native-build/launcher-check` and records the route in gameplay statistics. Inspect `load.log` and the three PNGs under the run's `saves` directory.

The replay loads Rainbow Butterfly Wood floor 4, opens a test chest through the event script, forces one monster through death processing, wounds another, reveals a cell and places a pickup. It unloads the floor, spends 45 controllable updates on floor 3, checks that the wrong floor rejects restoration, changes money and returns through normal floor generation. The saved seed rebuilds the layout. The test compares map, loot, monsters, player, camera, events, campaign JSON and RNG immediately, then checks the reward, kill count, dead and wounded monsters and revealed cell for 120 more gameplay updates.

**Save and restart** — Run `pwsh -File tools/pc-build/test_floor_snapshot.ps1 -Restart -Seed 1234`. The first process opens another chest on the excursion for two Gun Repair Powders, adds 137 Gilda and 3 melee ABS as test values, and writes a new campaign slot. The second loads that slot from the title, checks the opened chest, returns and saves to another slot. The third loads the returned floor. The replay checks reward counts and compares the complete serialized player records from both slots.

The current campaign owns rewards, spending and equipment changes. Returning restores the parent's floor record and scene without adding a second copy of the rewards. An excursion save contains the active scene and its suspended parent in `pc.progression.data.dungeonSnapshot` under the existing slot checksum. The parent is discarded on successful return. Version 1 uses Windows x64 scalar representations in field order. Increment its version when changing field types, order or encoding. Regular dungeon arrivals still use floor-entry saves.

This is a controlled excursion with the same active character. Real bonus-floor entrances, character switching during the excursion, live script stacks, transient effects and mid-combat saves remain outside the test. Boss maps and held or flying pots are excluded.


## v0.2: FIRST WEAPON FORK
**Player goal** — Choose a weapon for the way it plays and see how to reach it.

**Implemented in Enhanced** — [Wrench and hammer comparison](weapons/v0.2/baseline.md). The planner shows the modifiers and checks the same thresholds as Build Up. Original, Hardcore and Custom keep the previous rules. Switching presets preserves stored weapon stats.

- Stinger Wrench through Grade Zero gains 25% physical attack and costs 25% more WHP per hit. Sigma Breaker needs 42 Cyclone, down from 108. Sylph and Star Tortoise are still required.
- Cubic Hammer through LEGEND trades 5% physical attack for 25% less wear. Above 300 raw attack, LEGEND gains one effective point per three points before the modifier. Heavy Hammer needs 72 Exorcism. LEGEND needs 108 Exorcism and 45 each in Cyclone, Beast and Scale.
- From Battle Wrench through Drill Wrench and Smash Wrench, the model estimates 15,912 ABS to Grade Zero and 15,904 to LEGEND. Both need 40 level-ups under the crystal-only assumptions in the comparison.

Run `./tools/pc-build/test_melee_branches.ps1` after building. The seeded dungeon replay uses 60 attack, 40 durability, no elements or special abilities and monster type 188. Original first hits dealt 32 and 38 damage at 0.40 WHP each. Enhanced dealt 47 for 0.50 WHP with Stinger Wrench and 34 for 0.30 WHP with Cubic Hammer. These are individual hits, not sustained damage estimates.

### Enhanced guns — first tuning pass, native 60 Hz replay checked

| Route | Physical attack | Firing cadence | WHP wear |
|---|---:|---|---:|
| Steal Gun → Supernova | unchanged up to 300 | 1 → 2 recovery steps | 85% → 70% |
| Desperado → Last Resort | 90% → 80% | 2.75 → 2.5 steps per shot | 105% → 110% |
| Twin Buster → Sigma Bazooka | 120% → 145% | 8 → 10 recovery steps | 120% → 140% |

Each step is 1/30 second. Single-shot recovery follows the firing animation. Supernova receives one effective attack point per three raw points above 300. This leaves Sigma Bazooka the highest physical attack ceiling. The weapon tables, Build Up gates and saved stats stay unchanged.

**Build Up planner**

- Confirm a goal in Details to compare routes side by side. Left and right change the selected route in gold. Triangle switches between Compare and Needs. Single-route goals open Needs directly.
- Confirm in either view to pin or unpin the selected path. Each weapon family shares one pin across the profile's save slots in `saves/weapon-plan-<family>.txt`. Opening the planner from a weapon on that path restores the remaining steps.
- Needs estimates the next upgrade from current stats, carried crystals, synthesis points and remaining monster gates. It lists possible drops and the base cost of missing crystals at Star Items. Level gains, discounts and other synthesis materials can change the actual cost.
- Run `tools/pc-build/test_weapon_plan.ps1` after building to capture the True Battle Wrench detour, restart, replace the pin and remove it in a disposable profile.

**Done when** — both routes are reachable, the preview matches the real upgrade, and neither route wins on both damage and durability.


## v0.2.5: ALL FOUR WEAPON FAMILIES
**Player goal** — Get the same real choices with every weapon type.

**Automated coverage** — The current tables contain 110 weapons, 129 links and 19 terminal weapons. With `DC2_GAME_SRC` set as below, `NativeGame.EveryEnhancedUpgradeSurvivesSaveReload` loads the campaign tables and English names, raises each source to the planner thresholds, checks the game's stat gate, transforms the weapon and round-trips all 129 results through the JSON save codec. It checks halfway ABS progress and the complete weapon payload. The fixture supplies the stats directly. Monster availability, material acquisition and time to reach a goal still need campaign play.

**Monica, native 60 Hz replay checked** — Enhanced skips spell charging and its visual effect. Each spell uses the former full-power multiplier (1.3) at the normal casting cue, including repeat casts. Sword charge attacks and other presets retain their previous behavior.

- Island King trades 50% more wear for 20% more attack, with one point per three above 300 before scaling. Muramasa favors burst damage at lower investment. Atlamillia Sword trades 5% attack for 30% less wear. Chronicle 2 retains Critical and Stop.
- Five-Star Armlet favors damage (+15% attack, +45% wear). Love keeps Heal and trades 5% attack for 15% less wear with the same diminishing returns above 300. Mobius Bangle favors endurance. Angel Shooter favors damage before the final upgrade.
- Confirmed equal power on tap, prolonged aim and repeat casts, with one projectile and WHP charge per animation. Check for lingering glow after cancel or gear swap in a visual playtest. Compare sustained damage and repair frequency before finalizing these values.

Run `python tools/weapons/replay_branches.py` from the checkout after staging the Windows-native build. The 23 offscreen trials use separate profiles, dungeon 3:1, seed 1234, native 60 Hz and interpolation off. For WSL cross-built Luau runtime tests, set `$env:DC2_GAME_SRC = (Resolve-Path game/src).Path` from the checkout before starting the test executable.

| Enhanced gun | Ticks between shots | Shots per simulation second |
|---|---:|---:|
| Steal Gun | 25 | 2.40 |
| Supernova | 27 | 2.22 |
| Desperado | alternating 5 and 6 | 10.91 |
| Last Resort | 5 | 12.00 |
| Twin Buster | 39 | 1.54 |
| Sigma Bazooka | 43 | 1.40 |

The single-shot guard prevents consecutive fields from spawning duplicate projectiles in all presets. Repeated presses at ticks 15, 47, 79, 111 and 143 spawned spells at 25, 58, 90, 122 and 154 with Mobius Bangle, Angel Shooter, Five-Star Armlet and Love. These checks measure simulation cadence and pre-defense spell damage. Enemy HP can cap observed hit damage.

- Inventory the wrench, gun, sword and armband trees: requirements, caps, innate abilities, earliest materials and competing routes.
- Fix dead ends, impossible requirements and upgrades that lose their purpose immediately.
- Use existing weapons only. Branches can change requirements, routes and stats without new art.

**Done when** — every intended goal is reachable, final weapons stay useful, ABS carries through multiple levels, and each changed branch upgrades, saves and reloads correctly. Time to benchmark weapons stays within 10% of Enhanced (proposed).


## v0.3: MINIGAME BALANCE
**Player goal** — Failing costs less, and repeated success is worth it.

- **Spheda implemented** — After running out of shots on a dungeon floor, choose Yes to return to the tee or No to finish. The same ball, cup, colors and initial par return. Extra shots apply once. Bonus courses keep their existing flow. Wins show the shot count and the profile's best for the stage and floor. Scores are shared across slots and handicaps in `saves/spheda/<stage>-<floor>.txt`.
- **Spheda replay coverage** — Run `tools/timing_replay.py` with `--case spheda --case spheda-score --case spheda-retry --case spheda-best --case spheda-repeat --stats` and the usual executable, data and output arguments. The last three cases stage dungeon rules on a fixed test lane. The retry starts another shot at the same coordinates 555 native ticks after exhaustion (9.25 seconds including scripted input delay). First clear gives one medal and selects prize 0. A seeded repeat clear selects prize 1 and gives no medal. Check actual chest collection and reload on a campaign floor separately.
- **Fishing audit** — [18 species by pull strength](weapons/v0.3/fishing.md), regenerated with `python tools/weapons/fishing_balance.py`. The Enhanced lure multiplier doubles the rounded reward, and the lure rod halves the base waiting terms. Measure complete sessions including failed casts before changing FP.
- **Aquarium and Finny Frenzy implemented in Enhanced** - [Training, breeding and repeat prize choices](weapons/v0.3/finny.md). Each class keeps its first prize. Repeat class winners can exchange the listed prize for common crystals.
- **Prize verification** - The Finny ceremony replay exercises controller choice, cancellation, full-bag transfers, the next prize table and two campaign loads. The Spheda replays check the retry and prize selection separately.
- **Repeat payout pass** - [Replay-based rates and limits](weapons/v0.3/rewards.md). Enhanced caps unlimited Junior, Senior and Master first-place stacks. Fishing FP and campaign Spheda stacks retain their prior values. The model compares successful runs. Campaign earnings including losses, fish preparation, travel and festival availability still need playtest measurements.

**Done when** — a Spheda retry takes under 10 seconds (proposed), no payout duplicates on retry or reload, no minigame is far ahead of the others in rewards per hour, and swing, fish and race speeds are unchanged at native 60 Hz.


## v0.4: PARTY MEMBER OVERHAUL
**Player goal** — Recruiting is worthwhile, and the active companion is still an important choice.

- **Weapon specialists.** Highlight the active companion in Character to preview the bonus. Cedric covers wrenches and hammers, Milane swords, Gerald guns and Lin armbands. Each matching weapon level can grant one extra synthesis point and one random attribute point with room to grow. The dungeon level-up banner totals the actual bonus from that pickup, including multi-level gains. A capped reward is omitted. These existing bonuses apply across presets.
- The overhaul keeps the original weapon curve, recruitment and housing rules. It adds no save fields. The preview and bonus line are currently English. Check the Character screen with `tools/input/character-mouse-cedric.input` at frame 605 in town 10. Run `NativeGame.PartySpecialistCreditsOnlyActualGainsAcrossLevelsAndSwitches` for the reward and save checks.
### Travelling party (Enhanced and Custom)

In the English Character menu press Square at portrait selection. Left and Right browse recruits. Up and Down choose an action, Confirm applies it and Cancel returns to the portraits. Choose Standby before sending a party member away. Make active swaps a support or reserve recruit with the leader and closes the screen to refresh commands. Lin stays under story control.

- Active retains commands. Support shares passive effects such as weapon training or Borneo's extra drops. Reserve recovers AP and can swap into active duty.
- Each traveller gains 2% weapon ABS per regular floor cleared, capped at 6% after three clears. Only the highest bonus applies. Clearing the same floor on another run counts. Back rooms award no additional clear. Residents grant no bonuses.
- Each traveller recovers 2% of maximum AP per lethal hit, 3% per chest opened, 25% per medal or floor clear and 100% on a boss kill or entering a passenger car. Fractional points accumulate. Command costs are unchanged.
- Rosé joins the trains in Chapter 2. In Chapter 8 she moves to the Zelmite Mine gate in Palm Brinks once the opening scene unlocks it. Three rotating offers refresh at 00:00, 06:00, 12:00 and 18:00 on the in-game clock. Up to two expeditions can be away at once. Returned companions hold their rewards without occupying an active slot. Floor clears advance trips independently of the board. Each can be taken once per rotation. The board draws different categories without replacement, weighted as below. Gems and coins draw uniformly within their category. The weights are for the first draw.
- Crystal Hunt and the guaranteed Power Crystal remain available in addition to the rotating offers. A hunt secretly selects one of nine non-Power crystal types at dispatch, keyed by rotation and companion. Both crystals match. Reloading or a failed collection keeps the same result.
- The board and pending assignments persist in saves. If the whole stack cannot fit, collection remains pending. Previously dispatched trips retain their original route IDs. Old research progress stays visible in the bestiary, with no new notes granted.

| Offer | Floor clears | Reward | Weight |
| --- | ---: | --- | ---: |
| Stamina Drink | 2 | 3 drinks | 28 |
| Resurrection Powder | 3 | 1 powder | 22 |
| Gem | 4 | 1 of 14 gems or stones | 30 |
| Coin | 4 | 1 of 10 coins | 15 |
| Level Up Powder | 5 | 1 powder | 5 |
| Crystal Hunt | 4 | 2 matching random crystals | Always |
| Power Crystal | 5 | 1 Power Crystal | Always |

Run `tools/pc-build/test_party_loop.ps1` after building to check the dungeon clear, Sindain placement and reload.

## v0.5: BACK FLOORS
**Player goal** — Find a hidden route, take a risk for better loot, then return.

**Enhanced back rooms.** The generator places an extra floor exit on eligible combat floors. Its map tile is cyan and follows ordinary map discovery. A different monster carries a Back Room Key on each eligible floor. As Max or Monica, stand on the cyan tile and press Square (Use Item) and select the Back Room Key. This picker stays manual even when Auto-use event items is enabled. Cancelling or picking another item leaves you on the main floor without spending it. The key works for repeat visits on this floor and clears when you leave the floor. The regular exit still uses its own section key. There is no kill quota. Boss maps and fixed challenge layouts are excluded.

| Dungeon | Normal exit key | Possible gems | Possible weapons (melee, gun, sword, armband) |
| --- | --- | --- | --- |
| Underground Channel | Key Handle | Garnet, Amethyst, Aquamarine | Drill Wrench, Trumpet Gun, Broad Sword, Gold Bangle |
| Rainbow Butterfly Wood | Fairy Saw | Emerald, Peridot, Topaz | Drill Wrench, Bell Trigger, Cliff Knife, Bandit Bangle |
| Starlight Canyon | Giant Meat | Topaz, Turquoise, Amethyst | Crusher Wrench, Magic Gun, Shamshir, Crystal Bangle |
| Ocean's Roar Cave | Luna Stone | Aquamarine, Pearl, Sapphire | Cubic Hammer, Grenade Launcher, Serpent Sword, Platinum Bangle |
| Mount Gundor | Magma Rock (1–16), Rope (17+) | Garnet, Ruby, Topaz | Stinger, Dark Viper, Brave Ark, Spirit Bangle |
| Moon Flower Palace | Queen's Watering Pot | Diamond, Opal, Pearl | DigiHammer, Soul Breaker, Ruler's Sword, Destruction Bangle |
| Zelmite Mine | Trolley Oil | Diamond, Ruby, Sapphire | Heavy Hammer, Twin Buster, Big Bang, Goddess Bangle |

- Generated bonus areas target three rooms. Starlight Canyon uses its own preset terrain. Guards have 50% more HP and double the usual ABS and money rewards. The map reveals their locations.
- Defeat the guards to reveal a chest nearby. A fixed roll per visit gives 40% synthesis crystals from a dungeon-specific pool, 20% repair supplies for melee weapons, guns or armbands, 20% gems and 20% weapons. Supply and crystal stacks start at three, rise to four at chapter or dungeon 3 and five at chapter or dungeon 6, whichever comes first.
- The chest waits for the whole reward to fit. With a full bag, an existing stack can still accept the complete payout. If only part fits, make room and try again. The lid animation does not spend the claim. The grant and spent state change together.
- Press Square on the cyan return tile to leave for free. Holding L2 for 40 updates also works in either direction. Travel works both ways. Each side keeps its own chests, loose items and exploration. Enemies repopulate on a switch. The bonus chest pays once per floor visit.
- Both maps are prepared at floor setup. Switching rebinds tiles and actors within the same dungeon loop. The inventory, party, gear, money and floor timer stay live. Knockout uses the dungeon rules. Only older suspended saves use the legacy return code.
- Autosave runs on normal floor arrival. Entry into the back area, opening the chest and returning never trigger a save. A manual dungeon save includes the inactive side alongside the active floor data.
- Run `tools/pc-build/test_back_floor.ps1 -Stage 1 -Floor 4 -Seed 1234 -CheckGate -FullBag` with the game data available. Use `-Data` to override its path. This isolated replay simulates enemy deaths and checks travel, rewards, manual saves and the arrival autosave. Run `tools/pc-build/test_back_floor_matrix.py --data <data-directory> --full-bag` for floor coverage.

## v0.6: BOSS REMATCHES AND CHALLENGE FLOORS

**Deferred.** The following describes the earlier trial design. Challenge selections are unavailable at the back room gate.

**Player goal** — Give finished weapons and developed parties something worth taking on.

**Enhanced mode** — Defeat three enemies on an eligible regular floor. Stand inside the double ring as Max or Monica. R2 cycles between the ordinary back floor, Rush and unlocked rematches. Left/right selects a boss, L1 changes difficulty and up/down picks one rule. Hold L2 to enter or retreat. The ordinary back floor spends the entrance. Trials allow retries.

Rush gives you 60 seconds to defeat three double-health guards. Boss rematches use the original battle arenas and your own equipment. The battle list follows the 24 combat entries in the event viewer, excluding fishing, Spheda and the Flotsam minigame.

| Arena group | Battles |
| --- | --- |
| Underground Channel | Linda, Halloween |
| Rainbow Butterfly Wood | Butterfly, Trentos |
| Starlight Canyon | Memo Eater, Gaspard and Fire, Lapis Garter |
| Ocean's Roar Cave | Puppet Shigura, Jaming and Shingala, Sea Dragon |
| Mount Gundor | Death Ark, Gaspard II, Monster Gaspard, Inferno |
| Moon Flower Palace | Sirus, Emperor Griffon (three forms), Dream Spiral I–V, Dark Element |
| Zelmite Mine | Metal Flotsam, Dark Genie |

Clear the corresponding floor to unlock a battle. The two Gundor Gaspard fights share floor 22. Sirus uses the first Palace floor clear, the Palace finale fights share floor 27, and Dark Genie becomes available when the final floor opens because the ending leads to credits.

| Tier | Enemy HP | Attack | Rush / boss Gilda |
| --- | --- | --- | --- |
| Normal | 100% | 100% | 300 / 750 |
| Hard | 150% | 125% | 600 / 1,500 |
| Extreme | 200% | 150% | 900 / 2,250 |

Choose Open or one challenge for 50% more Gilda. No healing checks increases to either hero's HP. Melee only rejects ranged shots and ranged hits. Ranged only rejects melee hits. Thrown damage breaks either weapon restriction. Limited durability allows 10 WHP of cumulative weapon wear, even if repaired. Breaking a rule forfeits the attempt.

Rank uses controllable gameplay time in 60 Hz fields. Platinum, Gold and Silver require at most 15/30/45 seconds in Rush or 45/90/135 seconds for bosses. Other successful clears get Bronze. Each save tracks the fastest time separately for each encounter, tier and rule. Rush records are per parent floor.

Bronze through Platinum grant 1–4 synthesis points on the entering hero's melee weapon, multiplied by the tier number (1–3) plus one for a rule. Improvements pay the difference. A capped weapon can collect the outstanding amount on another clear. Extreme Platinum with a rule earns an exclusive permanent Crest on that record. Gilda repeats up to the wallet cap. Retreat, defeat, rule failure and timeout restore the checkpoint without a prize. Trial saves are disabled.

**Verification** — Run `tools/pc-build/test_trials.ps1` with -Data pointing to the extracted data. Add -Boss for Halloween, -Tier 0–2 and -Rule 0–4 in the order above. Use -Outcome ko, retreat, violation or timeout for failure paths. Only Rush has a timeout. Run `python tools/pc-build/test_trial_matrix.py --data PATH` while the build is idle to exercise the 24 routes. The disposable fixtures simulate defeats and Griffon phase transitions. They do not play through combat or verify campaign unlocks.

## LATER (planned separately, after v0.6 has been played)

### New weapons
- Waits until there is a way to make models, animations and icons.
- Add new weapon IDs only after inventory, model, animation, icon and save support are verified.

## v0.7: New Game Plus

After the Chapter 8 Dark Genie fight, the final credits image offers New Game+. Choose Yes to carry your current equipment and training into a separate file, then load the gold NG+ tile from **Continue**. No is selected by default and leaves your files unchanged. The movie viewer and boss rematches do not offer conversion.

- The new file begins at the prologue. Keep equipped weapons and clothes, spare weapons, clothing and Ridepod parts from the bag and overflow, fitted Ridepod parts, costume collection and monster badges.
- Companion training returns on recruitment. Recruitment, active party, towns, quests, story, dungeon progress, play time, consumables, HP upgrades, money and trial records start over.
- The original file stays separate. NG+ campaigns protect their source slots against manual overwrite. The normal shared autosave still rotates.
- A gold NG+ badge identifies the campaign on manual and automatic save tiles. The permanent flag lives in pc.progression.data.ngplus.active. Only the initial slot has the opening marker, consumed in memory on starting the prologue.

## v0.8: Endless dungeon and weapon ascension
- Reuse the bonus floor generator for escalating runs with periodic exits and boss checkpoints.
- Challenge rewards buy capped specializations for final weapons.
- Test long runs, checkpoint recovery and power growth before opening more tiers.


## RELEASE RULES FOR EVERY MILESTONE

### Settings
- Use the shared balance catalog and **Home → Gameplay**.
- Enhanced stays the default, Original rules are preserved for existing content, and Custom exposes individual options.
- Mark which changes affect existing saves, before the player applies them.

### Saves
- Test older saves, copying, autosave recovery and preset changes.
- Disabling a feature never removes earned progress.

### Testing
- Use a disposable profile at native 60 Hz with interpolation off.
- Cover mouse and controller navigation, widescreen layouts, save and reload, and one-time rewards.
- Record before and after numbers for balance changes.

### Optional content
- Minigames, recruits and back floors never become requirements for finishing the campaign.
