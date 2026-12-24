# Reports 10 and 11: remaining pacing and input-delay investigation

Investigated 2026-11-21. Both reports identify the previous Windows diagnostic
executable, SHA256 `5a2b79474e817d86367f620bca185a53ec37f4b09fb0ef3f87e5b38a419d8da4`,
running on a Ryzen 5 1600, GTX 1660 and 16 GiB RAM.

Both use 16:9, 2x resolution, requested 120 FPS interpolation, modern controls,
vertical look, infighting and crosshair. Rotations are inactive. Requested VSync
differs, but the renderer log confirms effective VSync is zero in both runs.
The reports are different play sessions, not controlled A/B routes.

| Late-window metric | Report 8 | Report 10 | Report 11 |
| --- | ---: | ---: | ---: |
| Console fields/s | 58.49 | 60.09 | 60.15 |
| Composed/presented pictures/s | 18.45 | 33.19 | 39.07 |
| Mean composition, ms/picture | 19.40 | 11.37 | 8.72 |
| Mean driver presentation, ms/picture | 1.59 | 0.85 | 0.73 |
| Cadence gap p95, ms | 122.86 | 71.00 | 70.43 |
| Cadence gap p99, ms | 151.60 | 109.19 | 93.97 |

Cadence percentiles use fields >=1400 with native-menu flag clear; timing
summaries use the report's late window. Pauses/stationary scenes may remain.
Composed-picture timing does not measure monitor delivery or physical input
response. Raw calculations are in
`build-evidence/report1011-performance-20261121/report-analysis.json`.

The previous improvements helped, but uneven delivery remains. Mean private
camera geometry replay is approximately 11 ms/job, while redundant native DRAW
is already almost absent (0.02-0.03 ms/job). Native service is approximately
8 ms/console field, plus 1.2 ms/field raster capture. Geometry remains the
largest enhanced-view cost; GPU upload/presentation is much cheaper on average.
All three late-window audio error deltas are zero in the returned reports.
Report 11 contains one earlier startup underflow, not a continuing late-window
audio failure.

Console fields are not gameplay update ticks. The retained non-menu cadence
windows contain about 9.74 and 8.76 renderer snapshots/s respectively. This
helps explain why a high interpolated picture rate cannot alone establish
responsive controls. These are capture rates, not direct measurements of when
the game acted on a button. The existing reports contain no physical input
latency measurement, so the friend's control delay is not proven resolved.

## Candidate changes

The desktop scheduler now accounts for actual native and picture service time.
Each simulated period funds a bounded render-time budget after native work and
a small scheduling reserve. Completed fresh pictures can use that budget
without waiting for the old presentation-debt starvation threshold. Actual
picture cost, including unexpected cache misses, is charged in full. Cheap
cache hits do not immediately erase the estimate for a subsequent fresh view.
Audio-consumer backpressure waits are measured separately so they are not
mistaken for CPU service. A bounded emergency feedback path remains available
under genuine overload. Native periods, audio generation and requested FPS are
unchanged. No geometry, visibility, physics or control-mapping code was edited
for this fix.

The diagnostic also records timestamped keyboard/mouse/gamepad event queue
delay and batch-average event-to-composition time. A read-only host observer
runs before controller event consumption. It does not consume or modify events
and does not record key/button identities or motion values. These timings
include menus/pauses and are proxies, not proof of gameplay response or display
latency. Scripted controller-bit tests bypass SDL events and appropriately
report zero measured physical events.

An instruction-dispatch experiment was rejected after it failed to improve the
gameplay measurement. An automatic FPS-cap approach was also rejected because
it reduced throughput too much. Neither is included in the candidate. The GSU
core's source text matches the pre-task backup.

## Validation and limits

Manual assertion-enabled host-clock tests pass, including native 60Hz throughput
under mixed CPU service loads, bounded picture gaps, cache misses and invalid
timing samples. Existing replay-history, pixel-flush and renderer-state checks
pass. A standalone diagnostic timing test passes keyboard/gamepad filtering,
valid/absent/future timestamps and picture batching.

On a local software/dummy-audio scripted test with 4 ms of deliberately injected
native CPU work, one fixed-rate comparison measured 47.21 pictures/s and a
154.03 ms p99 gap; the candidate measured 52.88 pictures/s and 61.03 ms. Both
stayed near 60 console fields/s; the candidate had no added audio errors.
However, a repeated fixed-rate run measured 48.97 pictures/s with a 49.48 ms
p99 gap and no added audio errors. This variation prevents claiming a reliable
tail-latency improvement from the first pair alone.

The extracted package's ordinary settings test measured 63.08 pictures/s
with budgeting disabled and 64.67 pictures/s with it enabled, both near 60
console fields/s with zero added audio error deltas. Their p99 gaps were 29.55
and 40.67 ms respectively. These are local composed-picture measurements,
not the friend's hardware or real monitor/controller testing. The candidate
needs the friend's next report; it is not a confirmed solution for his PC.
The ordinary repeated run reused cartridge SRAM and is not a clean-start A/B
comparison. The final correctly versioned ZIP was extracted into another fresh
directory: 62.77 pictures/s, 59.78 console fields/s, p99 gap 38.66 ms, zero added
audio errors. All 12 native snapshots from that run match the fresh-directory
fixed-rate run exactly. Reusing a directory loads `saves/save.srm` even with
automatic save states disabled; such runs must be compared with the same seed.

All 12 native SRAM snapshots in the matched current-source load-test comparison
are byte-identical, spanning boot/menu transitions, idle, firing, walking,
turning, pause and resume. An earlier comparison to the October executable
used different pre-existing source changes and is not used to claim state
parity. Current renderer source predates this task and was left intact.

The Windows x64 diagnostic is built separately, with the multiplayer experiment
compiled out and the console disabled. Packaging scans every filename/file,
including the executable, for excluded references in ASCII and UTF-16LE.
Only the runtime executable and audited clean support assets are included;
no ROM/WAD/imported sprite cache/save/logs or selected ROM path are distributed.
The previous diagnostic ZIP and main development executable are preserved.
Package hashes, exact-package smoke results and archived experiments are under
`build-evidence/report1011-performance-20261121/`.

Final archive: `dist/DoomSNESRecomp-Diagnostic-20261121-Windows-x64.zip`.
Version `0.04-performance-diagnostic-20261121`; 42 files, 6,097,756 bytes.
ZIP SHA256 `592aa32cebafcd129e2fc1d864836de77bcef3069189f7dcffa855270ce56925`.
EXE SHA256 `563a8d9cb7cff91cc083a7ba6d068399596e6020895bf793f03d6cb780eb43cc`.
Exact extracted ZIP passes scripted gameplay and automatic five-file report
archive integrity/content checks. A preliminary incorrectly versioned package
was moved out of `dist` into rejected evidence before this final archive was
created. The packager now verifies the executable's version before packaging.
