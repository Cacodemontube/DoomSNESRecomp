# Reports 16 and 17: renderer choice and Research2

## Actual target evidence

Both reports come from the Ryzen 3 2200G / four logical processors / RX 6600 /
60 Hz Windows setup. Both use actual Direct3D11 VSync, 16:9, 2x resolution,
interpolation requested at 120, modern controls/vertical look, infighting and
crosshair. Rotations are disabled in these particular reports. Executable
hashes identify report16 as the preserved r6 build and report17 as Research1.

| Late-window measurement | r6 / report16 | Research1 / report17 |
| --- | ---: | ---: |
| Presented pictures/s | 53.904 | 55.709 |
| Native console fields/s | 60.100 | 60.111 |
| Composition per picture | 7.149 ms | 6.027 ms |
| Native work per picture | 6.119 ms | 6.140 ms |
| Gameplay composition gaps >50 ms | 3 | 0 |
| Gameplay gap p95 | 30.272 ms | 29.821 ms |
| Mean input-batch event-to-composition | 24.840 ms | 24.312 ms |
| Added audio errors | 0 | 0 |

Research1 is the better base, but its approximately 3.35% higher aggregate
picture rate is not a controlled benchmark: routes, monster states, session
lengths and available memory differ. Forty-five sufficiently sampled camera
region/angle buckets shared by both runs also favor Research1, by about 7.7%
in mean composition time. Those buckets still do not control world state.
Report17's slowest complete ten-second timing window reaches only 50.30
pictures/s, so it does not establish a sustained 60 FPS result.

The videos were inspected with Video Understanding, including sparse samples
across both clips and a dense 60 Hz window at report17.mp4 16.0–16.2 seconds.
That window shows repeated pictures while moving/firing, with the corrected
counter around 42–43 FPS. The counter is no longer simply counting native
updates. Later sampled report17 scenes reach 60; sampled report16 scenes range
around 49–60. No audio perception was claimed; audio conclusions above come
from the reports. Analysis files are under `optimization-work/report17`.

## Sky visibility repair

`issue.png` shows distant sprite fragments over a lowered sky ceiling. Both
renderers share the host plane/sprite compositor. Sky colors were drawn with
infinite sprite depth, allowing distant actors/items to overwrite them.

Sky planes now retain finite geometric ceiling depth for sprite occlusion.
The nearest clip is preserved when a farther sky plane or wall is processed.
Sky texture sampling and world portal drawing remain unchanged. The regression
test covers foreground visibility, distant-object rejection, overlapping sky
ceilings, cached/uncached planes, two resolutions and vertical-look offsets.
It also verifies that supplying depth does not change sky colors.

## Research2 optimization

Research1 eliminated the two side cameras but still executed three native
strip traces inside its remaining camera job. The host already rasterizes
the complete recovered world and constructs sprites from live object lists.
Research2 retains the native BSP/visible-list build, then uses a guarded
native STOP before strip tracing, omits the other two strip builds, and keeps
all three native miscellaneous message/face tasks. Actual simulation is not
shortened or modified. Unsupported scenes retain the complete reference path.

The early STOP byte signature is checked. `DOOM_THREE_VIEW_REFERENCE=1`
retains the original complete renderer; `DOOM_SINGLE_VIEW_REDUCED_BUILD=0`
retains Research1-style strip work in the new executable. The default private
build mode is 2. This applies only to the existing isolated single-view
experiment; the ordinary build option remains off by default.

Five-map native-draw comparisons cover 2,460 successful poses and
1,283,765,760 world pixels with no differences, no missing reference sprites,
and matching traced sprite lighting/center raster. Forty synthetic E1M8
reference poses still hit the old replay instruction limit and are explicitly
excluded, not counted as passes. Changing-sector and imported-rotation tests
also pass. A positive pickup-message fixture verifies identical message pixels
across all three strips. Clock, OSD, opcode-cache, dispatch, replay-history,
renderer-state and projectile checks pass.

All 60 native state files from Research2 match the earlier native control byte
for byte. The forced-fallback run also matches all 60 files, records zero
accepted single-view passes and 498 fallback attempts. The original r6, r1,
main development executable and rollback artifacts are retained.

## Local performance and distribution

Four paired fixed-route runs in alternating order, normal emulated audio,
software/dummy video, VSync off and four logical CPUs on the local i7-10700:

| Mean | Research1 control | Research2 |
| --- | ---: | ---: |
| Pictures/s | 90.417 | 99.298 |
| Composition/picture | 2.747 ms | 1.654 ms |
| Added audio errors | 0 | 0 |

That is about 40% less composition time and 9.8% more pictures. It is not a
Ryzen result or monitor-delivery measurement. Exact ZIP testing with actual
Direct3D11 VSync and four logical CPUs records 59.022 pictures/s in the late
window, zero added audio errors and 103 unchanged native camera endpoints.
The automatically generated five-file report ZIP passes integrity checks;
recorded FPS agrees with independently recomputed cadence within 0.002 FPS.
These local results do not prove locked 60 on the reporter's hardware.

A separate exact-ZIP stress run restricted to two logical CPUs reaches 57.081
pictures/s, preserves the same 103 native endpoints, and adds zero audio
errors. An exploratory run with the existing fixed-presentation-rate override
reaches 58.743, with somewhat different native service time. That single
comparison does not establish a safe general pacing improvement, so no clock
or adaptive-budget policy was changed. The new build retains the earlier
VSync, interpolation-clock and audio protection behavior.

Shareable Windows x64 diagnostic:
`dist/DoomSNESRecomp-SingleView-Research2-20261215-Windows-x64.zip`
Version `0.04-single-view-research2-20261215`, 43 files, 6,445,773 bytes.
ZIP SHA256 `1a1b4c17bf52b6447e69d17c76ff5faa8d06735bafe1b4867ce3a6381036de03`;
EXE SHA256 `55b8aeb1f122ddf83238101b952e7d8b5a869dbf821d7c15917f97e2a74ae52e`.
Profile mode USE with independently trained Research2 data; GUI executable,
no console, no supplied ROM/WAD/private assets. Extract into a fresh folder,
select the user's own US ROM, play, and close normally for the report ZIP.

The next target report must identify this exact executable. Revisit sustained
delivery and input feedback before declaring the optimization goal achieved.
