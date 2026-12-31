# Windows-native weapon registry

## Item IDs and save compatibility

The save stores the item ID in `CGameDataUsed::item_no`. The common record's `list_no` indexes a separate family table. Never use a weapon slot as an item ID. The registry expansion changes runtime storage only. Existing saves require no migration. Older executables cannot be assumed to recognize new IDs.

| ID | Use |
| --- | --- |
| 0 | Empty slot |
| 1â€“428 | Existing items. Leave historical holes 143, 144, 164 and 171 reserved. |
| 53 | Restored Macho Sword, weapon slot 112 |
| 302, 303, 387 | Fishing rods and the circus Wrench. Preserve their special behaviour. |
| 426 | Boiled fish record, even though the English name table has no entry |
| 429 | Back Room Key, installed by the runtime |
| 430 | Aga's Sword, weapon slot 113 |
| 431–32767 | Extension range shared by all item families |
| 32768 and up | Cannot be stored in signed 16-bit save fields |

There are 425 common records plus the runtime key, 114 weapon records including the rods and story Wrench, and 32,337 unassigned extension IDs. Runtime common, weapon, usable item, attachment, Ridepod, fish and guard storage grows with the loaded tables. The ID index grows to the highest loaded ID. Shop prices, inventory counts and balance overrides use keyed storage. Shop stock grows with the list. Sparse gaps remain invalid. Item names have stable storage until message reload. This does not change bag capacity or save layout. Keep packs installed when loading saves containing their items. The next item number is 431 and the next zero-based weapon slot is 114. See [the ledger](../../tools/weapons/item_ids.csv) for the current assignments.

## Catalog ownership and validation

Load the seven cfg7 tables together on the game thread through `dc2::catalog::LoadCampaign()`. The existing native configuration resolver supplies the files, including GeoraMod overrides. A rejected reload retains the last published tables. A failed initial load stops startup before opening a campaign. Never cache pointers or spans across successful reloads. Use `dc2::catalog::ItemIds()` to enumerate active IDs in ascending order and resolve them again with the typed getters.

Each family count must match its rows. Use a unique slot per family. The runtime Back Room Key alone shares the Channel Key's item row. A positive Build Up target must resolve to a different weapon of the same type. For newly published IDs, update the type ledger in `platform/gamedata.cpp` with the CSV. Keep already shipped IDs stable even when two weapons share a type. The validator cannot distinguish two same-type replacements that reuse an ID.

Save schema 1 remains unchanged. Once the registry is loaded, the game checks item IDs, family tags, equipment placement and nested references during full save reads and slot writes. Header scans are lightweight and do not establish loadability. When a required item is absent, restore and enable the matching GeoraMod pack, then restart before loading. The client refuses to replace a slot with unresolved item references. Offline readers without a catalog still perform format checks only.

NPC definitions are indexed separately by signed 16-bit ID. The first 180 rows remain available through the original exported storage. Additional rows resolve via `GetPartyNPCData`. The saved companion roster still has 32 slots. An NPC definition alone does not create a recruitable party member.

## Aga's Sword

All presets allow Monica to build 7 Branch Sword into Aga's Sword, then choose 7th Heaven (leading to Island King), Muramasa or Dark Cloud. Existing target monster requirements apply. Aga's Sword shares the ws035 model and icon 75. For older archives, AddAgaSwordToLegacyTable appends the new row after the Macho Sword restoration. Keep its values in sync with cfg7.

## Adding a line

1. Run `python -B tools/weapons/audit_registry.py` from the repository root. Choose free extension IDs and append the new ID, family, slot and label to the ledger. Preserve published mappings even if an item is retired.
2. Append the common rows to `game/gameplay/menu/cfg7/comdat.cfg.json`. Family 1 is Max melee, 2 guns, 3 Monica melee and 4 armbands. Append stats in `wepdat.cfg.json` and update its count. Add names to the applicable message tables. Provide both equipped and inventory assets.
3. Link up to three same-family Build Up targets by item ID. Check stat caps, monster gates and acquisition. Availability is shared by Original, Enhanced, Hardcore and Custom. Enhanced modifiers in `game/src/platform/balance-presets.json` are optional.
4. Re-run the audit and weapon balance tests. Test the actual imported archive as well as fresh data. An older data.zip does not automatically gain new rows by changing the source JSON. Macho Sword has a specific cfg6 fallback.
5. Build with tests and run `NativeGame.*` with `DC2_GAME_SRC` pointing to game/src. For the optional existing-save check, set `DC2_TEST_SAVE_COPIES` to a directory of copied slot JSON files only. It reads these files and compares two canonical serializations in memory.

The progressive Dungeon Lab adds extension weapons after supplies while retaining ten empty slots. Use the combat test hook to inspect individual weapons if the bag fills. This is independent of normal campaign acquisition.
