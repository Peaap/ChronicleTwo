# Chronicle Two for Windows

This Windows x64 fork of [Chronicle Two](https://github.com/TheMoonPeople/ChronicleTwo) runs Dark Chronicle with native 60 Hz simulation, interpolation disabled by default, SDL3 input and Vulkan rendering. Supply your own PAL game data. The build requires no disc image.

Start with the [Windows build and playtest guide](tools/pc-build/README.md). Run `build.bat` and `run.bat` from a provisioned checkout. WSL2 cross-compiles a Windows executable. Native Windows toolchains are supported too.

## Discord Rich Presence

In the Windows launcher, open **Gameplay → Discord → Rich Presence** and select **On** before starting the game. This optional feature shares activity, current map or dungeon and floor, character and elapsed session time with the local Discord desktop client. Visibility follows your Discord activity settings. It defaults to Off. Restart the game after changing it. No bot token or separate account setup is required.

## Credits and special thanks

**[TheMoonPeople](https://github.com/TheMoonPeople)** and the [Chronicle Two contributors](https://github.com/TheMoonPeople/ChronicleTwo/graphs/contributors) did the decompilation and native PC port work this fork builds on. Their [Kazarov](https://github.com/TheMoonPeople/Kazarov) project provides the shared renderer, audio and platform code.

Special thanks to **Adubbz**, **carrdylan52**, **drkm9743**, **SirFancyBacon** and everyone who contributed to [Kazarov](https://github.com/TheMoonPeople/Kazarov/graphs/contributors) and Chronicle Two.

* **Original game** — LEVEL-5 developed *Dark Chronicle*, also known as *Dark Cloud 2*. Sony Computer Entertainment published it.
* **Windows fork** — [Peap](https://github.com/Peaap) maintains this edition, including the native 60 Hz work, analog movement, widescreen HUD, editable menu layouts and Windows build tools. The autosave notification and menu backdrop are original artwork for this fork.
* **Technology** — [SDL](https://www.libsdl.org/) handles windows and input, [Vulkan](https://www.vulkan.org/) powers rendering, [FFmpeg](https://ffmpeg.org/) handles media playback, [Luau](https://luau.org/) runs game scripts and [Yoga](https://www.yogalayout.dev/) lays out menus.
* **Typography** — Thanks to MOTOYA, the Kosugi Project Authors and the designers of the menu and display typefaces. See the [font credits and modifications](game/assets/fonts/NOTICE) and [bundled licenses](game/assets/fonts/).

This is an unofficial fan project with no affiliation with LEVEL-5 or Sony Interactive Entertainment. Original game data is not distributed with this fork.

## Source layout

* [game](game/) contains gameplay, UI, scripts, tests and host integration. Start at [main.cpp](game/src/main.cpp).
* [Kazarov](tools/kazarov/) provides the pinned renderer, audio, resource management and runtime support.
* [dc2data](tools/dc2data/) handles retail data import. Keep disc images, extracted files, profiles and saves outside the checkout.
* [Build tools](tools/pc-build/) handle synchronization, compilation and staging. The Windows CI dependencies are defined in [Dockerfile](tools/ci/Dockerfile).

See [PC controls and editable menus](docs/PC.md), [Vulkan resource lifetimes](docs/port/raster-resource-lifetimes.md), [startup GPU diagnostics](tools/gpu_stress/README.md) and [weapon tools](docs/weapons/README.md).
