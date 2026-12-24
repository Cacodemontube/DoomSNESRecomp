# Report28: VAIO, r22

Report28's executable SHA256 matches the distributed r22 test build:
`26e735c1d137ddae866cce1d11d8729a7404c028c6f67b56e70f587da8d81243`.
It ran on Windows build7600, i3 M370 / Radeon HD5470, with the same reported
VSync, 120FPS request, interpolation, 16:9 and 2x resolution settings as
reports26/27. Enemy rotations remain disabled; infighting and crosshair enabled.

Late-window report summaries show 57.371 composed pictures/s versus55.934
in report27 and56.404 in report26. Mean composition drops5.013->4.430ms
versus report27 (11.6%). Native updates remain60.101/s and native work is
7.662ms/field. All14702 Direct3D API calls return S_OK; no busy/occluded/
failed returns. The measured late window adds no audio underruns, missing
frames or audible dropped samples. One cumulative startup underrun remains.

Menu-filtered gameplay, native fields>=1400:

| Level | Report26 pictures/s | Report27 pictures/s | Report28 pictures/s |
|---|---:|---:|---:|
| E1M1 | 58.65 | 58.45 | 58.73 |
| E1M2 | 55.40 | 55.24 | 57.13 |
| E1M3 | 56.17 | 55.38 | 57.00 |

Report28's time-weighted rate across all three levels is57.3708 pictures/s.
The arithmetic mean of the three level means is57.6205; use the former
when describing the complete measured playthrough.

Reweighting61 common scene/512-unit XY/45-degree yaw cells, with at least40
pictures per report/cell, gives56.45 pictures/s in report27 and57.82 in
report28. Composition is4.894->4.277ms (12.6% lower). This reduces route-mix
bias but does not match exact camera poses, monsters, lighting, temperature
or background scheduling. These free-play reports support an improvement;
they do not establish its exact causal size or physical monitor scanout.

Residual stalls remain:13 non-menu same-scene gameplay gaps over50ms,
versus8 in report27. The largest sampled report28 gameplay gaps are100ms
in E1M2 and93ms in E1M3, each spanning six native updates. Their guest work
totals80ms and74ms respectively. This identifies catch-up bursts, not a
proven root cause such as thermal throttling or a driver fault. Gameplay
gap p99 improves in all three levels, but sustained60 is not achieved.

Read-only development-machine R22 probes further localize composition:
world rasterization is476.5ms/699 sampled pictures, weapon drawing6.1ms.
A separate raster observer measures698 calls,74 cache hits,358.7ms in
raster/worker wait,29.9ms seeding history and25.6ms publishing the cache.
These are development-machine wall-time subsets, not VAIO timings; worker
execution can overlap. Both observers rebuild the unmodified selected
object with identical text/data before instrumentation. The raster probe
retains127 matching native-camera checkpoints and zero measured audio deltas.

Next experiment: skip native frame enlargement only where the completed
high-resolution world draw proves it overwrites every pixel. Preserve masked
rows, viewport margins, native fallback, transitions, sky/hall-of-mirrors
history and all geometry/visibility calculations. Require pixel/state and
image comparison before considering a release. R22 remains the public build.

Follow-up: both covered-copy candidates pass native108 and 336 image checks.
The inline-2x-edge revision reduces measured compositor cycles 2.80% in the
prespecified six-run C/G/R/R/G/C development comparison, but gameplay process
CPU rises0.60% and main CPU rises1.31%; total-work benefit remains unproven.
The generic revision also fails to show a consistent gain across comparisons.
Both remain private, with R22 retained. Evidence and limits are recorded in
`covered-native-row2x/ASSESSMENT.md` and
`covered-native-row2x-comparison-e1m3/result.json`.

Raw evidence is preserved. Analysis lives in
`optimization-work/research8/report28-analysis`; observer results are in
`compose-cost-detail-r22-20261219` and `world-raster-cost-r22-20261219`.
