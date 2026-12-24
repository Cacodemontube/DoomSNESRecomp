# Single-view renderer experiment requested 2026-12-13

Authorization: after completing the report15 CPU/FPS fixes, preserve that
build as a rollback, create its dist, then work on an isolated experiment
replacing the three visibility-camera passes with one full widescreen view.
Keep the original performance objective, geometry/pop-in fixes, interpolation,
physics and feature support. Do not substitute removing side coverage for
building the whole view. No GitHub publication is requested.

## Stable boundary first

R6 is `0.04-performance-2200g-r6-20261213`. Its distribution and rollback
must be verified and preserved before experimental source changes. The
rollback contains the clean runtime plus a private source/profile snapshot.
Keep r2-r5 ZIPs and the existing main development executable unchanged.

## Source evidence and approach

- `RenderViews` currently builds center and +/-45-degree private GSU views.
  High-resolution composition merges them into one map-space scene.
- `DoomResolutionMapVertex` already transforms immutable native map vertices
  using the exact presentation camera, rather than rounded GSU vertex RAM.
- `DoomResolutionRecoverEdges` already reconstructs front-facing edges across
  the level from guarded ROM map/texture tables and current interpolated
  sector RAM. It does not depend on side-camera visibility for those edges.
  This is a useful existing foundation for a coherent host geometry pass.
- Side cameras also discover sprites and selected native frames/light maps;
  removing them without replacing discovery would lose side-view objects.
  Recovering wall geometry alone is insufficient.
- Three jobs run in parallel today. Removing two jobs does not imply a 3x
  picture-rate gain; measure CPU work and the remaining critical path.

Start with an opt-in high-resolution widescreen path using one center GSU
capture plus full-width host map geometry and complete sprite discovery.
Compare it against the retained three-view path from the same frozen inputs.
Then investigate replacing center GSU geometry with a native host builder,
while retaining required native message/HUD stages. First derive sprite
selection, flip, native light-map and animation semantics from the reference
source. Preserve current native simulation and all captured input ownership.

## Isolation and acceptance

Use a separate build directory and version. Compile experimental behavior
behind an OFF-by-default option; keep an explicit three-view comparison mode.
Do not overwrite r6 distribution, rollback or main executable.

Before promotion, test full-width walls/floors/ceilings/sky and sprites,
door/lift height changes, sector crossings, projectile types, texture pegging
and offsets, lighting, imported rotations, aspect/resolution changes,
vertical look, menus and transitions. Use default and dense map positions,
multiple headings and interpolation fractions, and inspect complete raster
differences against the stable reference. Check for missing geometry and
sprites at the side boundaries, not only center screenshots or FPS counts.

Native register/clock/RAM outputs and input behavior must stay unchanged.
Measure completed-picture cadence, frame-time tails, native progress and
audio on four logical CPUs with actual VSync. A greater counter value from
old/repeated world images is not success. Keep the experiment separate until
these gates pass; actual target-PC testing is still needed for the full goal.

## Research1 checkpoint, 2026-12-13

The opt-in implementation now uses one center private GSU build plus existing
full-map edge recovery and a host port of native sprite discovery. It does not
remove side coverage. Native sector-linked movable/fixed object lists supply
the complete 280-object capacity. The port preserves fixed-point transforms,
image selection, animation, lighting and the existing rotation integration.
ROM instruction signatures and table/capacity checks reject unsupported inputs.
The original three-camera path remains available, including automatic fallback.
Fallback reuses the successful center capture rather than adding a fourth job.

Private source references and live native shading traces identify LightAdjust
at RAM `$67`, not the clipping temporary `$ce` used by the earlier host scene.
Research1 uses `$67` for its sprites and recovered world. R6 is unchanged.
The world raster equivalence test compares geometry/UV recovery using the same
lighting inputs on both paths; it is not a claim that this lighting correction
is pixel-identical to r6 in every scene.

Validation recorded under `optimization-work/report15`:

- 500 poses: 25 map positions, four headings and five interpolation fractions,
  each with three pitch offsets. All 260,928,000 world pixels match the
  three-camera recovery oracle; 174,120,885 pixels are non-black. The differing
  canonical edge lists do not affect these tested pixels.
