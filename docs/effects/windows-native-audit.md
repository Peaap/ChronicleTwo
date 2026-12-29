# Windows-native effects and Vulkan audit

**Decision** — Keep the game in charge of effect events and timing. Give every visual a common routing table, with the existing renderer as the default. Generate initial Effekseer assets from declarative emitters, adapt selected sprite scripts, and hand-author replacements for procedural geometry only where they improve the result. Preserve screen-space and simulation systems. This covers towns, dungeons, battles, cutscenes, minigames and menus.

Scope is the local `windows-native` working tree based on `5b4c840e` and Kazarov `1303a13`, including local edits, plus the installed imported archive. Line references describe this checkout. No Effekseer integration was found. All conversion counts below describe candidates. No asset has been converted or visually certified.

## What the audit counted

| Source | Finding | Disposition |
|---|---|---|
| Text emitter files | 29 .em and 2 .eff, 18 distinct file hashes | Parse 28 files that contain blocks. Quarantine the separate standalone waterfall loader and two fragments. |
| 54 block occurrences | 53 populated and 1 empty, 30 distinct command bodies including the empty one | 12 low-risk occurrences across 9 bodies, 40 with math or blend review, 1 unresolved texture, 1 empty. |
| Script registry | 218 entries excluding END, 173 CHR and 45 IMG | Route by base ID **and** resolved pack/module. The asset type alone does not describe how an effect draws. |
| Installed model files under dungeon/eff_script | 144 glTF files, 122 with animation arrays, 1 with skins | Extract dependencies automatically. Keep native playback until frame, attachment and material equivalence is demonstrated. |
| Luau effect modules | 254 files, 253 distinct byte hashes | 220 dungeon effect scripts, 32 article scripts, 1 Spheda and 1 nested chest script. |
| Native source | 87 C++ files with 4,802 effect-related token/line pairs, 151 files in wider search | Search leads, including callers, utilities and false positives. These are not effect counts. |

Do not add these rows. The same explosion can be a registry entry, model, Luau module, event call and C++ draw. Hashes ignore the surrounding context for emitter bodies. Different attachments, atlases, timings or pack overrides still require separate bindings. No percentage of total gameplay effects can be inferred without recording actual spawns.

### 1. Declarative particles

`game/src/script/effectlist.cpp:477`, `CEffectList::LoadEFPFile`, reads up to 64 emitter members, budgets pools before allocation, enters texture documents and constructs managers. `game/src/script/effect.cpp:1677,2075` contains 47 named commands plus the terminator and typed/text replay. `game/src/platform/model_assets.cpp:1937,2873` also supports character resources via `CharacterEffect`. A search of 29,518 archived JSON files found no literal EFFECT_START or ALPHA_TYPE. This does not exclude encoded commands, external overrides or runtime generation.

`CMap::CreateEffect`, `DrawEffect` and `EffectStep` in `game/src/object/world/map.cpp:417,1364,2120` matter for instancing. The map builds packets once, then draws them at active map and visible part function points with local references, black fog and a 1.015 depth bias. Independent random simulations for each placement could visibly desynchronize copies. Preserve shared simulation and separate transforms. Character attachments also need bone transforms and visibility.

| Data | Automatic work | Parity constraint |
|---|---|---|
| BUFFER_SIZE, EFFECT_START/END, WAIT_FRAME, REPEAT, NUM, COUNT | Preserve ordered controllers, capacity, count and lifetime in intermediate data | `CEffectManager::Ctrl` at 1768 starts controllers sequentially after max(1, wait + 1) authored frames or selects one directly. Preserve loop sentinels and pool saturation. |
| POS, VELO, ACC, SIZE, SCALE, SVELO, ALPHA, type and control points | Generate initial transforms, curves and billboard parameters | Bake samples using the game evaluator. `CEffect::Step` at 307 expires at life + 1 or on missing texture. Check the first and last visible frames. |
| TEX_NAME, TEX_GET_RECT, IMG_NAME | Resolve pack.json texture_members, texture document entry and referenced levels | 52 matches by name. Validate every mip, sampler, atlas and active variant before approval. `effect/ka00.em` needs an external lookup for g0401_08. |
| VELO_MUL, ACC_MUL, MOVE_TYPE, SCALE_TYPE, random curve controls, GRAVITY | Export values and classify for baking or a runtime driver | `AdvanceParticleMotion` at 261 composes fractional updates, including authored boundaries for signed multipliers. Gravity is distance dependent. Constant acceleration cannot generally reproduce it. |
| Randomness and blend | Export ranges and blend keys | `UniformityRand` and `RegularityRand` at 58–77 consume different numbers of rand() draws. Type 2 needs review even with one sample. Explicit blend overrides need image comparison. |

