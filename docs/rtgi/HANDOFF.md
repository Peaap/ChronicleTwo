# RTGI handoff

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
| Settings | PC Settings → Display: Off / Low / Medium / High, plus Auto GI and stylization controls. Per-area overrides in `port/assets/rtgi/areas.json`. |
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

- Local branches `rtgi-phase1-local` through `rtgi-phase5-local` in both ChronicleTwo and `tools/kazarov`. Latest: ChronicleTwo `e3314df0`, Kazarov `ff2006b`. Nothing is pushed.
- Pre-existing **Save & Apply** menu edits are uncommitted in the working tree. They are not part of GI. Don't commit them with GI work, and don't discard them.
- A clean-checkout build hasn't been verified since Phase 2.

## Open issues

1. **Lanterns are nearly invisible.** Emitter-only difference is at most 3 RGB levels. In `../outputs/rtgi-phase-5/palm-lamp-comparison.png`, only the small sconce is tagged; the large lit window next to it is not tagged at all. There is no emitter-specific strength setting; `areas.json` only overrides `max_distance`.
2. **Strange Tree Medium** measured 58.5 FPS before the 128-unit near-camera cutout limit and was never re-timed. Also check whether the cutoff makes foliage bounce pop.
3. **Docker cross-build unverified.** The user keeps CPU virtualization disabled, so Docker/WSL2 can't run locally. Don't try to enable it. `.github/workflows/` has `linux.yml` and `windows.yml`; check whether CI already covers the cross-build.
4. **Scaled DLSS** (Quality/Balanced/Performance): outlined bodies don't receive GI. Documented in Display help. Accepted for now.
5. **Sun and moon not modeled properly.** No time-of-day sky color on ray miss, no directional shadow ray for bounce, no history reset on time skips. Planned as a later phase.
6. Ghosting and frame pacing are only spot-checked. Live morph and fragment casting were never verified in game.

## Next tasks, in order

1. **Housekeeping.** Consolidate the phase branches into one clean branch per repo, with Save & Apply in its own separate commit. Build and run focused tests from a clean checkout. Re-time Strange Tree Low/Medium/High (5 s each, 1080p DLAA) with the cutout limit, and check for foliage bounce popping.
2. **Emitter tuning.** Tag lit windows and other large glowing surfaces as area emitters, starting with the window in `palm-lamp-comparison.png`. Add an `emitter_strength` multiplier to `areas.json` and global settings, applied only to emitters and point lights, with its own cap. Capture the lantern spot at 1×, 2×, 4× and report wall and pavement RGB change.
3. **CI for the cross-build.** Check the existing workflows; draft a change only if needed, and don't push without the user's approval.
4. **Sun and moon phase** (only after the user playtests). Current directional light per frame in hit shading, time-of-day sky on ray miss, one shadow ray toward the sun/moon from bounce hits (High-only if costly), NRD history reset on time skips, and a day/night screenshot pair.

Ask the user which task to start. They also playtest themselves and tune by eye.
