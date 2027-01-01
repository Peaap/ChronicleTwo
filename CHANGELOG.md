# Chronicle Two for Windows · Changes

## Unreleased · windows-native

### v0.2.5-preview.6 candidate

- **Playtest profiles** keep GeoraMod packages and texture packs separate from the development build. Copy previous packs and mods.json into the playtest profile before continuing a modded campaign.

- **GeoraMod world packages** can add NPCs, quests, models, dungeon layouts, UI panels, effects and lighting. The local catalog lists versions and dependencies.
- **Model textures** such as Rosé's no longer trigger missing-original warnings when a model in the same package references them. Damaged images and invalid replacement sizes still appear in review.
- **Audio** adds independent mixing, environmental acoustics and GeoraMod sound packs with WAV previews.

- **[GeoraMod Loader](docs/port/georamod-loader.md)** brings load order, search, plugin settings and texture reports into Home. Menus use the system cursor.
- **[Gameplay packages](docs/port/official-mods.md)** let you adjust town sprint, fishing, Spheda, photography and other assists through the same manifest format available to mod authors.
- **[Expeditions and Party](docs/port/official-mods.md#expeditions-and-party)** combines Rosé and companion rules in one provider. Disabling a registered provider pauses trips and preserves pending rewards.
- **Train travel** now uses the passenger door for the selected station when boarding the Blackstone One or Ixion. Travel between cars keeps its original entry points.
- **Menu sounds** play on the main output even when a controller speaker is connected. Moving to a different Options row plays a single click.

- **GeoraMod** manages content, dependencies, asset previews, item comparisons and settings. [Import legacy packs](docs/port/unified-native-r5.md) before creating the new mod folder. [Native plugins](docs/port/native-plugins.md) require separate approval.
- **[GeoraMod Wasm](docs/port/wasm-evaluation.md)** includes a metered WebAssembly interpreter, the Trail example and per-plugin timing reports. Each module requires explicit approval. Existing content and native plugins keep their interfaces.
- **Developer Mode** adds Dungeon Lab, recording and replay controls, mounted asset browsing, gameplay event tracing and profiling under [Home → Information](docs/port/developer-mode.md).
- **Windows CI** creates the shader compiler extraction directory, frees space for the toolchain on hosted runners and handles missing cache directories on early failure.
- **Local validation** uses [WSL2 and Windows](tools/pc-build/README.md#local-validation) to test affected code on development pushes. Full GitHub Windows checks run for releases and manual requests. The hosted tests have a shared 40-minute budget.

## Published playtests

| Playtest | Highlights |
| --- | --- |
| [v0.2.5-preview.5](https://github.com/Peaap/ChronicleTwo-Releases/releases/tag/v0.2.5-preview.5) | Native Home, in-game setup, save details, mod load order and updates under Information |
| [v0.2.5-preview.4](https://github.com/Peaap/ChronicleTwo-Releases/releases/tag/v0.2.5-preview.4) | Independent gameplay bindings, separate charged attack and a dedicated autosave slot |
| [v0.2.5-preview.3](https://github.com/Peaap/ChronicleTwo-Releases/releases/tag/v0.2.5-preview.3) | Clear a gamepad binding with Escape during capture |
| [v0.2.5-preview.2](https://github.com/Peaap/ChronicleTwo-Releases/releases/tag/v0.2.5-preview.2) | Rosé and companion expeditions in Enhanced |
| [v0.1.0-preview.2](https://github.com/Peaap/ChronicleTwo-Releases/releases/tag/v0.1.0-preview.2) | Component updates, file repair and restore |

## Versioning

The first entry in [releases.json](tools/windows/Updater/releases.json) supplies the packaged client version and embedded notes. [GitHub Releases](https://github.com/Peaap/ChronicleTwo-Releases/releases) records which builds actually shipped. Some development entries never shipped.

- Use `X.Y.Z` for Stable, `X.Y.Z-preview.N` for Playtest and `X.Y.Z-experimental.N` for Experimental. Add the lowercase `v` only to the Git tag.
- Increase N across **both** prerelease channels for a given X.Y.Z. The [updater](tools/windows/Updater/Updates.cs) compares N irrespective of channel and ranks the stable build above both. Advance X.Y.Z after stable.
- R numbers describe implementation milestones. GeoraMod's content API and native ABI have independent compatibility numbers. See the [SDK compatibility log](https://github.com/Peaap/GeoraMod/blob/main/CHANGELOG.md). The game pins [Kazarov by commit](tools/kazarov/). Record player-visible engine changes here when updating that pin.
- When cutting a build, follow the [release checklist](tools/windows/PLAYTEST-RELEASES.md). Move only shipped changes out of Unreleased and add the public notes link to this log and the [public playtest history](https://github.com/Peaap/ChronicleTwo-Releases/blob/main/CHANGELOG.md). Keep historical tags and published artifacts intact.