- All 5,385 reference sprite identities/images/dimensions are found. All 1,790
  traced native color maps match. The other reference objects did not have a
  valid native trace map and are not treated as lighting oracles.
- All 3,765 center sprites match native position and integer anchor. The
  complete center sprite raster, including wall occlusion and sampling, matches
  across those world comparisons, with 699,770 sprite-covered pixels.
- A synthetic live-list case retains 90 fixed sprites, exceeding the earlier
  combined 84-sprite array. The implementation allocates the full native pools.
- All 60 scripted native-state dump files match r4 byte for byte. Forced
  fallback also preserves all 60 files, records zero accepted experimental
  passes and performs exactly three camera jobs per fallback.
- Clock, OSD, replay-history, opcode-cache and dispatch tests pass; the ROM-backed
  renderer state/clock tests and 120-view projectile/sector-crossing probe pass.
- Experimental profile data was trained in its own directory, then compiled
  in USE mode without missing-profile or coverage-mismatch warnings. The r6
  profiles, rollback source archive, runtime and ZIP remain unchanged.

On the local i7-10700 restricted to four logical CPUs, the clean software/dummy
driver comparison from the same executable measures 80.677 pictures/s and
4.620 ms composition with the three-camera reference, versus 90.939 pictures/s
and 2.797 ms composition with Research1: about 12.7% more pictures and 39.5%
less composition time. Native progress remains approximately 60 fields/s and
both add zero audio errors. This is not a Ryzen benchmark or monitor test.

The exact packaged ZIP was separately extracted and run with actual Direct3D11
VSync=1, 2x resolution, FPS overlay enabled and four logical CPUs. Its late
window measures 60.000 presented pictures/s and 60.085 native fields/s, zero
added audio errors, and all 103 common native camera endpoints matching the
control. One-camera passes are recorded with zero side segments and zero
fallbacks. The automatic five-file report ZIP passes integrity checks. Recorded
rolling FPS agrees with independently recomputed rates within 0.003 FPS.
A captured gameplay picture was inspected; this is a limited visual check.

Distribution:
`dist/DoomSNESRecomp-SingleView-Research1-20261213-Windows-x64.zip`
(43 files, 6,444,940 bytes), version `0.04-single-view-research1-20261213`.
ZIP SHA256 `52a910b17759087fd5ef418d1c463b1883aff8b286457f282a3744043c76de1d`;
EXE SHA256 `3ea2ecf053dd950ce9bf5682611893a7810519393a4ceee999c4e13ca3497c6b`.
Extract separately and supply the user's own US ROM. Reports are automatic on
normal close. The package has a GUI executable with console disabled.

This remains a separate trial. Exact side-sprite placement, imported rotation
assets/mod combinations, dense/dynamic maps and extended transitions still
need broader visual coverage. Actual Ryzen performance and the user's movement
experience require a new report. Do not promote this over the preserved r6
checkpoint or mark the full optimization goal complete on these local results.

## Extended validation after packaging

The probe now optionally modifies native current/previous sector endpoints to
exercise opening low/closed sectors, raising floors and lowering ceilings.
It restores both source RAM images afterward and the enclosing state checks
still pass. These are synthetic endpoints on the captured map, not a claim
that every actual door/lift sequence or level has been played.

`DOOM_SINGLE_VIEW_DYNAMIC=1` runs the baseline plus all three sector scenarios.
Each uses 500 camera poses with all five interpolation fractions and three
pitch offsets. The stock-sprite run compares 1,043,712,000 world pixels with
zero differences, plus zero center-sprite raster differences across 2,788,849
sprite-covered pixels.

The same 2,000-pose run also passes after importing the user's local full Doom
IWAD through the actual rotation importer. Its 1,043,712,000 world comparisons
and 2,602,969 center-sprite-covered pixels match. All 2,080 rotated sprite
observations select the same imported patch in both builders. No imported
assets or WAD are added to the distribution.

