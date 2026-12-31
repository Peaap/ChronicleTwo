# Dungeon Lab

To run the lab inside the game, open [Home → Information → Developer Mode](developer-mode.md). The instructions below cover standalone runs and automation.

The Windows-native executable includes an opt-in dungeon tour for local testing. The normal launcher does not set DC2_DUNGEON_LAB. Each run has a new directory in Development\Dungeon Lab beside the checkout. The lab reads the input section of the Windows profile, uses a fresh debug loadout and separate save path, disables autosave and interpolation, and fixes generation to seed 1234.

## Playing and recording

Use the Dungeon Lab - Record shortcut under Development or run the following from the source checkout.

~~~powershell
.\tools\pc-build\dungeon-lab.ps1
.\tools\pc-build\dungeon-lab.ps1 -Floor 4 -Invincible
~~~

Recording starts at first field control. Close the window normally to finish. Keep the entire session folder including actions.dcl, session.json and initial.json. The game logs are in the same folder. Only share recordings you intend to share. The initial configuration contains local input settings and the logs can contain machine paths.

| Lab | Episode | Regular types | Waves |
| --- | --- | ---: | ---: |
| 01 | Underground Channel | 9 | 2 |
| 02 | Rainbow Butterfly Wood | 22 | 5 |
| 03 | Starlight Canyon | 26 | 6 |
| 04 | Ocean's Roar Cave | 29 | 6 |
| 05 | Mount Gundor | 31 | 7 |
| 06 | Moon Flower Palace | 37 | 8 |
| 07 | Zelmite Mine | 91 | 19 |

The first monster carries the ordinary exit key. Use the dungeon's own gate interaction or hold L1 and R1 and tap Select (Share on many controllers) during field control to skip straight to the next environment. Lab 07 loops back to 01. The lab uses Channel episode 3 to bypass its initial tutorial and episode 1 elsewhere. Generated layouts target three rooms. Starlight Canyon uses the original preset. Each floor has a chest, a Geostone, a random circle and a healing point. When the map lacks a pool, look for the healing lights on a walkable surface. The fallback uses the normal healing effect and cooldown.

The roster comes from distinct placement IDs across the dungeon, excluding bosses and mimics. Up to five appear together. Allow 90 eligible field updates after clearing a wave. Optional side rooms and extra density spawns are disabled.

## Progressive equipment

New sessions use progressive-v2. All 111 combat weapons are available from Lab 01, counting equipped weapons. Switch in Item for stronger Star Path enemies. The expanded bag and weapon restock apply only in the lab. Replays tagged progressive-v1 retain the smaller bag and original equipment selection. With default controls, press L3 to switch between Max and Monica. As Max, press R3 to board the Ridepod and press it again to dismount. The progressive lab reserves R3 for this action even during a debug start. Entering a lab floor resets both weapon slots for both characters, sets their maximum and current HP and defence, and refits and refuels the Ridepod. This also applies to direct starts, shortcut skips and loopbacks. Weapon changes, ABS and synthesis on equipped weapons last for that floor only. Durability and damage still work normally during the fight. The bag is topped up with food, repair powders, resurrection powder and fuel as space allows.

| Lab | HP | DEF | Max | Monica |
| --- | ---: | ---: | --- | --- |
| 01 | 48 | 8 | Drill Wrench / Trumpet Gun | Broad Sword / Gold Brassard |
| 02 | 64 | 16 | Smash Wrench / Bell Trigger | Shamshir / Crystal Brassard |
| 03 | 96 | 28 | Stinger Wrench / Dark Viper | Dusack / Platinum Brassard |
| 04 | 128 | 34 | Cubic Hammer / Wild Cat | Brave Ark / Pocklekul |
| 05 | 160 | 50 | Digi Hammer / Sexy Panther | Sun Sword / Athena's Armlet |
| 06 | 200 | 70 | Sigma Breaker / Desperado | Chronicle Sword / Sun Armlet |
| 07 | 240 | 94 | Grade Zero / Supernova | Chronicle 2 / Love |

The tiers are lab tuning choices based on the chapter presets and weapon data. Channel starts at the chapter 2 tier because its roster includes late Channel enemies. The launcher reads the loadout version from session.json. Recordings without that field retain the original chapter 1 equipment.

## Playback and checks

~~~powershell
.\tools\pc-build\dungeon-lab.ps1 -Latest
.\tools\pc-build\dungeon-lab.ps1 -Replay 'E:\path\to\session\actions.dcl' -Offscreen
python -B tools/pc-build/test_dungeon_lab.py
~~~

Playback uses the current executable with the original input configuration. The action stream tracks primary pad reads, precise movement, mouse look, menu mouse samples and independently bound melee charge. It does not capture video, desktop activity or typed text. Every 60 controllable field updates the replay checks the stage, wave, live enemy count and character position within one world unit per axis. An unexpected input event or mismatched checkpoint stops the run with exit code 2. A matching run does not prove that inventory, animations or visuals match. Avoid changing settings or using host shortcuts during capture.

For crash investigation, a direct executable replay with DC2_LAB_REPLAY_TAIL=1 continues for up to 180 host pumps after a clean end of input. This can expose a wave spawn missed by the recorder's 60-tick flush interval. Only the recorded portion has checkpoints. The PowerShell launcher clears inherited DC2 variables and stops at the end of the recording as usual.

Monster effects for lab waves use a dedicated 32 MiB floor arena. The shared effect manager supports 256 loaded bases and 256 definition slots. Empty rows are reserved, and existing effect IDs are unchanged.

The roster check uses seven disposable offscreen launches, shortened wave delays and simulated defeats. It checks all 111 combat weapons, remaining bag space, both character kits, Ridepod capacity, the exit part, key assignment, chest, healing point, Geostone, random circle and spawn totals. It does not play the gate animation, perform inventory interactions or measure combat balance.
