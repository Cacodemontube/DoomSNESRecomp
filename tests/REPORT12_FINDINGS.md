# Report 12 optimization and validation

Report hardware: Ryzen 3 2200G, four logical processors, RX 6600, 16 GiB RAM,
60 Hz display, Windows build 26100. The executable is the November 21 diagnostic
(`563a8d9c...43cc`). Settings: 16:9, 2x resolution, requested 120 FPS,
interpolation, modern controls/vertical look and infighting; rotations and
crosshair inactive. Effective Direct3D11 VSync is zero.

## Where the remaining stalls occur

The report's late-window averages are 60.107 console fields/s and 38.250
composed pictures/s. The non-menu cadence window has p95/p99 picture gaps of
66.455/85.218 ms. The average hides slower sections: approximately 80–100 seconds
into the capture runs at 20–24 pictures/s, despite the console remaining near
60 fields/s. The largest late-window gap is 117.953 ms at field 5237, around
87.16 seconds. That presentation contains 62.35 ms of accumulated guest work,
34.44 ms of composition, and only 0.51 ms of driver presentation.

Native CPU service averages 7.09 ms/console field, plus 1.11 ms raster capture.
Private geometry replay averages 11.03 ms/camera job; cameras may overlap.
Host raster averages 1.15 ms/call, driver presentation 0.59 ms/picture. The
largest sustained cost is CPU geometry processing, not GPU presentation.
Late-window audio underflow/missing/dropped deltas are all zero. Three earlier
startup underflows are recorded; no continuing late-session audio failure is
shown. Renderer failures are zero.

Input-event queue delay averages 10.19 ms; event-batch-to-composition averages
41.77 ms and peaks at 130.24 ms. These include menus/pauses and are not direct
measurements of gameplay response or monitor delivery. Timing data identifies
when the slow sections occur, but report 12 lacks scene/camera locations and
does not identify the exact room or actions. Those are not inferred from FPS.

Raw temporal analysis: `build-evidence/report12-performance-20261210/report-analysis.json`.

## Implemented optimization

The GSU instruction-cache fill can copy the immutable, contiguous remainder of
a ROM line in one operation after completing pending transfers byte by byte.
It retains the original bytewise path for RAM code, unusual mirrors and the
reference mode. The same clock charge and pending-transfer ordering are
preserved. 236,544 bank/wrap/speed/cache/transfer cases match the original full
GSU state and RAM. The isolated cache-miss operation is about three times faster,
but it was not enough by itself to establish an overall gameplay FPS gain.

The larger improvement comes from profile-guided compilation of the GSU core.
GCC was trained on scripted native gameplay and 600 complete views from a
captured scene, then rebuilt in profile-use mode. The final executable contains
no compiler-training instrumentation. Ordinary project builds default to
`DOOM_GSU_PROFILE_MODE=OFF`; this isolated diagnostic uses `USE` with the saved
profiles. GCC's [instrumentation documentation](https://gcc.gnu.org/onlinedocs/gcc/Instrumentation-Options.html)
describes the generate/use workflow and atomic profile updates used for the
multithreaded training build.

Fixed-scene result: 600 complete geometry views decreased from 3178 ms to
2200 ms, approximately 31% less replay service time. Both execute 255,792,400
GSU instructions, produce private RAM hash `36e157ad`, and capture 19/4/21
center/left/right segments. No visibility, BSP coverage, side-camera geometry,
physics, native periods or audio generation was simplified.

A family-dispatch interpreter experiment was rejected: the same fixed scene
was slower (3667 ms versus 3120 ms). Its source was removed from the shipping
core; the original instruction bodies match the pre-task backup. A 60 FPS
request was also tested and not adopted: it measured 56.84 pictures/s and
36.65 ms p99 gaps, worse than the 120-request test on the local constrained
machine. The existing 120 FPS request and visual settings remain intact.

## Gameplay validation

All runs below use fresh cartridge SRAM, the same ROM/route/settings, four
constrained logical CPUs, software video and dummy audio. These are local
measurements on the development machine, not measurements on the tester's CPU
or monitor. The measured field range is 1400–1900, including firing, walking,
turning and a stationary interval. Do not extrapolate an exact target-PC FPS.

| Build | Pictures/s | Console fields/s | p99 gap, ms | Added audio underflows |
| --- | ---: | ---: | ---: | ---: |
| Cache-only A | 63.49 | 59.89 | 33.68 | 0 |
| Cache-only B | 55.37 | 59.79 | 59.64 | 0 |
| Profile-use A | 72.82 | 60.09 | 26.57 | 0 |
| Profile-use B | 74.02 | 59.79 | 30.75 | 0 |
| Final extracted package | 74.43 | 59.74 | 31.36 | 0 |

The reference/optimized cache-only ABBA tests compared 216 native buffers
across twelve scripted checkpoints: SRAM, WRAM, VRAM, CGRAM, OAM and native
framebuffer data all match. All 72 corresponding buffers from the final
extracted profile-use package also match the reference. This verifies the
scripted native state, not per-frame equality at different interpolation times.

The repaired replay harness now initializes every job's required inputs and
uses the renderer's current camera API. Native floor lighting checks 19,194
pixels with zero differences; scene sky and the 414,720-pixel SKY1/SKY2 native
sky-loop oracle also have zero differences. Serial and parallel views match
byte for byte. Existing replay-history, pixel-flush, opcode-cache and renderer
state tests pass. A replay test linked against the actual shipping profiled GSU
object also passes.

## Diagnostic and artifact

The new cadence CSV appends native scene identity, presented camera coordinates
and per-view segment counts. This lets a subsequent report locate a slow area,
without recording raw keyboard/button/mouse-motion values. Scene identity is
an internal level identity, not a user-facing map number. These are read-only
statistics; geometry algorithms were not changed to add them.

Final ZIP:
`dist/DoomSNESRecomp-Ryzen2200G-Diagnostic-20261210-Windows-x64.zip`.
Version `0.04-performance-2200g-20261210`; 43 files, 6,113,802 bytes.
ZIP SHA256 `be60d22d5d2a9c6c2ada564e8469206af103d3b1c2861e24efd3444304afffd7`.
EXE SHA256 `36e701c6cb25935d7ebff3a686f40f7a353180271a27d1c0b4024089ce983c05`.

The x64 GUI package has no console window. The multiplayer experiment is
compiled out; every packaged filename and file, including the executable,
passes ASCII/UTF-16 excluded-reference scanning. There is one runtime executable,
clean ROM selection, and no ROM/WAD/imported sprite cache/save/log/training-profile
files. Automatic five-file report ZIP integrity and contents are verified from
the extracted archive. New scene-location fields contain valid moving-view
data. The compiler's two training files are unchanged after final execution,
confirming the shipped build does not collect compiler-training profiles.

The main development executable remains `54bb9cb1...06be`, unchanged. The
November 21 diagnostic ZIP remains `592aa32c...6925`, unchanged, for rollback.
Source/compiler/profile hashes are recorded in the package's source manifest
and build information. Evidence and the completion audit are under
`build-evidence/report12-performance-20261210/`.

The build is ready for target-PC testing. Whether the remaining lag is resolved
on the Ryzen 2200G itself is still unverified until the tester returns a new
report. Local four-logical-CPU tests do not establish that result.
