# Report20 and the Research6 direct-geometry experiment

Report20 runs Research5 on the VAIO i3 M370 / Mobility Radeon HD5470,
Windows build7600, legacy Direct3D, VSync1,16:9,2x,requested120FPS.
Executable SHA256 matches the shipped Research5 binary. This is not a
new result from the Ryzen target.

## Actual hardware findings

Research4/report19 -> Research5/report20:

- Displayed pictures/s:22.823 ->22.033.
- Native fields/s:60.101 ->60.100.
- Native guest wall work/field:9.228 ->9.182ms.
- Native raster capture/field:2.481 ->2.512ms.
- Composition/picture:8.815 ->9.191ms.
- Added late-window audio underruns/missing frames:0 ->0.
- Single-view fallback count:0 ->0; no replay failures.

Different routes/actors prevent causal attribution of the3.5% FPS change.
Across173 similar camera buckets, composition10.152 ->10.198ms and
presentation gaps48.957 ->48.064ms are effectively similar supporting
observations, not a controlled benchmark.

The new audio producer-wait measurement totals11.667ms across startup,
and exactly0ms in the measured gameplay window. Audio queue backpressure
does not explain the remaining slow guest stage in this report.
Native simulation keeps pace, but displayed pictures do not reach60.
Geometry replay averages4.376ms/job; host raster3.420ms/call. Replacing
the private geometry replay is a concrete larger target. GPU driver
presentation averages1.222ms/picture, not the dominant reported cost.

## Direct geometry implementation

Private source is retained under optimization-work/report19/direct-geometry-probe.
The experiment seeds scene sectors, view/powerup/sky state and authentic
fixed-point rotation-table values directly from immutable captured inputs.
Existing map-edge recovery builds the whole scene; the native private BSP/
visible-list replay is skipped. Miscellaneous message/face tasks still run.
The actual native GSU simulation, CPU interpreter and their timing remain
Research4's. The existing rasterizer, finite sky sprite-occlusion policy,
sprite discovery, interpolation and complete reference fallback are retained.
Rotation-code/table guards restrict the new path to supported input.

The initial replay-skipping oracle exposed a reference-fidelity issue:
legacy metadata used temporary RAM$ce (values varied34,90,108), whereas
the live single-view renderer explicitly overrides that with authentic
LightAdjust at$67. The private oracle now asserts the candidate's authentic
value and normalizes only the reference to the same live baseline. No
product lighting change was made to hide a mismatch.

Validation covers3960 successful poses and2066549760 world raster pixels
with zero differences, plus center-sprite placement/occluded-raster and
lighting/image checks. E1M1 includes synthetic door/floor/ceiling changes
at five interpolation fractions. Four more map fixtures cover500 poses
each except one with460 successes and40 pre-existing reference replay
failures; those40 are explicitly excluded, not fixed or counted as passed.
Additional100-pose3x/4x/wider-view tests pass. A positive message fixture
compares101100 message pixels. Normal private tasks fall to46 instructions
per pose in these fixtures; the native game itself is still emulated.

## Exact Research6 package

dist/DoomSNESRecomp-SingleView-Research6-DirectGeometry-20261215-Windows-x64.zip

ZIP SHA256:
333459b024559672bc5b258d7d666108db63644664d83e5f38704ab9bffc826f

Executable SHA256:
453ca4fb10150ff43a93f966378cb5ab35ec3e73f3b30cf1a39ed8a89e7b6e5a

The43-file x64 GUI package defaults to direct geometry without console
commands. DOOM_DIRECT_HOST_GEOMETRY=0 is the diagnostic reference switch.
No supplied ROM/WAD/save or private compiler/replay data is packaged.
Controlled object reuse retains the frozen Research4 native GSU object
and compiler profile; isolated renderer/host sources and main version
metadata are the only replacements. Host changes only append passive
audio-wait reporting; texture formats remain Research4's.

Exact package checks:

- All60 memory-component files at12 checkpoints,12 clock/beam records,
  24 PPU/GSU records and12 native framebuffers match the native baseline.
  This is not a full CPU/APU state proof.
