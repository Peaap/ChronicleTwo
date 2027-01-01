# R15 · GeoraMod Loader

Open **Home → GeoraMod**. The loader uses the running title scene, the game's lettering, the GeoraMod mark and one set of Yoga bounds for rendering and input. This replaces the separate first-party list.

| Tab | Contents |
| --- | --- |
| Mods | Enabled folders and ZIPs first, disabled packages, then the current profile defaults |
| Plugins | Native and Wasm reports, permission failures and settings from approved modules |
| Assets | Texture and [audio packs](../PC.md#georamod-audio-packs-a7), WAV previews through Validate & Review, and the uploaded texture report |
| Mod Settings | Configurable packages and active plugins |
| Mod Browser | Searchable local catalog sorted by name. No online listing or downloader |

Search by name, author, ID, description or tag. **All** cycles through enabled, disabled and issue filters. Select a mod to inspect it. The right panel shows its settings. Open **Validate & Review** to refresh warnings, compare PNGs, inspect changed items and see dependency details. Back returns to the loader. Errors block applying a new order. **Apply & Restart** opens review before confirmation.

## Controls

| Default PlayStation input | Action |
| --- | --- |
| L1 / R1 | Previous or next tab |
| Up / down, left stick, mouse wheel | Select a mod or setting |
| L2 / R2 | Page through the list |
| Left / right | Move an enabled external pack in the unfiltered Mods tab or adjust a field |
| Square | Toggle a content package |
| Triangle | Focus configuration |
| Confirm | Focus an action, activate it or cycle a setting |
| Back | Cancel edits, clear filtering or return to Home |
| L3 / R3 | Type a search with the keyboard or cycle filters |
| Start | Validate and review |
| Select | Import legacy data when available, view uploads in Assets, or request disabling external packages |

The Windows pointer controls all three panels. Hover to highlight a control, scroll over the settings panel to reveal more fields, or drag the list scrollbar. Drag a numbered row by its grip. Click switches to toggle, click a slider to set a value, or click either side of a setting to step it. Use **Save config** to persist edits. The browser never authorizes code. Approve DLLs and Wasm modules separately in the profile.

## Data ownership

The host builds baseline packages from the same public gameplay documents that ship in folders and ZIPs. The Gameplay preset selects its defaults. The loader groups their controls by manifest. Bundled enablement and edits are per preset in the profile's `balance.json`. External package settings use the load-order name under `package_settings`. A mounted external owner locks its profile default until restart. Pack ordering persists in `GeoraMod/mods.json` after review. Plugin preferences live in `georamod.json`. Campaign slots are independent.

The [content guide](unified-native-r5.md) covers installation and recovery. The [gameplay guide](official-mods.md) covers assists. Replays in `tools/pc-build` include `test_mod_home.py`, `test_georamod.py` and `test_official_mods.py`. Run them with `--build` and `--data` on the same volume. They use disposable profiles.
