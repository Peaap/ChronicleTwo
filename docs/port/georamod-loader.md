# R15 · GeoraMod Loader

Open **Home → GeoraMod**. The loader uses the running title scene, the game's lettering, the GeoraMod mark and one set of Yoga bounds for rendering and input. This replaces the separate first-party list.

| Tab | Contents |
| --- | --- |
| Mods | Gameplay packages, including mods with their own models, art or sound, and the current profile defaults |
| Plugins | Native and Wasm reports, permission failures and settings from approved modules |
| Assets | Standalone textures, models, movies and [audio packs](../PC.md#georamod-audio-packs-a7), WAV previews and the uploaded texture report |
| Mod Browser | Four-column gallery of available mods, installed packages and registered plugins |

Search by name, author, ID, description or tag. **All** cycles through enabled, disabled and issue filters. Select a mod to inspect it. The right panel shows its settings. Open **Validate & Review** to refresh warnings, compare PNGs, inspect changed items and see dependency details. Back returns to the loader. Errors block applying a new order. **Apply & Restart** opens review before confirmation.

## Mod Browser

**Available** filters the gallery to packages you can install from [GeoraModDB](https://github.com/Peaap/GeoraModDB). Select a card to see the author, version, description, source and download size. Choose **Download & Install**. The ZIP lands in the active profile's GeoraMod folder and starts disabled. Enable it under **Mods** and choose **Apply & Restart** to check your load order. Use Select for Available and Start to refresh the catalog on a controller.

The first visit to the browser fetches a public HTTPS index. Downloading a mod requests its SHA-256-named ZIP from the same directory. No GitHub login is needed. The client sends no save files, mod list or opening counts. Safe mode skips catalog requests. If the default index is unreachable, the packaged build offers a local snapshot of four starter packages. Refresh retries the hosted catalog.

The index and packages share a publisher. SHA-256 checks the transfer against the index. Only use a source you trust. The installer checks manifest identity, size, file types and the game's package validation before moving the ZIP into place. It leaves installed IDs and filenames alone, including disabled copies. This version supports data packages with a gameplay manifest. Standalone textures, DLLs and Wasm modules still use manual installation.

Open a card to inspect its package in Mods, Plugins or Assets. Back returns to the gallery. Use the arrow buttons or L2/R2 to page, or scroll one row with the wheel. Square cycles through the four sorts. Triangle changes the modification date filter. **All time** includes bundled defaults and plugins without file dates.

**New** shows available releases by publication date first, then local packages by modification date. **Trending** counts opens over the last seven calendar days in UTC. **Popular** counts all opens. **Surprise** shuffles the results. The counts come from this profile's `browser.json`. Opening a card leaves the package's enabled state and load order alone.

For development, use `tools/georamod/catalog.py --database <private.sqlite> --output <public-folder>` with Python 3.10+. Serve that folder over HTTPS or loopback HTTP and set `DC2_MOD_CATALOG` to the base URL ending in a slash. The profile's optional `catalog-source.json` accepts the same base URL in its `url` field. Run `tools/pc-build/test_mod_catalog.py` with `--build` and `--data` for an isolated loopback test. Add `--public` to exercise the live feed.

Authors can add a wide `preview.png` at the root of a package folder or ZIP. Use a 16:9 PNG up to 8 MiB, with at most 4096 pixels per side and 8,388,608 pixels total. The loader treats this file as cover art and falls back to illustrations from the player's game data if it is missing or unreadable.

## Controls

| Default PlayStation input | Action |
| --- | --- |
| L1 / R1 | Previous or next tab |
| Up / down, left stick, mouse wheel | Select a mod or setting |
| L2 / R2 | Page through the list |
| Left / right | Move an enabled pack one step in the shared load order from Mods or Assets with filters cleared, or adjust a field |
| Square | Toggle a content package |
| Triangle | Focus configuration |
| Confirm | Focus an action, activate it or cycle a setting |
| Back | Cancel edits, clear filtering or return to Home |
| L3 / R3 | Type a search with the keyboard or cycle filters |
| Start | Validate and review |
| Select | Import legacy data when available, view uploads in Assets, or request disabling external packages |

The Windows pointer controls all three panels. Hover to highlight a control, scroll over the settings panel to reveal more fields, or drag the list scrollbar. Drag a numbered row by its grip. Click switches to toggle, click a slider to set a value, or click either side of a setting to step it. Use **Save config** to persist edits. The browser never authorizes code. Approve DLLs and Wasm modules separately in the profile.

## Data ownership

The host builds baseline packages from the same public gameplay documents that ship in folders and ZIPs. Select **Balance** in the Mods footer to cycle Enhanced, Original, Hardcore and Custom. With a controller, press Up from the first mod, change the preset with Left or Right and press Down to return. Choose the Fishing and Spheda mods for their individual assists. The loader groups their controls by manifest. Bundled enablement and edits are per preset in the profile's `balance.json`. External package settings use the load-order name under `package_settings`. A mounted external owner locks its profile default until restart. Pack ordering persists in `GeoraMod/mods.json` after review. Plugin preferences live in `georamod.json`. Campaign slots are independent.

The [content guide](unified-native-r5.md) covers installation and recovery. The [gameplay guide](official-mods.md) covers assists. Replays in `tools/pc-build` include `test_mod_home.py`, `test_georamod.py` and `test_official_mods.py`. Run them with `--build` and `--data` on the same volume. They use disposable profiles.
