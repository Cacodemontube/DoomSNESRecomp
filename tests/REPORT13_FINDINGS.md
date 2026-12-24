# Report 13 review

Report 13 is the actual r3 diagnostic on the Ryzen 3 2200G / RX 6600 PC.
Executable SHA256 is
`12f322fea3e27a92a083def6e9f6f5e2b6fe8c4a778afcb62777856aee414b96`,
matching the retained r3 ZIP. Four logical processors, about 16 GiB RAM,
Windows 26100 and a 60 Hz display. Direct3D11 confirms actual VSync=1.
Settings are 16:9, 2x resolution, interpolation with 120 requested FPS,
modern controls, vertical look, infighting and crosshair; rotations are off.
The requested 120 is capped to monitor refresh under VSync.

The tester described it as slightly better, with an uneven but acceptable
frame rate. The evidence supports improvement, with remaining CPU rendering
work. This is not a completed optimization goal or proof of a locked 60 FPS.

## Observed comparison

| Metric | Report 12 | Report 13 |
| --- | ---: | ---: |
| Late-window console fields/s | 60.107 | 60.100 |
| Late-window composed pictures/s | 38.250 | 39.778 |
| Gameplay composition gap p95, ms | 66.455 | 47.032 |
| Gameplay composition gap p99, ms | 85.218 | 52.638 |
| Gameplay gaps over 50 ms | 672 / 5397 | 460 / 18401 |
| Gameplay gaps over 100 ms | 12 | 0 |
| Mean event-batch-to-composition time, ms | 41.77 | 33.73 |
| Mean private GSU geometry job, ms | 11.034 | 8.167 |

Gameplay gap analysis excludes menu samples and fields below 1400; report 13
also excludes the zero scene identifier. Full raw analysis is in
`report13/analysis.json`. The two sessions differ in duration, route, actual
VSync and crosshair setting, so these are observations, not a controlled
percentage speedup benchmark. Report 13 covers about 486 seconds of emulation,
versus about 167 seconds in report 12's retained timing data.

The console field rate measures emulation progress, not distinct native game
logic ticks or distinct world pictures. Composition timings do not measure
physical monitor delivery. Event timing includes menus and pauses and is not
a direct end-to-end control response measurement.

## What is working on the target PC

- Native console progress remains approximately 60.1 fields/s, including the
  slowest sustained rendering windows. Renderer failures remain zero.
- One audio underflow occurs at field 638, early in the run; no new
  underflows, missing frames or audible dropped samples appear in the late
  window. This does not support continuing audio starvation during gameplay.
- Actual driver VSync is enabled; interpolation no longer silently disables it.
- Timed guest service is 5.981 ms/field plus 1.068 ms raster capture in
  the late window. The previous report measured 7.093 plus 1.109 ms. Guest
  timing can include audio backpressure, so it is not pure CPU service.

## Remaining bottleneck and useful reproduction locations

The slowest ten-second window, at 310-320 seconds on timing.csv's clock,
averages 24.48 pictures/s while console progress remains 60.10 fields/s.
Composition costs 18.78 ms/picture there, compared with only 0.56 ms in driver
presentation. Other slow windows are approximately 26.34 pictures/s at
360-370 seconds and 27.18 at 130-140 seconds. Private geometry replay is
still the largest identified rendering phase; host raster averages 1.377 ms.

Report 13 now identifies scenes and camera locations. Its largest post-1400
non-menu gap is 82.848 ms at cadence time 263.442 seconds, field 15832,
BSP identity `00520000`, camera (-1493,-3227,106), angle 16448. It records
42/30/29 center/left/right wall segments. Another slow location is field
8477, identity `00500000`, camera (1782,1071,138), angle 39360, 63/45/41
segments. These are native BSP identifiers, not verified human level names.

Sequential alignment of all 19,561 timing records with cadence records
(offset 116) verifies matching field IDs. In that exact pairing, mean
composition increases from 7.43 ms for fewer than 25 total captured wall
segments to 20.86 ms for at least 150 segments. This association supports
targeting complex-scene geometry service; it is not proof that segment count
alone explains the full instruction workload.

Next optimization work should reduce private BSP/BUILD interpreter service
and validate complete geometry at these complex locations. Dropping side
cameras, weakening visibility/edge recovery, changing native physics, or
disabling requested enhancements would not satisfy the existing constraints.
Report 13 contains scene coordinates but no native replay snapshot, so exact
private replay reproduction requires reconstructing the appropriate native
level state or obtaining a capture; it cannot be inferred from image hashes.

The initial review changed analysis/documentation only. Subsequent interpreter
optimization is tracked in `REPORT13_OPTIMIZATION.md`. The r2 and r3
distribution ZIPs, development executable and geometry rendering source are
preserved throughout that work.