Independent side-camera records are now used to check side sprite positions,
after transforming their separately rounded native coordinates to the output
camera. Across 6,480 observations, maximum lateral/depth differences are
2.193255/2.354219 map units, within the four-unit bound from separately rounded
fixed-point transforms. This verifies bounded placement, not pixel equality
of differently oriented camera projections or complete side sprite occlusion.

Commands use `doom_single_view_probe <owned ROM> <local fixture>
--single-view-geometry`. Add `DOOM_SINGLE_VIEW_ROTATIONS_WAD=<owned WAD>` and
`DOOM_SINGLE_VIEW_ROTATIONS_DIR=<new private output directory>` for the imported
rotation run. `DOOM_SINGLE_VIEW_QUICK=1` limits each scenario to one fraction;
the recorded full results above do not use that shortcut. Logs and machine
summary are in `optimization-work/report15/single-view-extended-validation.json`
and the adjacent `single-view-*-dynamic-full.log` files.

Only test code and documentation changed after packaging. The Research1 ZIP
hash remains `52a910b17759087fd5ef418d1c463b1883aff8b286457f282a3744043c76de1d`.
The existing ZIP remains the trial to send; no replacement download is needed.
Target-PC performance, broader real map/mod playthroughs and live movement
feedback remain unverified. The full optimization goal remains active.

## Native multi-level and mode coverage

A separate local trace build in `build-single-view-validation` uses the normal
native level-warp code to load E1M8, E2M4, E3M1 and E3M8. Both the reference and
experimental paths load all four maps, turn through four sampled headings,
pause/resume and close normally without recorded renderer failures. The
experimental runs record respectively 431, 408, 1070 and 423 one-camera passes
with zero fallbacks. These trace runs are correctness checks, not performance
measurements, and do not replace the non-trace shared binary.

Additional E3M1 startup-mode runs pass at 4:3/2x, 16:9/1x and 32:9/4x, including
pause/resume. The first two correctly record zero experimental passes; 32:9/4x
uses the one-camera path. The initial 1x harness attempt was configured
incorrectly: an enabled render-resolution feature with scale="1" selects the
default 2x. The corrected test disables that feature and verifies the reported
scale is actually one. This was a harness correction, not a game fix. These
are startup-mode tests; they do not prove every live hotkey transition.

Fresh map fixtures revealed why the earlier sprite-map heuristic is too weak:
native sprite list pointers can still refer to plausible old color-map bytes
when host rendering skips the native draw. Those bytes are not an independent
native lighting oracle. The earlier geometry/identity results remain useful,
but the earlier center color/raster comparison should be read with this limit.
The probe now supports `DOOM_SINGLE_VIEW_NATIVE_ORACLE=1` together with
`DOOM_HIGHRES_NATIVE_DRAW=1`: it runs native drawing, observes actual center
and side shader calculations, and only compares lighting/center raster for
sprites whose native lighting calculation was traced in that pose.

The stronger full run covers E1M1, E1M8, E2M4, E3M1 and E3M8, five interpolation
fractions, four headings and three pitch offsets. Its 2,460 successful poses
compare 1,283,765,760 world pixels with zero differences. All 9,306 actual
native light-map observations match, and all traced center-sprite raster
comparisons match, including occlusion. Bounded side-camera placement checks
also pass. `single_view_native_oracles.py` writes per-map logs and a machine
summary under `optimization-work/report15/single-view-native-oracles-full`.

Forty synthetic E1M8 test poses cannot complete the three-camera reference
within its 20,000,000-instruction replay limit. Some offset poses can be beyond
usable physical geometry despite a BSP sector lookup succeeding. The probe
explicitly reports these as reference failures, not successful comparisons;
they do not count toward the pixel or pose totals above. The corresponding
live E1M8 run has zero replay failures. Investigation details are retained in
`single-view-level18-reference-failures.log`. This does not claim that arbitrary
noclip positions or all other native-replay edge cases are resolved.

E2M4, E3M1 and E3M8 actual gameplay captures were visually inspected. Broader
playthroughs, exact side sprite occlusion coverage, live mode hotkeys and actual
Ryzen testing remain useful acceptance work. No shared binary or ZIP was
changed by this validation; the existing Research1 ZIP remains the trial.