`CEffectManager::CreatePacket` in `effectlist.cpp:65–155` uses greater-or-equal depth, no depth writes, X scale for both axes, 128 times particle alpha and inclusive atlas endpoints. The controller defaults to additive blending (`effect.cpp:981`). Verify the effective state after environment translation. `CEffect::Draw` at 511–513 repeats the same blend comparison in two branches. Do not take that helper as the reference for the packet route.

**First fixtures** — `map/d/d01/f01/d01f01.efp/d01ef.em` ef01/ef02 and `map/s/s17/s17.efp/sibuki.em` si/si2/si3. Include `map/g/g01/g01.efp/taki.em` for random-distribution review. Keep `map/s/s59/s59.efp/e01.em` e4 as an empty slot until its index semantics are checked. The unrelated standalone `effect/taki.em` uses LOAD_EFFECT outside the named command table and `effect/taki.eff` contains ME. Reachability is unknown.

### 2. Scripted effects and gameplay

`game/src/script/effscript.cpp:62,5771,5934,6107` defines the registry, creation path, native construction and resource lookup. `game/src/luau_runtime.cpp:105,1692` classifies paths and resolves a folded .stb key against the module index by removing the extension. The historical manifest is not the runtime lookup table. The default paths resolve 209 base rows to 205 distinct source modules. 49 modules are outside that direct match. Pack-specific loads can resolve differently.

* No matching default source module for base IDs 112, 117, 118, 119, 201, 205, 215, 216 and 217.
* 210 direct resource paths matched the ZIP. ID 26 has a blank resource name. IDs 116, 117, 119, 205, 215, 216 and 217 lack an exact folded resource match. Check pack paths, optional branches and overrides before treating these as bugs.
* Across Luau source, the scan found 263 event.create_effect, 152 event.load_effect_base and 104 event.load_effect_base_pack call expressions. They indicate entry points, not execution frequency.

| Visual APIs detected | No direct collision/damage calls | Direct collision/damage calls | Total |
|---|---:|---:|---:|
| Sprite only | 54 | 16 | 70 |
| Model only | 65 | 106 | 171 |
| Both | 7 | 6 | 13 |
| Total | 126 | 128 | 254 |

42 modules use sound, 73 spawn child effects, 2 call commands and 85 reference random APIs or the particle helper. Flags overlap. Of the 54 sprite-only modules without direct collision or damage, **45** also lack detected sound, child spawning and command calls. All 45 use external state, including work vectors, and 38 involve RNG. They are candidates for extracting sprite parameters and generating templates with a runtime adapter. No complete Luau script is cleared for deletion. The scan uses direct pattern matching and accounts for `lib/effect/particles`. It cannot prove purity through aliases or arbitrary helpers.

| Example under game/src/luau/dungeon/eff_script | Keep in the game | Proposed visual work |
|---|---|---|
| muzzle_flash, guard_flash | spawn, variant, work vectors and timing | Extract atlas, size, color and visibility. Verify short pulses at native 60 Hz. |
| footstep_splash, normal_heal | owner, surface events, RNG and interpolation identity | Template spray and spark bursts, compare sample timing. Check article and Spheda versions separately. |
| gun_bullet, bomb_explosion | trajectory, hit windows, damage, sound and termination as applicable | Replace visual output only. Test hit and miss with the same seed. |
| monster_fireball_homing_flight | homing, collision and child events | Bind a visual handle to the live transform. Keep impact spawning authoritative. |
| max_charge_attack | animated model, owner pose, named motion and offsets | Keep mesh playback. Hand-author optional accents referenced to existing frames. |

`CEffectScriptMan::Step` at 588 handles authored boundaries, pauses, Luau resumes, characters, copies, sprite updates and deletion. `lib/effect/timing.luau` waits in step fractions. `Draw` at 6405 renders all models and copies before all sprites. `PortDrawEffectSprites` at 6255 applies offsets, blink, light, independent XY scale, rotation, texture, blend and optional lighting capture. `SpritesInterpolate` at 5720 singles out normal_heal and normal_heal_spark. Keep the current on_finish, hidden, group and slot semantics. Do not substitute a particle lifetime for the game object's lifetime.

