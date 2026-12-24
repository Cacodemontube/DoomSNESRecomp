# Report18: VAIO low-end benchmark

Research3 executable SHA256:
997b24e7d20a11c2ac0615fa81a147cf1c8221ad423c3dccfbaa73c0bb476de6

The owner explicitly supplied this VAIO as a secondary low-end benchmark,
not as a replacement for the Ryzen target. Windows 7 build 7600, Core i3
M370 at 2.40 GHz, four logical processors, Mobility Radeon HD 5470,
7.86 GiB physical memory. Auto selected legacy Direct3D, VSync on,
59 Hz reported refresh. Widescreen 16:9, 2x, interpolation requested 120.

## Observed limits

Late window is entirely non-menu gameplay according to cadence.csv:
5304 presentations, 59.686 native fields/s and 17.846 pictures/s.
Native guest work is 10.086 ms/field and capture is 2.603 ms/field.
Together these stages use approximately 12.689 ms per native field,
leaving about 3.95 ms of a 16.639 ms native period before composition.
Composition averages 9.117 ms/picture and API presentation 1.073 ms.
This is a CPU critical-path problem; short presentation API duration does
not itself prove the GPU is idle. No memory-pressure evidence is supplied.

Pictures sometimes span several native fields. guest_ms in timing.csv is
accumulated between pictures, whereas guest_periods is the latest native
update's periods. Do not divide per-row guest_ms by guest_periods and call
that a per-field CPU cost. Use full interval field/time normalization.

96 presentations have negative budget credit. Most do not: estimated
picture cost median 13.095 ms versus native deadline slack median 5.411 ms.
Admission constraints as well as total work limit picture delivery. Simply
removing these limits risks audio/simulation starvation; 24 underflows and
2621 missing samples already occurred with safeguards enabled.

All single-view fallback counts remain zero: this is not regression to
three-camera work or an unsupported-scene fallback. GSU geometry remains
4.285 ms/job and host raster 3.432 ms/call, useful priorities for profiling.
These cumulative job measurements may overlap: do not sum them into
normalized native costs a second time.

## Consequences

The low-end benchmark strengthens the case for reducing native CPU/capture
work as well as geometry replay. A GPU-renderer switch alone does not
address the measured dominant work. It does not show Research3 is slower
than Research2: no same-machine Research2 control was provided. It also
does not establish a lower-end 60-FPS guarantee.

Keep the original Ryzen acceptance requirement. Any future optimization
must preserve native endpoints, audio, complete scene visibility, sky
occlusion and the existing interpolation fixes. Compare normal settings
with 1x and/or 4:3 as separate quality profiles if the owner chooses to run
additional VAIO tests; do not silently substitute reduced quality for the
requested high-resolution optimization.

No new runtime code or distribution is changed based on report18 alone.
The extracted gameplay statistics are in
optimization-work/report18/analysis.json.

## Follow-up local phase measurement

The frozen Research3 executable was run on the development PC with the
standard scripted gameplay route, four logical processors, software mode,
VSync off and normal emulated audio (dummy output). With phase measurement
enabled, 1983 guest fields cost 8180.119 ms; guest SPC/DSP synchronization
cost 621.150 ms across 4424988 calls (about 7.6% of that guest-stage time).
Boundary synchronization was 88.036 ms and overlaps the SPC counter.
These are local measurements, not inferred VAIO timings; synchronization
profiling adds overhead and excludes callback-owned APU work. There were
no added late-window audio errors. This points away from stripping audio
work as the first optimization and toward native CPU/GSU and PPU capture.

An initial baseline accidentally disabled the phase flag through the older
harness; its zero phase counters are not evidence of zero audio cost. The
corrected phase harness lives in optimization-work/report18.

## Palette conversion candidate

DoomRendererObserveLine previously repeated channel colour math for all 256
colours on every visible scanline. A candidate computes each of the 32
possible channel inputs once per channel and then assembles the palette.
It rebuilds for every scanline, preserving HDMA palette/brightness changes;
there is no cross-line cache or stale-colour invalidation policy.

