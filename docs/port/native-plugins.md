# GeoraMod SDK v1

GeoraMod is the native C and C++ plugin SDK for Chronicle Two on Windows x64. It uses plugin ABI 1.

Use [GeoraMod content](unified-native-r5.md) for textures, assets, gameplay definitions and declarative counters. Use the [C header](../../game/include/chronicle_plugin.h) when a trusted extension needs game events or a deferred supply reward. The [Field Journal](../../examples/native-plugins/field_journal.c) logs floor visits and demonstrates both capabilities.

**A DLL runs with the game's full process privileges.** Read-only describes the commands available through the API. An enabled DLL can still read files, modify memory, stall the game or crash it. Verify the author and binary before enabling. A hash detects a change to approved bytes. Anyone who controls both the profile and the DLL can replace both.

## Audit and integration points

| Existing path | Responsibility | R10 decision |
| --- | --- | --- |
| `game/src/platform/datapacks.cpp`, `pack_manager.cpp`, `game/src/mod_menu.cpp` | Mount loose folders and ZIPs, review overrides, dependencies and load order | Keep pack ordering independent of DLL order. No DLL discovery via the VFS. Add a status page and respect the existing safe mode. |
| `platform/mod_api.hpp`, `campaign_save.cpp` under `game/src` | API 1 manifests select a built-in counter for floor clears, credited defeats, expedition collections, Spheda wins or weapon levels. Snapshot and restore keep absent module data. | Keep the counter subscriber and save envelope. Native ABI 1 has no save or raw player access. |
| `platform/gameplay_events.hpp`, `platform/mainloop.cpp` | Scoped synchronous subscriptions and game mode boundaries | Forward copies of completed facts on the game thread. Exclude title, incomplete initialization and temporary loadout setup. |
| `platform/native_plugins.cpp`, `platform/gameplay_services.cpp` | Loader, response validation and exact reward insertion | Apply at field control before the regular autosave step. No renderer, Kazarov or scripting dependency. |

## Install the sample in a test profile

1. Build from the checkout root in an x64 Visual Studio developer shell, or compile the same file as a standalone C11 DLL with LLVM-MinGW. Use the default structure packing and link additional dependencies statically. Only Windows system DLLs are searched for dependencies.

   ```powershell
   cl /LD /MT /I game\include examples\native-plugins\field_journal.c /link /OUT:field_journal.dll
   Get-FileHash -Algorithm SHA256 .\field_journal.dll
   ```

2. Use the profile containing `launcher.json`, one level above the save root. The packaged default is `%LOCALAPPDATA%\chronicletwo\playtest`. A developer launch can specify another profile. Copy the DLL to `native-plugins\field_journal.dll` inside the profile.
3. Create `native-plugins.json` beside `launcher.json`. Replace the placeholder with the 64 hexadecimal digits. For an existing config append an entry to the array, preserving the others.

   ```json
   {
     "schema_version": 1,
     "plugins": [
       {
         "id": "field_journal",
         "enabled": true,
         "abi": 1,
         "sha256": "<replace with the verified SHA-256>",
         "allow_reward": false
       }
     ]
   }
   ```

4. Restart and open **Home → GeoraMod → Plugins**. Select a row for its status. Enter a dungeon and look for `plugins: journal:` in the log. With `allow_reward` set to true the sample requests one Repair Powder by default on the first floor clear in each mode. Granted items are normal inventory and can be saved.
5. To disable a plugin set `enabled` to false and restart. For recovery set `$env:DC2_DISABLE_MODS = '1'` in PowerShell before launching from that shell. This skips all native plugins and content mods. Close the shell to clear the temporary override. **Disable content mods** affects content only.

The default is no DLLs. There is no hot reload. Startup reads up to 32 entries in array order. The first occurrence reserves its ID, even when disabled. IDs use 1–48 lowercase ASCII letters, digits, underscores, hyphens or dots with no leading or trailing dot. Each ID resolves to one matching filename. The config is limited to 1 MiB and each DLL to 64 MiB. The loader checks the declared ABI and hash before loading, rejects links at the config, plugin folder and DLL, and holds the DLL open against writes and deletion through loading. A replacement binary requires a fresh hash. The host checks the returned table after initialization, so even an incompatible DLL can execute startup code. Only approve trusted builds.