### 3. Native families

| Source under game/src | Ownership and migration |
|---|---|
| object/dun/dng_effect.cpp:2388–2487, 2738–2787, 2872–3526 | Map light balls, battle effects, elemental cold, wind, fire and lightning. Extract constants and texture references. Hand-match procedural shapes, phases, counts and contacts. |
| object/dun/dng_effect.cpp:3696–3912 and object/dun/swordeffect.cpp:181,310–375 | Sword luminosity, wire, healing and trails. Keep two endpoint histories and subdivision logic until a ribbon passes rapid swing, pause and teleport tests. |
| object/world/editeff.cpp:358,466, editexception.cpp:545, editmapeffect.cpp:12–96, map.cpp:1419 | Georama fire, geysers and world attachments. Template billboards, retain build state, weather, lights, palette animation and raster distortion. |
| object/dun/dng_main.cpp:1586–1614 | Rain draws 132 screen-space lines with depth disabled and draws random numbers during rendering. Preserve random consumption and screen-space behavior before changing it. |
| object/world/water.cpp:627–722 and vu1/water_geom.cpp | Keep water geometry, height field, surface sampling and refraction. Only spray, droplets and mist are visual extraction candidates. |
| render/screeneffect.cpp:136,301, script/effectlist.cpp:295–419, render/outline.cpp:224,290 | Keep depth of field, lens flare sampling, wipes, captures, previous-frame fades and outline alpha operations in Kazarov. |
| UI, inventory, minigames, event calls | Retain input, logical anchors, clipping, feedback timing and draw layer. Replace only explicitly tagged decorative visuals. Generic sprite interception would also capture UI and text. |

## Renderer contract

Paths starting with `gfx/` below are relative to `tools/kazarov/src/cpp/`. Windows configures raster with KZ_PORT_RAY_TRACING and KZ_PORT_NRD off (`tools/windows/configure.ps1:38`, `tools/kazarov/cmake/KazarovPort.cmake:10,132`). Code present for optional features does not establish that a particular executable runs them. The local profile requests async rendering, interpolation off, supersampling, DLSS Quality and RT off. `game/src/main.cpp:344–361,628–654` handles overrides and disables interpolation for native 60 or DLSS. Headless/screenshot modes force the render thread off. The compiled Streamline path depends on SDK provisioning and device support (`gfx/streamline.cpp:374`). Actual live DLSS activation was not verified.

### From gameplay to the GPU

1. **Tick and record.** `game/src/render/mglib.cpp:2199,2235` opens a frame and begins display-list recording. Game draw code emits state, geometry, target changes and copies in order. `mgEndFrame` at 2280 flushes uploads, closes the list and renders or queues the canonical tick under RenderLease. `game/src/present.cpp:1062` can prepare an endpoint. `gfx/displaylist.cpp:3172,4102,4135,4312` separates recording, replay and presentation. A single simulation tick can have multiple replays. A live mutable particle manager in Replay would race or advance effects twice.
2. **Models.** `game/src/render/mg_visual.cpp:1454,2022` uses resident vertex/index meshes or immediate indexed runs with Prog0 transforms, palette and per-run material state. `mglib.cpp:1946` forwards Prog0. `gfx/draw.cpp:2519–2721` binds indexed buffers and constants. Visible geometry, copies and attachments can use different passes. Keep the current skinned mesh, toon lighting, fog and outline code for model effects. `game/src/render/outline.cpp:224,290` issues offset copies and an alpha reset. Inserting effects inside an outline region can create fringes or corrupt later alpha reads.
3. **Sprites and primitives.** `game/src/render/mg_sprite.cpp:268–332,399` projects world billboards to logical Vertex2D corners and chooses triangles for rotated batches or quads otherwise. `game/src/render/mg_drawprim.cpp:505` also reaches `mgPortDraw2D` at `mglib.cpp:1902`. `gfx/draw.cpp:2049–2122` handles prepared draws. Retain the distinction between world-projected and screen-anchored coordinates, including scissor, viewport, physical texture scaling and projection jitter. A universal 2D replacement would lose the semantic source and catch unrelated UI.
4. **Attachments and ordering.** `gfx/draw.cpp:289–309,1933–2044` uses dynamic rendering, cached bindings and explicit scope ends. `gfx/renderer.cpp:1728,3349,3446` selects D32 float + stencil or D24 + stencil, maintains separate canonical/display depth and can redirect scene depth. Main color is RGBA8 UNORM (`tools/kazarov/include/gfx/context.hpp:176`). `gfx/pipelines.cpp:864` uses greater-or-equal for depth-tested draws. Preserve reverse-depth behavior, per-draw depth masks, stencil, channel masks and shared depth. Determine the current target and its size from replay. Neither window dimensions nor swapchain format alone describe it.
5. **Copies and reconstruction.** `gfx/draw.cpp:2424,2838–2964` handles depth copy, planes, transfers and snapshots. `water.cpp:668` snapshots main color before sampling. Existing depth of field uses screen/depth operations. Never sample a writable attachment directly. At `MarkSceneBeforeHud`, eligible canonical replays capture camera/object motion and can run Streamline before HUD (`gfx/displaylist.cpp:3370–3442`, `gfx/scene_motion.cpp:277–300`). New translucent particles do not automatically acquire correct object motion. Test disocclusion, jitter, rapid flashes and trails in motion. Moving them after reconstruction may avoid temporal smearing but breaks water, fog and scene order.
6. **Submit and retire.** `gfx/renderer.cpp:2906,3093,3156–3175,3265,3949,4201` waits for slot reuse, submits with a fence, defers destruction and supports distinct offscreen/present paths. Four frame slots are defined in `tools/kazarov/include/gfx/context.hpp:168`. `gfx/memory.cpp:20,352` pools transient storage. `gfx/resources.cpp:1380,1503,1712,1839` owns textures/meshes. Recorded references can outlive a level, and GPU work can outlive the recording. Retire after both references and fences clear. Preserve startup synchronization. Never introduce a device idle per effect.

