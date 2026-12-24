# Report 14 and walking cadence investigation

Report 14 tests the actual r4 diagnostic (SHA256
`afb68a00f957b3542ad7f02a0b771b431c3c72e0735acac8b56d41f5a1430f7a`)
on the Ryzen 3 2200G / RX 6600 PC. It uses Direct3D11, actual VSync=1,
60 Hz display, 16:9, 2x resolution, interpolation, modern controls, vertical
look, infighting and crosshair. Rotations remain off. The tester said they
did not perceive a difference. Separately, the project owner reports bursts
of slow walking despite a 60 FPS counter; this is a distinct investigation.

| Observation | Report 13 (r3) | Report 14 (r4) |
| --- | ---: | ---: |
| Late console fields/s | 60.100 | 60.094 |
| Late composed pictures/s | 39.778 | 45.598 |
| Gameplay gap median, ms | 20.744 | 18.360 |
| Gameplay gap p95, ms | 47.032 | 35.694 |
| Gameplay gap p99, ms | 52.638 | 50.337 |
| Gameplay gaps above 50 ms | 460 / 18401 | 73 / 6220 |
| Mean private geometry job, ms | 8.167 | 6.863 |
| Mean input batch to composition, ms | 33.733 | 29.335 |

These are different routes and durations, not a controlled speedup benchmark.
Report 14 contains two scene identities; report 13 contains three. The two
shared identities have p95 gaps of 32.545 vs 34.406 ms and 45.952 vs 47.798 ms.
The summary improvements therefore must not be presented as a proven 15%
whole-game gain. Composition also does not prove monitor delivery or native
game logic ticks. Analysis is reproducible with
`optimization-work/report14/analyze.py` and saved in `comparison.json`.

## Remaining expensive rendering and one separate hitch

The slowest complete ten-second window (timing time 100..110 s) averages
28.67 pictures/s, while native fields stay at 60.05/s. Composition averages
15.75 ms and driver presentation 0.56 ms. CPU geometry work remains the main
identified steady rendering bottleneck; reducing visibility or reintroducing
geometry pop-in is not justified.

There is one 171.634 ms gameplay gap at field 9383, in scene `00500000`,
camera (-283,2332,-190), angle 1792, only 2/2/2 wall segments. The timing row
records 123.263 ms in event pumping and audio counters first rise to one
underflow / 489 missing frames there. The run's largest event-pump call is
122.931 ms. This isolated hitch is not evidence that geometry caused it;
the available report does not identify an OS/driver/event-handler root cause.
There are no audible dropped samples. It should not be conflated with the
recurring high-FPS walking symptom.

## Concrete presentation-clock error

The synchronous renderer previously rebased a new interpolation segment at
the last displayed camera/object state but measured its elapsed time from
the native capture. Those origins differ. At a constant six-field native
interval and a near-zero display alpha, the first picture after each capture
advances almost zero distance; subsequent pictures compensate with larger
steps. At alpha=1 the same path can look smooth. Because NTSC simulation is
60.0988 Hz and a typical monitor is 60 Hz, alpha slowly changes phase: a
steady FPS counter cannot exclude visible speed pulses from this mismatch.

The correction timestamps the displayed endpoint in native field-plus-alpha
time and uses that timestamp as the new segment's origin. Native endpoint
mode retains its capture-based timeline. The same fraction is used by the
camera, objects, sectors and coherent private geometry replay. No native
RAM, input, physics, culling, visibility or GSU timing is changed.

Native capture field, interval and native camera pose are appended to the
diagnostic cadence columns, allowing native position changes to be separated
from interpolated views. A local instrumented control already shows native
capture intervals changing between five, six and seven fields during the
scripted walk; the clock fix does not claim to remove authentic native
update variability.

## Candidate validation and shareable build

R5 is packaged as
`dist/DoomSNESRecomp-Ryzen2200G-Diagnostic-r5-20261211-Windows-x64.zip`.
ZIP SHA256:
`8c02bb730b063dafa52b2fe0cf23a3b2c2ff41ac67bdfed25e9bc0c43767176b`.
Executable SHA256:
`880364eb82db6a6484cc37bc84f00406bfc4635dae7ece149e7bc92f0a730516`.
Version `0.04-performance-2200g-r5-20261211`; 43 files, 6,117,159 bytes.

- The C renderer regression advances a constant native walk and turn through
  forty six-field intervals at each of five display phases (0, .125, .5,
  .875, 1). Every measured walking step is 16 units and every turn step 32
  angle units, including capture boundaries. Existing lifecycle, projectile,
  raster/reference and interpolation state checks also pass.
- The explanatory legacy clock model has a 0..19.2-unit step range at phase
  zero and 8.73..17.45 at phase .5, despite averaging exactly 16 units/field.
  The corrected model produces 16 every step at all five phases. This model
  explains the counterexample; it is not a target-PC measurement.
- Local normal-audio, four-logical-CPU Direct3D11 VSync gameplay confirms the
  same class of improvement: around fields 1520..1538, the instrumented
  control has 2..3-unit capture-boundary steps amid 5..6-unit ordinary steps.
  The corrected run generally maintains 5..6-unit steps there. Native
  intervals and the player's acceleration still vary, so these route samples
  are not a claim of perfectly constant walking in every scene.
- All 60 compared native `.bin` state files match r4 byte-for-byte; all 103
  common post-1400 native camera endpoints match the instrumented control.
  The geometry sweep still gives exactly 109,417,046 instructions and private
  RAM signature `c474381e126b314f` across 300 views, up to 258 segments.
  The five-projectile oracle passes 120 views / 40 visible captures across
  real map sectors. Host clock, replay history and dispatch tests pass.
- The exact packaged ZIP was extracted and played with Direct3D11, actual
  VSync=1, 4x resolution and four-logical-CPU affinity. It maintains 60.114
  native fields/s and composes 55.918 pictures/s in the late local window,
  with no added audio underflows, missing frames or audible dropped samples.
  Its 103 common native camera endpoints also match control. Automatic report
  ZIP integrity and all five report members pass. Setting the experimental
  background environment opt-in still produces zero background pictures:
  that implementation is excluded from distributable builds at compile time.
- Packaging checks x64 GUI subsystem, version, clean ROM selection and asset
  contents. No ROM, WAD, saves or runtime reports are included. R2, r3, r4
  and the main development executable are retained as before.

R5 retains r4's interpreter/PGO optimization, VSync/simulation-priority work
and geometry fixes. Its new change addresses presentation cadence, not a
claimed further percentage reduction in CPU geometry cost. These tests are
local; neither a locked 60 pictures/s on the Ryzen PC nor complete removal of
the project owner's symptom is established until those players retest r5.
The optimization goal remains active and incomplete.