The state test compares 16,777,216 palette results against the original
scalar equation across all brightness levels, all fixed-channel values,
colour clipping/prevention modes, addition/subtraction, half-colour and
subscreen settings. Colour-window membership and CGRAM vary during the
test. Existing sky, projectile and interpolation tests also pass. All 60
native-state files match the established control using the private lookup
binary. Source and test backups precede this change under
optimization-work/report18/palette-baseline.

The isolated six-trial alternating benchmark averages 71.167 ms scalar vs
65.333 ms lookup per 200000 palettes. This is a narrow roughly 8% reduction,
with substantial individual-trial variation; it is not an FPS prediction.
Private before/after binaries reuse the same existing Research3 objects
except the recompiled renderer. They are intentionally not public builds.
The public Research3 executable/archive remain hash-identical.

The no-dump gameplay comparison does not establish an overall gain:
lookup 99.73 pictures/s versus scalar 100.89 / 102.01. Guest work varies
and audio pacing affects the route; see palette-gameplay-comparison.json
for capture normalization. Retain the change as a private candidate only.
Do not advertise or distribute it as a proven FPS improvement.

## Native interpreter history candidate and Research4

Every interpreter call cleared a 64-entry architectural-state history, and
every instruction searched all slots, including unused entries. Track an
initialized-slot bitmask instead. Keep ascending slot order and identical
state comparisons. Explicit slot initialization handles holes left by
existing fast-path continues; a step-count prefix would be incorrect.

Private no-dump alternating capacity comparisons (same renderer/object
set, four logical processors, software, VSync off):
- Reference 99.769 vs initialized-mask 104.465 pictures/s.
- Reverse order: initialized-mask 108.357 vs reference 97.112 pictures/s.
All four runs add zero late-window audio errors. Native mask candidate
matches all 60 established native-state files. These are local results,
not measured Ryzen or VAIO improvements, and frame-time averages vary.

A PC-bucket extension preserves all 60 native states and speeds synthetic
long-loop tests, but fails to improve the clean gameplay comparison.
Exclude it. Likewise exclude the palette experiment. Working renderer
source is restored to the Research3 bytes; private experiments are retained.

Bridge tests: 188/190 checks pass, including new auto-quiescent 1- and
61-instruction loops after ring wrap. Two journal-discovery assertions also
fail in the unchanged baseline (184/186); do not report the full suite as
green. Wait, device-read, write-progress and stack behavior checks pass.

Research4 recompiles the initialized-mask interpreter and version metadata,
reusing the Research3 object set. This isolates it from unrelated pending
host changes in the dirty workspace. Its SOURCE_REVISIONS inherits the
actual Research3 manifest and records the changed interpreter hash. The
private build script and link response file document this procedure.
Public Research3 and the main development executable remain untouched.
The Research4 package checks are recorded alongside the package manifest
under optimization-work/report18.

Local Direct3D9 packaged testing could not create a device:
GetDeviceCaps NOTAVAILABLE. This is a local backend limitation, not a
VAIO test result. Research4 inherits Research3 renderer objects unchanged,
so no graphics-API compatibility change is introduced. Direct3D11 package
testing is available locally; actual VAIO retesting is still needed.

The exploratory PC trace was stopped because its existing diagnostic mode
also logs pre/post details for short interpreter steps, producing excessive
output. Its aborted run is not a performance result. Its raw evidence is
retained; no additional tracing run uses that logging mode.

Follow-up correction: the journal failures above are environmental, not
known runtime failures. Explicit capture initialization and a writable
SNESRECOMP_TIER2_MANIFEST path produce191/191 passing bridge checks.
Research4 binary remains unchanged. Report19 confirms it runs on the
actual VAIO's legacy Direct3D path; see REPORT19_FINDINGS.md.