### Where to place replacements

* **Dungeon** — `game/src/object/dun/dng_main.cpp:1490–1641` draws water before scene emitters, effect characters, map/heal/battle/weapon primitives, character and monster script effects, rain, subgame visuals and the scene boundary. Target indicators and HUD follow. Conditional paths may omit stages.
* **Town and Georama** — `game/src/object/world/editloop.cpp:2938–3065` draws characters and shadows, script effects, fire powder, geysers and effect characters **before** water. Edit overlays or world effects, game objects, subgame effects, events and lens flare can follow water before the town boundary. Screen functions can follow the boundary.
* **Consequence** — Preserve an ordered draw entry at each original site. The town water snapshot must include earlier effects and exclude later ones. A single end-of-world injection cannot reproduce both paths. Keep per-manager models-before-sprites order and distinct event/menu layers.

### Material compatibility

`game/src/render/mg_drawenv.cpp:52` converts blend macros to GS state. `gfx/shaders/draw_body.glsl:113–160` performs palette lookup, TEXA and alpha tests in GS units. Vertex modulation uses 128 as unity, and the texture alpha mapping saturates. GS blending uses ((A − B) × C / 128) + D. `gfx/README.md:165–269` describes source alpha, destination alpha, constant factors and dual-source cases for targets without alpha. Do not normalize all colors by 255, infer blend mode solely from a numeric tag or assume RGB parity preserves destination alpha. Compare both RGB and A over dark, light and translucent backgrounds. Check indexed and RGBA textures, logical-to-physical texel scale and atlas padding.

## Implementation recommendation

