# RTGI handoff

> Historical record. Keep the original commands and branch names for reference. See the [Windows engineering guide](../port/README.md) for current instructions.

Handoff from a Claude chat (planning and review) to Claude Code. Written 2026-12-08. Codex implemented Phases 1 to 5; the chat wrote the phase prompts and reviewed each report.

## What exists

Ray-traced diffuse GI for the Dark Chronicle PC port, on top of the existing Vulkan renderer (Kazarov). It is opt-in and defaults to Off.

| Piece | Summary |
|---|---|
| Acceleration structures | Persistent per-mesh BLASes for static map geometry, map-owned TLAS independent of culling. Per-frame-slot dynamic BLASes for compute-skinned actors, Georama parts, spawned objects, cutouts, and CPU morph streams. 128 MiB cap (96 MiB resident, 8 MiB per dynamic slot). |
| G-buffer | Separate depth-tested pass: RGBA16F normal, RGBA16F albedo, R32_UINT receiver ID. High bit marks actor receivers. About 0.1 ms. |
| Trace | 1 to 3 cosine-weighted diffuse rays per pixel, hit shading mirrors legacy ambient, directional, and the four point-light slots. Up to 8 bounded analytic emitters per scene capture. Optional second bounce on High, default Off. |
| Denoise | NVIDIA NRD 4.18.0 REBLUR Diffuse at render resolution. Coarse class (map / actor / invalid) in the packed normal's material bits, threshold 0. |
| Composite | Toon stylization (strength 32%, 3 bands, softness, saturation, tint, cap), composited before `EvaluateStreamline()` and before the HUD. |
| Settings | PC Settings → Display: Off / Low / Medium / High, plus Auto GI and stylization controls. Per-area overrides in `game/assets/rtgi/areas.json`. |
| Existing AO | The old "Ray-traced shadows" option is really ray-query AO, now on the persistent TLAS and renamed to ambient occlusion. |

Presets:

| Preset | Rays/px | Reach | REBLUR history / fast / stabilization |
|---|---:|---:|---|
| Low | 1 | 32 | 12 / 3 / 6 |
| Medium | 2 | 48 | 24 / 6 / 12 |
| High | 3 | 64 | 32 / 8 / 16 |

Contracts for each phase: `docs/rtgi/phase-1-contracts.md` to `phase-5-contracts.md`. Read them before changing GI code.

Reports and captures: `../outputs/rtgi-phase-4/` and `../outputs/rtgi-phase-5/`.

## Decisions already made (don't reopen without new data)

- **Separate G-buffer pass is permanent.** It costs about 0.1 ms (threshold to revisit: 0.3 ms). Merging into the main pass was rejected: it needs `independentBlend`, up to 10,080 new pipeline variants, and G-buffer store/reload across water, DOF, and outline scope breaks.
- **`independentBlend` stays disabled.**
- **PS2 blend emulation stays.** Main-world opaque and cutout draws never use dual-source blending anyway.
- **NRD, not DLSS Ray Reconstruction.** RR needs a linear HDR scene and specular guides the renderer doesn't have.
- **History class is only map / actor / invalid.** Never use per-instance map IDs or per-draw actor indices for history rejection.
- **Receiving and casting are separate mechanisms.** Receiver ID (high bit for actors) vs. caster index. Don't merge them.
- **NRD runs before stylization.** Quantizing noisy radiance breaks the denoiser.

## Rules for GI work

- Every change behind a runtime toggle. GI Off must stay byte-identical to the raster image, and so must the missing-feature fallback.
- Outline pixels must be unchanged with GI on vs. off.
- Run sync validation on Palm Brinks and the Morton's shop round trip after renderer changes.
- The user prefers a **short testing budget**: one short run per check, no long sweeps. If a check fails, investigate that issue only.
- Say "unsure" or "not found" rather than guessing.

## Branch state

Updated 2026-12-08 (housekeeping).

- **Working branch: `pc-port`** in both repos. It holds the GI phase commits, then the PC port work that used to be uncommitted, split by area: Luau 60 Hz timing, engine timing and tools, desktop UI with Save & Apply, gameplay features, tests and docs. Commits in between may not build on their own; the branch tip does.
- Remotes: `origin` is upstream TheMoonPeople (fetch only in practice). `private` is the user's private GitHub repos `Peaap/ChronicleTwo` and `Peaap/Kazarov`, and is the default push remote. `.gitmodules` on `pc-port` points Kazarov at the private repo.
- Old `rtgi-phase2-local`..`rtgi-phase5-local` and the backup `pc-port-wip-2026-12-08` branches are kept and pushed. There is no phase 1 branch in ChronicleTwo.
- Clean checkout of `pc-port` verified from a folder with a space in its path (`DC2 prot\ct-clean-src`): configure with `-Fresh`, build with NRD, and 184 focused tests pass (GI, PC options, desktop UI, timing, Luau, new features). Fixed on the way:
  - Spaced build paths: Cargo's freshness wrapper is now a compiled launcher (`tools/dc2data/cargo-freshness-launcher.cpp`) instead of a batch file, and only native Windows hosts use it, not Linux cross builds.
  - NRD: the local `configure_ct_build.ps1` now passes `KZ_PORT_NRD=ON` with the prebuilt `ct-build-deps/nrd-4.18.0`. In builds without NRD, `GfxGpuRayGi.RedWallBleedsOntoNeutralReceiver` skips its Phase 5 checks instead of failing.
  - `configure_ct_build.ps1 -Fresh` works again (PowerShell 5.1 had split `--fresh` into characters).
