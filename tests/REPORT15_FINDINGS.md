# Report 15: presentation FPS and interpreter cache hits

Report 15 is the actual r5 diagnostic, executable SHA256
`880364eb82db6a6484cc37bc84f00406bfc4635dae7ece149e7bc92f0a730516`,
on the Ryzen 3 2200G / RX 6600 / four-logical-CPU PC. Direct3D11 confirms
VSync=1 at 60 Hz. Settings are 16:9, 2x, interpolation with 120 requested
FPS, modern controls, vertical look, infighting and crosshair; rotations off.

Late averages are 60.090 console fields/s and 51.238 composed pictures/s.
There are no added audio underflows, missing frames or audible dropped
samples. Gameplay gap p95 is 32.361 ms and p99 36.254 ms, with 9 of 3468
post-1400 gameplay pictures above 50 ms and none above 100 ms. The slowest
full ten-second window (20..30 seconds on timing.csv's clock) averages 41.97
pictures/s, 60.07 fields/s, 10.72 ms composition and 0.83 ms presentation.
Mean private geometry job is 5.911 ms, host raster 1.068 ms. CPU geometry
remains the largest identified rendering cost. These route observations do
not establish a controlled r4-to-r5 percentage speedup.

The recorded native update intervals are mostly six fields (373 captures),
with seven (134), five (52), four (3) and eight (2). Console fields are not
distinct game logic ticks. R5's interpolation correction does not change
that native update cadence or physics.

## Recording and counter defect

`report15.mp4` is an 80.576-second, 1920x1080, 60-FPS recording. Video
Understanding inspected overview frames across the clip and a denser
39.00..39.25-second movement sample. The overlay visibly reads 68 FPS at
8 s, 73 at 24 s, 64 at 40 s and 65 at 72 s, despite the 60-Hz synchronized
host and the lower picture rates in the report. The clip covers the initial
level through its intermission. Sparse video sampling is not a measurement
of exact monitor frame delivery; no audio conclusions were drawn.

Two source defects explain the misleading counter:

1. The desktop host notified the OSD after simulation updates. Catch-up
   fields were counted even when no picture was submitted, while extra
   interpolated pictures did not count.
2. The OSD averaged reciprocal individual frame times. Short catch-up
   intervals disproportionately inflate that arithmetic mean: alternating
   1 ms and 32.333 ms intervals average 60 frames/second in elapsed time,
   but their instantaneous-FPS mean is about 515.

The counter now receives one notification after a valid host picture's
EndDraw call, including its swap wait. Its 64-interval window divides the
number of picture intervals by their total elapsed seconds. It measures
application presentation cadence, including repeated stationary pictures;
it does not claim distinct world changes, monitor scanout or emulation speed.
Failed buffer acquisition is excluded. The preferred API is
`snes_osd_note_present`; the old function name is a compatibility alias.
`timing.csv` appends `presentation_fps` to verify the displayed estimate
against the same elapsed-time records without disturbing existing columns.

## Measured CPU candidate

The instruction-fetch cache-hit path previously shared a large routine with
cache fills, bus synchronization and ROM mapping. The candidate inlines a
small hit check, its original clock charge and byte read, leaving misses in
the general path. No instruction, clock or geometry decision is removed.

Four alternating comparisons, with separately regenerated profiles for each
variant and identical 600-view geometry workloads, give baseline median
2677.5 ms versus 2326.5 ms for the split fetch path (13.1% less elapsed
replay time locally). All have exactly 255,792,400 instructions, private RAM
signature `36e157ad`, and 19/4/21 segments. A second variant forcing clock
helper inlining is only slightly faster (2306 ms median); the smaller fetch
change is selected. This is a private-replay benchmark, not a projected
whole-game or target-PC speedup.

The candidate passes the existing 236,544 full-state opcode-cache cases,
286,720 dispatch cases, replay-history checks, and host-clock tests. The new
FPS regression covers uneven cadence, startup, rolling eviction and a stall.
Final compiler profiles are regenerated from native scripted gameplay,
private geometry replay and replay-history tests. Generate-mode training
causes intentional overhead and audio starvation; those timings are not
release-quality evidence. The distributed binary must use profile mode USE.

## Validated r6 checkpoint and rollback

Two paired local four-logical-CPU, software-renderer, VSync-off, normal-audio
runs used the same ROM, settings and scripted route. R5 composed 77.50 and
77.00 pictures/s; r6 composed 81.28 and 81.29 (about 5.2% higher locally).
Mean composition fell from 5.16 to 4.48 ms (about 13.2%). Both maintained
approximately 60 native fields/s and added zero measured audio errors.
This capacity test is not a physical-monitor or target-Ryzen speedup claim.

All 60 native state files from the r6 scripted run match r4 byte-for-byte.
The 300-view sweep preserves 109,417,046 instructions, RAM signature
`c474381e126b314f` and maximum 258 segments. The 120-view / 40-visible-sprite
projectile test and six relevant unit/state tests pass. The FPS recorded
in the software test agrees with independently recomputed 64-interval
presentation rates within 0.006 FPS (median error below 0.001).

The exact packaged ZIP was extracted and played with actual Direct3D11
VSync=1, 2x resolution, FPS overlay enabled and four logical CPUs. Its late
window composes 56.12 pictures/s, advances about 60 native fields/s, and adds
zero audio underflows, missing frames or audible dropped samples. All 103
common native camera endpoints match control. Automatic five-file report
ZIP integrity passes; the recorded counter agrees with elapsed presentation
rates within 0.003 FPS. Background research remains compiled out.

Stable distribution:
`dist/DoomSNESRecomp-Ryzen2200G-Diagnostic-r6-20261213-Windows-x64.zip`
(43 files, 6,118,538 bytes). ZIP SHA256
`9508e418c4c1a5cac5944a4fb658be9861081f8bd0df78f02e3ebeffd91b4de8`;
EXE SHA256 `e01bb6fe5dbb1b793a5b7565507c54f25af39a6a07ccc63f29ba840ea86d6816`.
Version `0.04-performance-2200g-r6-20261213`, profile mode USE.

Before experimental changes, its runtime was copied to
`build-rollback-r6-20261213-before-single-view`. The private source/profile
snapshot contains 1061 files, ZIP SHA256
`525ec13a0d5addc6b15f57d442b340e871698dd4851d3e319cc9cbf92712e10c`.
The existing main executable and r2-r5 ZIP hashes remain unchanged.
`optimization-work/report15/ROLLBACK_AUDIT.json` records the boundary.

The user's subsequent single-view experiment is separate; its scope and
acceptance gates are in `SINGLE_VIEW_EXPERIMENT.md`. R6 target testing and
the experimental renderer are still incomplete parts of the active goal.
