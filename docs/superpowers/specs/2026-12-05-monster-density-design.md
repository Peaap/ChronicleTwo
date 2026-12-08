# Dungeon monster density

Replace More Monsters in PC Settings with Monster Density. Apply it at the start of the next dungeon floor.

| Setting | Opening roster target |
| --- | --- |
| Normal | The authored roster |
| +50% | 50% more regular enemies, rounded up |
| Double | Twice as many regular enemies |

An opening roster of 24 regular enemies targets 24, 36, or 48. Mimics that spawn as chests count separately. Update the PC setting while retaining compatibility with existing configuration files. Default to Normal. Migrate an existing enabled More Monsters setting to +50%.

## Approaches

- A larger slot limit gives scripts room to spawn more enemies. The installed floor lists already fit within 24 opening entries.
- Hand-authoring a denser roster for each floor gives control over individual encounters and requires tuning every affected floor.
- Generate bonus spawns from each floor’s regular enemy roster. This is the selected approach because the density setting can affect normal dungeon floors across the campaign.

## Spawn behavior

Place the authored roster first. Keep gate-key assignment on the authored roster and use the existing treasure placement for mimics. Generate the bonus roster only through normal dungeon floor population. Use available regular enemy types with their ordinary behavior. Place them on valid walkable ground beyond the existing entrance exclusion and give them space from other spawns. Stop after a bounded number of placement attempts so a cramped floor can load with fewer bonus enemies.

Bonus enemies participate in normal combat, rewards, and floor clears. Respect the existing active monster capacity and keep scripted encounters on their own setup path.

## Verification

Use the same build, floor, and seed with each setting. Compare the number of live floor spawns on a 24-enemy floor. Exercise a cramped floor and a floor with a mimic. Confirm the gate key still drops and the floor can be cleared. Playtest at native 60 Hz with interpolation off.