- Direct3D11/VSync/WASAPI runs match103 native endpoints, at60.001
  pictures/s with four logical CPUs and59.999 with two. Both add0 measured
  gameplay audio errors. FPS-counter and generated report ZIP checks pass.
- Forced fallback executes complete side views, preserves103 native
  endpoints, adds0 measured audio errors and has no replay failures.
- Four dump-free software capacity tests use the same final executable,
  reference0 versus default direct mode,240FPS request,VSync0,mask15 and
  silent real WASAPI output. Pair A:198.903 ->208.407 pictures/s (+4.78%);
  reverse pair B:199.630 ->206.487 (+3.43%). Composition falls32.6% and
  30.1%; whole-process CPU time falls5.6% and6.2%. All add0 measured
  gameplay audio errors. These are local results, not VAIO/Ryzen results.
- Intrusive dump-enabled state validation adds3 underruns/735 missing
  samples. Keep it separate from dump-free performance/audio acceptance.

Research4,Research5,the main development executable and the explicitly
protected diagnostic r2/r3 ZIP hashes remain unchanged. Canonical renderer
and GSU sources remain untouched by the direct experiment.

The new Research6 is ready for an actual hardware comparison, with
Research4 retained as the baseline/rollback. Actual Ryzen/VAIO60FPS,
physical display smoothness, control response and owner-visible lowered-
sky acceptance remain unproven. The full optimization goal remains active.

## Further private native video-capture optimization

Report20's2.512ms native capture cost/field motivates inspecting the real
mode3 background drawer. Its scalar8bpp path repeats tile addressing and
four plane-word loads for every pixel. A private8x8 tile-span path performs
those operations once per clipped span, preserving scroll/map-page wraps,
flips,windows,zero-pixel transparency and strict priority comparison.
The original16x16 renderer remains the fallback. No lines/pixels or native
PPU timing are skipped; no persistent tile cache or invalidation policy is
introduced. Canonical PPU source is unchanged.

Tile-span and tile-span-plus8x8 bit-matrix-transpose variants each pass16384
complete PPU-state comparisons against the saved original scalar function.
Both gameplay candidates match all60 native-memory component files,
12 clock/beam records,24 PPU/GSU register records and12 native framebuffers.
These are component/checkpoint comparisons,not complete CPU/APU states.

Dump-free alternating software capacity comparisons use the Research6
pipeline,requested240FPS,VSync0,mask15 and silent real WASAPI. Tile-span
alone reduces native capture0.850 ->0.678ms and0.846 ->0.680ms/field,
roughly20%;total FPS increases0.68% and1.56%. The transpose variant
reduces0.857 ->0.551ms and0.853 ->0.555ms/field,roughly35%;total FPS
increases1.03% and1.08%. Its whole-process CPU time decreases3.8% and
2.6%. All eight performance runs add zero measured gameplay audio errors.
Native dump-enabled validation records audio underruns while writing
state;it is not used as the throughput/audio acceptance benchmark.

The35% figure applies only to native capture,not overall game speed.
Actual VAIO/Ryzen benefit remains unmeasured. These candidates remain
private pending GPU/VSync/integration and continuation checks;the exact
Research6 ZIP and development EXE hashes remain unchanged. Research6
remains the current hardware-test build. The candidate sources,unit tests,
link scripts and comparisons are retained in optimization-work/report20/
ppu-8bpp for the next implementation step.

Further integration checks now pass on the exact private transpose binary
SHA2564190a82db0cd382f0673143c2769b49101a10cbc5439f73c8aed395f39527b01.
The continuation test saves the generic PPU state and Doom access-port
extension after incomplete VRAM/palette writes,restores into a fresh PPU,
finishes the uploads and compares optimized drawing against uninterrupted
scalar output:100 interrupted uploads and22400 rendered lines match.
Direct3D11/VSync/real-WASAPI tests pass with four and two logical CPUs,
each preserving103 native endpoints,roughly60 displayed pictures/s,
zero measured late-window audio errors and valid diagnostic report ZIPs.
These are private-executable tests using extracted Research6 assets,not
tests of an updated public ZIP. The private candidate is qualified for a
future distinct build;actual hardware benefit remains unverified.
Research6 and the development executable remain unchanged.

