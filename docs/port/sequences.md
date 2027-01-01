# Native command sequences

The Windows client reads versioned `scripts/**/*.seq` files. The client and test target link the C++ runner and command catalog. Neither links the Luau VM, compiler or code generator. The production client never compiles source files. The original retail interpreter still handles original program bytes where no replacement is mapped.

## Editing a sequence

Edit the matching `game/src/sequences/<module>.flow` file. Each file compiles to one `scripts/<module>.seq` file. The compiler runs on the build machine. Keep the module path and exported entry names stable because the runtime uses them for lookups. The retained manifest maps original retail programs to modules. The Windows build needs no Luau sources or packages.

For example, a shared helper can import the existing wait library and export a callable through a table.

```text
let vm = import("@lib/vm")
let helper = {}

fn helper.pause_for(frames) {
    for i = 1, frames {
        vm.wait()
    }
}

return helper
```

- `let` declares a local. `let fn` declares a local function. A function can capture its enclosing variables. Use `scope { ... }` for a local block.
- Branches use `if condition { ... } elif condition { ... } else { ... }`. An expression can use `pick_if condition ? value : fallback`. Boolean operators are `&&`, `||` and `!`. Only `false` and `null` are false in conditions. Zero remains truthy.
- Numeric ranges include the final value. Tables use one-based array positions. `#items` gives the array length. `..` joins strings. Use `//` or `/* ... */` for comments.
- A final bare function call in a result or argument list can supply multiple values. Use `call() @one` to take one. The compiler preserves the older command format and source lines for trace comparison.
- `import("@lib/...")` loads a helper immediately. `vm.module("@lib/...")` defers the load. Choose the same wait, skip and timing helpers as the calling sequence.
- These are trusted first-party sources. GeoraMod remains the public mod interface. Dropping source files into the installed scripts directory has no effect.

## Migration history

| Phase | Implementation and checks |
| --- | --- |
| L1 and L2 | `tools/sequences/audit.py` inventories modules, direct and lazy imports, command catalog entries, handlers, waits, guarded regions and camera calls. It checks staged names and format versions. The site counts are static estimates. |
| L3 | `game/src/sequence/program.hpp` defines the little-endian SEQ 1 format. `runner.hpp` owns call frames, locals, captured values, branches, protected calls, waits, returns, instruction limits and object collection. |
| L4 | `tools/sequences/flow.hpp` uses recursive descent and expression precedence to emit instructions directly. `convert.cpp` builds one output per module. `publish.py` records generated file hashes and prunes unchanged obsolete files. |
| L5 | Action, combat, monster and effect entries call the existing native handlers via typed catalog signatures and generic numeric calls. Native result slots retain tagged float/int behavior and unwritten outputs. |
| L6 and L7 | Map, NPC and cinematic modules share the same runner. Guarded skip paths, per-field waits, deferred menu results and authored-tick overrides remain at the original controller boundary. |
| L8 | Shared helpers support eager and lazy imports. Event argument modules execute with a separate reader and no gameplay bindings. Their dense arrays and value types are checked before publication. |
| L9 | `parity.cpp` compares exported handlers against a local historical engine build. `replay.py` compares actual Windows traces and final frame bytes. |
| L10 | The normal CMake graph builds a C++20 host compiler. WSL staging, CI packaging, Windows archives and playtest packaging select the compiled files. No Luau dependency download is required for a game build. |

The historical names `luau_runtime` and `luau_bindings` and in-memory handle prefix remain for compatibility with existing callers. The registry generator reads the existing JSON catalogs in `tools/luau`. Only the test executable registers the source compiler for temporary fixture scripts. The optional reference checker and historical research tools are outside the game build.

## Ownership and scheduling

1. The file layer maps a folded retail key to a handle only if its kind and replacement exist.
2. The controller owns a runner. Immutable sequence code is cached by module. Each instance owns its mutable module tables and stack. A retired arena invalidates that instance. The runner collects unreachable frames at instruction boundaries, including self-referencing closures.
3. A named handler takes precedence over its numeric alias. A plain wait accumulates one authored frame. A field wait can resume on the next simulation field. The host keeps the authored-tick override scoped across nested controller calls.
4. An unhandled script error ends that invocation. Errors in a module initializer mark its controller broken. A syntax error stops the build. Keep the executable and scripts directory from one build together.
5. Saves, settings, inventory IDs and GeoraMod campaign records are outside the sequence format. The runner does not serialize an instruction pointer to a campaign.

## Reproduce on Windows

Use a separate stage. Keep the reference executable beside its own scripts directory. The replay command expects a fresh results directory and creates isolated temporary profiles.

```powershell
python -B tools/pc-build/build_ct_wsl.py --jobs 6 --stage-name Flow-stage --target darkchronicle --target darkchronicle_tests
$stage = "../windows-native-build/Flow-stage"
python -B tools/sequences/audit.py "$stage/scripts" "$stage/inventory.json"
python -B tools/luau/audit_bindings.py
python -B -m unittest discover -s tools/luau -p "test_*.py"
$env:DC2_GAME_SRC = (Resolve-Path game/src).Path
& "$stage/darkchronicle_tests.exe" "--gtest_filter=*Luau*:*Script*:*EventArg*:*MonsterNative*:*Sequence*:*EffScript*:*EventAsset*"
python -B tools/sequences/replay.py $referenceExe "$stage/darkchronicle-raster-build.exe" $gameData $freshResults
```

The differential harness is optional. Point `legacy_sources` at an archived copy of the old `game/src/luau` tree. Build against a local reference checkout of Luau 0.740 in WSL. Run from the project root and supply the current sequence directory. No reference code enters the client.

```bash
cmake -S "$reference" -B "$refbuild" -G Ninja -DLUAU_BUILD_TESTS=OFF -DLUAU_BUILD_CLI=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build "$refbuild" --target Luau.VM Luau.Compiler -j4
g++ -std=c++20 -O2 -Igame/src -I"$reference/VM/include" -I"$reference/Compiler/include" -I"$reference/Common/include" tools/sequences/parity.cpp -o "$refbuild/compare" -L"$refbuild" -lLuau.Compiler -lLuau.Ast -lLuau.Bytecode -lLuau.VM -lLuau.Common
for mode in 0 1 2; do
    "$refbuild/compare" "$legacy_sources" "$sequences" "$mode" || exit 1
done
```

The three modes supply synthetic zeroes, ones and a skip after the first wait. Each entry stops after 16 resumes or 256 recorded commands. Matching prefixes do not establish equivalence after the cutoff. Aliases count as entries. The two effects `sun_rose` and `giltoni2_fire_bolt` raise division-by-zero errors on both sides with synthetic zero inputs. The ones run exercises these with nonzero values. Check real replays separately because synthetic values cannot exercise every quest, camera path or native side effect.
