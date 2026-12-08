# Monster Density Implementation Plan

> **For agentic workers:** Use superpowers:executing-plans and track the checks below.

**Goal:** Make Monster Density change the opening roster on regular dungeon floors.

**Architecture:** Persist a three-value setting, latch it during monster-manager initialization, and run a bounded bonus-spawn pass after the authored placements. Use the existing native activation and walkable-position checks.

**Tech Stack:** C++26, nlohmann JSON, GoogleTest, and the Windows native replay harness.

**Spec:** [Monster Density design](../specs/2026-12-05-monster-density-design.md)

## Global Constraints

- Apply the setting from the next dungeon floor. Keep Normal as the default and migrate More Monsters On to +50%.
- Use normal dungeon floor population and keep gate keys on the authored roster. Mimics remain part of treasure placement.
- Target native 60 Hz with interpolation off in the replay verification.

## Review Focus

- An explicit density setting takes precedence over the legacy flag.
- Loading the same floor with Normal preserves the opening roster.
- The bonus pass counts regular enemies separately from mimic chests.
- A cramped floor gets a bounded placement attempt and can continue with fewer bonus spawns.
- Bonus actors use standard death and floor-clear handling.

## Configuration and floor population

- [x] Run the same seeded floor under the previous build with the three intended config values. The higher settings both spawned 24 enemies, failing the expected counts of 36 and 48.
- [x] Update `platform/config.hpp`, `platform/config.cpp`, and `options/rows.cpp` with `Config::monster_density` and the Normal, +50%, Double selector. Update the config migration and PC Settings tests.
- [x] Latch density in `object/dun/monster.cpp` alongside the existing slot limit. Expose it to the placement code through `monster_memory.hpp`.
- [x] In `object/dun/dng_event.cpp`, spawn the authored roster first and append bonus regular enemies from its loaded roster. Use a bounded flat-position search, spacing checks, and the existing slot limit. Preserve the scripted single-spawn path.
- [x] Update the PC settings documentation and run the focused config, monster, dungeon and PC options tests. The 105 tests passed. The menu replay selected and saved Double.
- [x] Compare seeded opening counts. Dungeon 3 floor 2 spawned 24, 36, and 48. Dungeon 0 floor 5 spawned 15, 23, and 30 regular enemies and kept three mimics. All six runs reported exactly one gate-key carrier.
- [ ] Play a complete denser floor from entry through the gate-key drop and clear event.
