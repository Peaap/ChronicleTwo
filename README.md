# Chronicle Two for Windows

This Windows x64 fork of [Chronicle Two](https://github.com/TheMoonPeople/ChronicleTwo) runs Dark Chronicle with native 60 Hz simulation, interpolation disabled by default, SDL3 input and Vulkan rendering. Supply your own PAL game data. The build requires no disc image.

Start with the [Windows build and playtest guide](tools/pc-build/README.md). Run `build.bat` and `run.bat` from a provisioned checkout. WSL2 cross-compiles a Windows executable. Native Windows toolchains are supported too.

## Source layout

* [game](game/) contains gameplay, UI, scripts, tests and host integration. Start at [main.cpp](game/src/main.cpp).
* [Kazarov](tools/kazarov/) provides the pinned renderer, audio, resource management and runtime support.
* [dc2data](tools/dc2data/) handles retail data import. Keep disc images, extracted files, profiles and saves outside the checkout.
* [Build tools](tools/pc-build/) handle synchronization, compilation and staging. The Windows CI dependencies are defined in [Dockerfile](tools/ci/Dockerfile).

See [PC controls and editable menus](docs/PC.md), [Vulkan resource lifetimes](docs/port/raster-resource-lifetimes.md), [startup GPU diagnostics](tools/gpu_stress/README.md) and [weapon tools](docs/weapons/README.md). Bring your own PAL game data. The fork includes original notification and menu artwork.
