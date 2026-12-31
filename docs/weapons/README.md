# Boiler Wrench prototype and weapon reference

This visual experiment borrows the Battle Wrench slot. It retains its existing grip, jaws, collision nodes, stats, and action logic. The added brass pipe, ferrules, paired enamel dials, ticks, and needles are original geometry. The real-time pressure reading and steam burst are design ideas only.

## What the catalog covers

The exporter joins the PAL cfg7 common table by list index to its weapon record, and English names by item ID. Both glTF paths are checked against the local archive. The data column contains the original numeric weapon parameters, including build-up targets and monster prerequisites. Equipment and inventory art have independent paths. Attack type zero alone does not identify a melee stance. On the player body, the equipped melee weapon selects the model variant, so a ranged weapon has no independent melee-body entry.

The body clip table lists the animations present in each referenced body, including shared events and noncombat clips. Duration is the accessor time span in seconds. It is not an attack hit window. Combat logic belongs in the action scripts. For example, Max's existing charge path checks for 20 charge steps, waits for release, plays the charge attack and creates its effect. Its movement impulse is gated by normalized motion progress from 0.202 to 0.472. That interval is a movement rule, not proof of when damage lands.

## Reproduce

With Python, Pillow and NumPy installed, run these from the repository in PowerShell. Use an isolated extracted-data root for the prototype.

```powershell
python tools/weapons/catalog.py "$env:LOCALAPPDATA/chronicletwo/data.zip" docs/weapons
python tools/weapons/boiler_wrench.py "$env:LOCALAPPDATA/chronicletwo/data.zip" "C:/path/to/isolated-root/GeoraMod"
```

Start the Windows development client with `--data` pointing to `isolated-root/data` and a disposable `--run-dir`. In [Home → GeoraMod](../port/unified-native-r5.md), enable **Boiler Wrench**, validate, save and restart with the same arguments. The schema 1 order lives in `isolated-root/GeoraMod/mods.json`. The pack uses the local player's original glTF buffers. The normal game installation and save slots need no changes.

## Tested in the PC port

* The inventory model uses a different authored pose. The builder solves the equipped-to-preview transform using corresponding original vertices and rejects a mismatch above 0.002 model units before writing the preview.
* Matched town captures on frame 1000 show the dial attached to the wrench head. On the Item page an equipped Battle Wrench uses 36 maximum durability in the trial, while the starting Drill Wrench uses 42.
* The fixture tools/input/boiler-wrench-charge.input runs with --jump dungeon:0:1 --fast-load --seed 1234 --invincible at native 60 Hz, interpolation disabled. It equips the Battle Wrench, swings, holds Cross, and releases on frame 3320. Frame 3330 renders the changed model and the session loads Max's charge-attack effect. This does not measure target contact or damage.
* To promote this visual prototype into a permanent weapon, allocate a distinct item and build-up route, author the inventory icon and text, and verify contact and one-shot effects against a target. The prototype does not rebalance or add a weapon to the normal campaign.