A separate versioned integration package is now retained privately under
optimization-work/report20/native-capture-candidate:
DoomSNESRecomp-SingleView-Research7-NativeCapture-20261216-Windows-x64.zip.
It combines the qualified PPU optimization with Research6 and new version
metadata. ZIP SHA256168a742f5d663bb3e369971ff02aa92a63db30e442ebe6b5e957c572dd478ce8;
EXE SHA256699c91a9d54fe8800acefa6ed7bd0058d8331f50d7be3a7510093e862619e5bd.
All108 checkpoint component/metadata/framebuffer comparisons match. Exact
package Direct3D11/VSync/WASAPI acceptance passes with four and two logical
CPUs,103 identical native endpoints each,roughly60 displayed pictures/s
and zero measured gameplay audio errors. Intrusive dump validation adds
1 underrun/118 missing samples and remains separate from performance tests.
The43-file private package contains no supplied game data or compiler
artifacts. It is ready for a subsequent comparison;Research6 remains the
current hardware-test recommendation and is not overwritten. Actual target
performance/visible acceptance and the full goal remain unverified.

## Subsequent native execution experiments and current build

An expanded arithmetic fast path passes1040384 complete GSU-state/RAM/
trace comparisons and all108 sampled native checkpoint files,but loses
0.17% and2.92% capacity in alternating comparisons and consumes more total
CPU time. It is rejected and is not included in the recommended build.

The instruction-journal omission was retested on the uncapped240-FPS
pipeline after direct geometry and native capture optimization. Its65536
architectural-state comparisons and108 checkpoint files match. FPS gains
repeat at0.80% and0.79%,and native guest wall work/field falls about3%.
Whole-process CPU time changes are mixed (+4.0% and-3.8%). All measured
performance windows add0 audio errors. The test intentionally omits the
debugger journal,so it is not included in the recommended build. Preserve
trace utility while investigating equivalent cheaper recording instead.

Following the user's explicit request to continue optimizing and retain
Research6 as backup,the qualified Research7 native-capture ZIP was copied
byte-for-byte into dist. Its SHA256 remains
168a742f5d663bb3e369971ff02aa92a63db30e442ebe6b5e957c572dd478ce8.
Research7 is now the next hardware-test recommendation;Research6 remains
the exact frozen backup. dist/CURRENT-PERFORMANCE-TEST.txt records the
choice and launch/report steps. No development executable was replaced.
Actual target hardware and the overall optimization goal remain unverified.


## Packed journal recording trial

The full-journal packing variant passes 131072 complete state, RAM and trace
comparisons, including nonzero trace padding. Controlled fresh-profile capacity
comparisons lose 2.13% and 1.52% FPS in opposite test orders. It is rejected;
Research7 and the frozen Research6 backup retain the original recorder.


## Synchronization frequency probe

A private counter-only executable observed 19470392 synchronization calls
through the complete scripted route. Only 18958 (0.0974%) had the same
master clock and no work. A shortcut for those calls is not justified by
this frequency; no timing shortcut was shipped. Instrumented timings are
not used as performance evidence. The first probe wrote its exit report
after diagnostics had closed stderr; a second run saved counters directly
to a private file. Research6, Research7, the development EXE and the user-kept
r2/r3 archives all still match their protected SHA256 hashes. Research7
remains the next target-hardware test; Research6 is the frozen backup.


## Research7-only idle batching comparison

The full-route synchronization probe showed roughly48% idle calls, which
justified testing the earlier qualified idle batching component on the new
direct-geometry/native-capture pipeline. Each variant received fresh PGO
training on the same route. Four dump-free real-WASAPI capacity runs in
control/candidate/candidate/control order give213.897 to211.505 FPS
(-1.12%) and213.835 to208.752 FPS(-2.38%). Normalized native guest work
falls1.21% and0.60%; total process CPU falls1.93% and0.67%. All measured
windows add zero audio errors. The candidate loses displayed capacity in
both orders and is rejected. Original source and shipped archives remain
unchanged. No additional checkpoint run is necessary for an excluded
variant. Actual target hardware testing of Research7 is still outstanding.
