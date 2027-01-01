# Chronicle Two for Windows

[![Windows build and tests](https://github.com/Peaap/ChronicleTwo/actions/workflows/private-ci.yml/badge.svg?branch=windows-native)](https://github.com/Peaap/ChronicleTwo/actions/workflows/private-ci.yml)

This is the Windows x64 development fork of [Chronicle Two](https://github.com/TheMoonPeople/ChronicleTwo). The title screen, settings, saves, mod manager and campaign share one native application. The game runs at 60 Hz with display interpolation off by default.

**Playing the public build?** Use the [Windows playtest downloads and setup guide](https://github.com/Peaap/ChronicleTwo-Releases). See [what changed](CHANGELOG.md) for the differences between the playtest and this branch.

## Build and run

1. Follow the [Windows build guide](tools/pc-build/README.md) to check out `windows-native` with its pinned submodule and provision WSL2 or a Windows toolchain.
2. Run `build.bat` and then `run.bat`. The starter keeps the existing `DarkChronicle.Launcher.exe` filename. The client opens Home and handles setup.
3. Supply your own European PAL *Dark Chronicle* data (SCES-51190) to play. Building and running the automated CI suite require no disc image. Keep imports, saves, profiles, recordings and local SDK binaries outside version control.

## Where to start

| Area | Entry point |
| --- | --- |
| Startup, input and Home | [main.cpp](game/src/main.cpp) · [PC controls and menu layouts](docs/PC.md) · [unified application roadmap](docs/port/unified-native-roadmap.md) |
| World and gameplay | [Session lifetime](docs/port/world-session.md) · [events](docs/port/gameplay-events.md) · [gameplay definitions](docs/port/gameplay-definitions.md) · [save recovery](docs/port/save-recovery.md) |
| Graphics and audio | [Kazarov](tools/kazarov/) provides Vulkan, audio and platform services. See [resource lifetimes](docs/port/raster-resource-lifetimes.md) and [GPU diagnostics](tools/gpu_stress/README.md). |
| Data and mods | [Retail importer](tools/dc2data/) · [Home → GeoraMod](docs/port/unified-native-r5.md) · [content modules](docs/port/native-modules.md) · [opt-in native plugins](docs/port/native-plugins.md) |
| Verification | [Local WSL validation](tools/pc-build/README.md#local-validation) · [Developer Mode](docs/port/developer-mode.md) · [headless replays](docs/port/headless-replays.md) · [Windows CI](.github/workflows/windows.yml) · [release procedure](tools/windows/PLAYTEST-RELEASES.md) |

The [engineering guide](docs/port/README.md) groups the current documentation, milestone reports and archived work.

## Repositories

| Repository | Access | Responsibility |
| --- | --- | --- |
| [ChronicleTwo](https://github.com/Peaap/ChronicleTwo) | Private · `windows-native` | Game, Home, tools, tests, updater and release packaging |
| [Kazarov](https://github.com/Peaap/Kazarov) | Private · `windows-native` | Engine and platform code. The game records the exact revision in `tools/kazarov`. |
| [GeoraMod](https://github.com/Peaap/GeoraMod) | Private · `main` | Standalone SDK, validation tools, examples and API documentation |
| [ChronicleTwo-Releases](https://github.com/Peaap/ChronicleTwo-Releases) | Public · `main` | Signed playtest distribution, release notes and player reports |
| [ChronicleTwo-Policies](https://github.com/Peaap/ChronicleTwo-Policies) | Public · `main` | [Project landing page, terms and privacy policy](https://peaap.github.io/ChronicleTwo-Policies/) |

### Where to report a problem

- **Playing a published build** — [Report a bug or suggest a feature](https://github.com/Peaap/ChronicleTwo-Releases/issues/new/choose) with the version shown in Home. Leave saves, game files and personal paths out of public reports.
- **Working on the client** — [Open a private game issue](https://github.com/Peaap/ChronicleTwo/issues/new/choose). For engine regressions, include the recorded Kazarov revision from `git submodule status tools/kazarov` and link any [engine issue](https://github.com/Peaap/Kazarov/issues).
- **Building a mod** — Use the [SDK tracker](https://github.com/Peaap/GeoraMod/issues/new/choose) for header, example or tooling changes. Use the game's GeoraMod template for a new host capability. Include the [interface versions](https://github.com/Peaap/GeoraMod/blob/main/CHANGELOG.md) and the game revision.

## Discord Rich Presence

Open **Home → Profile → Discord Rich Presence** and switch it on. Restart to share activity, current map or dungeon and floor, character and elapsed session time with the local Discord desktop client. Visibility follows your Discord activity settings. Sharing defaults to Off. Switching it off stops the worker immediately. No bot token or separate account setup is required.

## Credits and special thanks

**[TheMoonPeople](https://github.com/TheMoonPeople)** and the [Chronicle Two contributors](https://github.com/TheMoonPeople/ChronicleTwo/graphs/contributors) did the decompilation and native PC port work this fork builds on. Their [Kazarov](https://github.com/TheMoonPeople/Kazarov) project provides the shared renderer, audio and platform code.

Special thanks to **Adubbz**, **carrdylan52**, **drkm9743**, **SirFancyBacon** and everyone who contributed to [Kazarov](https://github.com/TheMoonPeople/Kazarov/graphs/contributors) and Chronicle Two.

* **Original game** — LEVEL-5 developed *Dark Chronicle*, also known as *Dark Cloud 2*. Sony Computer Entertainment published it.
* **Windows fork** — [Peaap](https://github.com/Peaap) maintains this edition, including the native 60 Hz work, analog movement, widescreen HUD, editable menu layouts and Windows build tools. The autosave notification and menu backdrop are original artwork for this fork.
* **Technology** — [SDL](https://www.libsdl.org/) handles windows and input, [Vulkan](https://www.vulkan.org/) powers rendering, [FFmpeg](https://ffmpeg.org/) handles media playback, the [C++ sequence runner](docs/port/sequences.md) executes game scripts and [Yoga](https://www.yogalayout.dev/) lays out menus.
* **Typography** — Thanks to MOTOYA, the Kosugi Project Authors and the designers of the menu and display typefaces. See the [font credits and modifications](game/assets/fonts/NOTICE) and [bundled licenses](game/assets/fonts/).

This is an unofficial fan project with no affiliation with LEVEL-5 or Sony Interactive Entertainment. Original game data is not distributed with this fork.