- The existing `ct-native-build` is still configured through the junctions in `Documents\Codex\2026-12-05\...\work`. It doesn't need them any more, but switching it to the `DC2 prot` path means a `-Fresh` reconfigure and a full rebuild.

## Open issues

1. **Lanterns: root cause fixed 2026-12-08, tuning still open.** The lamp wall never received GI, so emitter strength had nothing to act on. Three rules caused it, each now behind a toggle (set the variable to restore the old rule; with all four set, the Palm lamp frame is pixel-identical to before):
   - The collector skipped every far-fade map piece (315 of 415 in Palm Brinks). They now join the ray scene unless partly or fully faded; off-screen parts reset to a negative `fade_alpha` and count as shown. `DC2_RTGI_FADE_PIECES=0`.
   - Any additive overlay (`(Cs - 0) * alpha + Cd`, such as the lamp halo sprite and window glow layers) invalidated the receivers under its footprint. Additive overlays no longer do. `KAZAROV_RTGI_ADDITIVE_OVERLAYS=0`.
   - Source-over map draws needed alpha of exactly 1 to be receivers. The floor is now 0.98, which adds the door and window housing. `KAZAROV_RTGI_RECEIVER_ALPHA=1`.
   - Night window pieces `e01h09_03-m0` and `e01h10_03-m0` are mesh emitters (source class `Window`) that emit through their texture. `DC2_RTGI_WINDOWS=0`. Not confirmed: whether the window in the lamp replay shot is one of these. Its panes, the hedge and the awning are still not receivers.
   - New `emitter_strength` (0 to 8, default 1) and `emitter_cap` (default 4) in `video.ray_gi_*`, PC Settings and `areas.json`. They scale emitter spheres, mesh emitters and point lights in ray hits; the cap limits sphere and mesh emitter radiance only.
   - Lamp replay, Medium, wall beside the lamp, mean RGB change against the old image: 1× +4.8/+3.1/+0.9 (max 18), 2× +8.0/+4.8/+1.1 (max 22), 4× +10.8/+7.1/+1.3 (max 25). Pavement: +0.8, +1.1, +1.3 red. The gain flattens because the 0.12 stylization cap limits it. Captures in `../outputs/rtgi-emitters/`.
   - Checked: 81 focused tests, Palm sync validation (0 VUID, 0 hazards), 60.00 FPS at Medium and High in the lamp replay, GI Off unchanged by the toggles. Not run: the Morton's shop round trip (its input fixture was not found), the outline comparison, and other towns and dungeons.
2. **Strange Tree** re-timed 2026-12-08 with the cutout limit: Low, Medium and High each held 60.00 FPS over 5 s (300/300 frames presented, 1080p DLAA, NRD on, standing still at the `dungeon:1:2` jump point). Logs in `../outputs/rtgi-housekeeping/`. High uses distance 44 there, the same as Medium, because of the `dungeon:1` area rule. Still open: whether the cutoff makes foliage bounce pop while moving; the user checks this by eye.
3. **Docker cross-build unverified.** The user keeps CPU virtualization disabled, so Docker/WSL2 can't run locally. Don't try to enable it. `.github/workflows/` has `linux.yml` and `windows.yml`; check whether CI already covers the cross-build.
4. **Scaled DLSS** (Quality/Balanced/Performance): outlined bodies don't receive GI. Documented in Display help. Accepted for now.
5. **Sun and moon not modeled properly.** No time-of-day sky color on ray miss, no directional shadow ray for bounce, no history reset on time skips. Planned as a later phase.
6. Ghosting and frame pacing are only spot-checked. Live morph and fragment casting were never verified in game.

## Next tasks, in order

1. **Housekeeping.** Done 2026-12-08, except the foliage popping check (user, by eye). Save & Apply shares a commit with the desktop UI it depends on. The build follow-ups it found (spaced paths, NRD in the configure script, `-Fresh`, the NRD test skip) are fixed.
2. **Emitter tuning.** Receiver and scene fixes are in (see Open issue 1). Left: tune `emitter_strength` and the stylization cap by eye, confirm the remaining non-receivers (window panes, hedge, awning), and check other towns and dungeons for cost and look.
3. **CI for the cross-build.** Check the existing workflows; draft a change only if needed, and don't push without the user's approval.
4. **Sun and moon phase** (only after the user playtests). Current directional light per frame in hit shading, time-of-day sky on ray miss, one shadow ray toward the sun/moon from bounce hits (High-only if costly), NRD history reset on time skips, and a day/night screenshot pair.

Ask the user which task to start. They also playtest themselves and tune by eye.