## R11 settings and dependencies

Add the [sample array](../../examples/native-plugins/field_journal.settings.json) as the `settings` property of the approved Field Journal entry. Each field has a unique key, a label, a type and a default. Use `bool`, `int` with inclusive `min` and `max` and optional `step`, or `choice` with a list of strings. The default for a choice is its string label.

Select **Home → GeoraMod → Mod settings**, choose the loaded plugin, use left and right to edit, then select **Save for next launch**. Values live in the profile's `georamod.json`. Settings cannot change the approved hash or permissions. The optional export `ct_plugin_configure` receives the values before initialization and must return 1 to accept them. Copy any data you need during the call. Choices arrive as zero-based indices and booleans as 0 or 1. Omit the schema for existing ABI 1 plugins without this export.

An optional integer `version` on a plugin entry identifies its revision. For example, `"requires":{"probe":2}` requires an earlier, successfully loaded plugin named `probe` at revision 2 or later. Check **Validate and review → Dependencies** for the report. Review DLL load failures under **Plugins**. The [R13 evaluation build](wasm-evaluation.md) also accepts explicitly approved Wasm modules.

## Calling contract

- Export `ct_plugin_init` using C linkage. Check the host version and size, fill the output table and return 1. Provide an exact static ID, `sizeof(ct_plugin)`, ABI 1 and an event handler. Results and shutdown are optional. Host, plugin, event and command sizes are 24, 40, 80 and 20 bytes. Keep all allocation ownership on the originating side.
- The host table lives through shutdown. Copy event fields you need before returning. Never store callback buffer pointers, block, throw, run work in DllMain or call the host from worker threads. Logging accepts up to 256 printable ASCII bytes. Clean up work before returning from shutdown. The host unloads in reverse initialization order.
- Each successful town or dungeon mode starts with `CT_MODE_BEGIN` and ends with `CT_MODE_END`. Reset session state even when returning to the same save. `mode_id` is a run-local sequence. The 38 gameplay kinds have explicit public IDs. Interpret payloads by kind. Unused signed IDs default to −1 and amount defaults to 1. Cache stage and floor on `CT_FLOOR_ENTER`. A clear does not repeat them. Use `credited` for defeat attribution and `generation` for actor lifetime. Shutdown can end a mode without an ordinary floor exit.
- Each callback receives a fresh response with its size initialized. Leave the kind at zero to observe. Only a floor clear, credited monster defeat or Spheda win can request `CT_GRANT_SUPPLY` with explicit permission. Use a plugin-local request ID and 1–9 Repair Powders, Gun Repair Powders, Stamina Drinks or Resurrection Powders. Requests are independent. No automatic deduplication or retry occurs.
- Permission, event, payload and queue errors return immediately after the callback. Up to 64 pending requests share a FIFO. The host waits for field control outside a trial and uses the normal inventory service. Nested rewards cannot issue more commands. A full bag rejects the grant without a partial insert. Mode retirement cancels remaining requests before the next campaign. Use `on_result` to distinguish granted, denied, invalid, queue full, rejected and cancelled.

## Verification

Run on Windows with the WSL2 build toolchain, a separate stage containing the game and test executables, and converted data.zip with its sibling data.json on the same volume.

```powershell
python -B tools/pc-build/test_native_plugins.py --build $stage --data $data --soak
python -B tools/pc-build/test_mod_home.py --build $stage --data $data
python -B tools/pc-build/test_georamod.py --build $stage --data $data
```

The runner compiles the sample as C and C++ plus two test DLLs in fresh directories. It checks command results against real inventory, exercises loader failures, content isolation and safe mode, then alternates a dungeon and town through Home. Omit `--soak` for three visits. The longer run measures 75 visits after two warmups. The separate pack replay checks conflict resolution, actual texture uploads and mouse navigation.