1. **Trace first.** Add an opt-in runtime log at load, spawn, packet and draw sites. Record scene, pack, base, script, event, controller, owner, frame, seed state, texture variant, target, depth, blend, count, lifetime and order. Distinguish visibility from simulation. Include level changes and menu previews. Use this to rank actual coverage and remove unreachable candidates.
2. **Generate locally.** Keep a versioned intermediate record per pack, source hash, block ordinal and attachment. Include dependencies and clocks. Generate templates from the 12 simple occurrences first. Validate conversion using a pinned Effekseer tool/runtime pair and round-trip a known asset before automating export. No compatible project writer or working export toolchain was demonstrated here. Resolve assets from the user's data and datapack priority. Do not ship extracted assets. Add build/staging and updater support only for the runtime, original resources and conversion tooling.
3. **Bridge at the draw site.** Prefer evaluating effect visuals on the simulation side and freezing draw data for each list. Start with a custom sprite adapter to the existing ordered geometry path for compatible materials. This requires implementation and comparison. Keep specialized or unsupported states native. For full Effekseer Vulkan rendering, first prove pipeline compatibility, command ownership, queue use, reverse Z, jitter, descriptor rebinding, blend equations, resize and device loss on the WSL2 Windows build. The [Vulkan API header](https://effekseer.github.io/Help_Runtime/en/_effekseer_renderer_vulkan_8h_source.html) exposes command-list and render-pass interfaces. It does not establish compatibility with this project's dynamic rendering. If an external renderer changes state, restore the target, viewport, scissor, descriptors and cached pipeline state, including `gfx/draw.cpp:1946 ResetDrawState`.
4. **Keep one simulation owner.** Use the existing authored time fraction and pause policy once per tick. Keep gameplay RNG consumption stable, even for effects being suppressed. Effekseer's [seed controls](https://effekseer.github.io/Helps/17x/Tool/en/ToolReference/global.html) do not establish parity with the game's rand() stream. Preserve collision, owner queries, callbacks, audio, attachments and cleanup. Disable only a successfully replaced visual, exactly once. Fall back on asset failure, pack mismatch or unsupported [renderer settings](https://effekseer.github.io/Help_Tool/en/ToolReference/rendererCommon.html).
5. **Acceptance.** Record native and candidate runs at the same seed and camera. Compare per-tick spawn count, first/last visible frames, world coordinates, UVs, alpha, damage and hit ticks, RNG after the effect, sound and child events. Capture before/after water, outline, DOF, scene reconstruction and HUD at 16:9 and ultrawide, base and 2× textures, normal speed, pause, cut and repeated transitions. Test both deterministic recording and real async play. Check resource plateaus and CPU/GPU p50/p95 at matched particle counts. No visual parity, performance or dynamic-rendering compatibility claim until these pass.

## Baseline verification

The existing staged `darkchronicle_tests.exe` ran on an RTX 5070 (reported Vulkan 1.4.357). This was a local binary check, without a fresh build. The combined run took 178.3 seconds. **392 passed, 10 skipped and 9 failed** across 411 tests. All 79 tests in suites containing Effect passed. Vulkan validation layers were unavailable. Other skipped GPU diagnostics also remain unverified. See [per-test results](baseline.csv).

* In separate fresh processes, the three GfxGpuMeshDc2 GuardedZeroSamples tests, three MgTextureGpu high-resolution tests and two MgDrawPrimRender atlas tests all passed. Combined-run failures included a scale of 1 instead of 2 and incorrect sampled colors. Investigate shared state or environment and order before using atlas comparisons as a release gate. The cause is unproven.
* `GfxMisc.MeshBoundsFollowTheFlagAndAreInvalidatedByUpdates` failed again. `tools/kazarov/src/cpp/tests/gfx_misc_test.cpp:1676–1712` expects known bounds to track NearSafeFogEnabled. `gfx/resources.cpp:1754–1781` computes bounds for valid finite geometry independently of that flag. At 1828 updates invalidate bounds. Reconcile the expected contract before changing behavior.
* These are existing renderer tests. No Effekseer code was run, no live coverage trace or visual comparison was performed and no renderer behavior was changed.

Run from the staged build for the same selection with `darkchronicle_tests.exe "--gtest_filter=*Effect*.*:Gfx*.*:Water*.*:Vu1WaterGeom.*:Vu1Sprite3dGeom.*:MgSprite.*:Outline*.*:PersistentMesh.*:NativeRenderState.*:MgDrawPrimRender.*:MgTextureGpu.*:MgTanimeGpu.*:MgShadowMesh.*"`. For isolated tests, pass one suite.test name per fresh process.

## Reproduction and inventory

Run `python tools/audit_effects.py` from the source root with Python 3.10+ and the local imported ZIP. Override with `--data PATH --out DIRECTORY`. The scanner does not install dependencies or extract assets. It regenerates the static inventory only. Baseline results and this report are separate snapshots.

* [Summary and sprite shortlist](summary.json), [pack files](packs.csv), [blocks and review reasons](emitters.csv), [model metadata](models.csv).
* [Base IDs](registry.csv), [module flags and calls](scripts.csv), [Luau references](luau-sites.csv). A blank bases column means no matching default registry path. In the summary the trailing 1 or 0 on a visual class indicates the presence or absence of direct collision/damage calls.
* [Native methods](native-methods.csv), [native tokens with line numbers](native-sites.csv), [broader C++ scope](native-scope.csv). Search matches can include declarations, comments, inactive code or unrelated names. Generated assets, arbitrary datapack overrides, other game revisions and code without recognizable names are outside verified coverage.
