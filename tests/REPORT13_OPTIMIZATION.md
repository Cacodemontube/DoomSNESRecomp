# Report 13 follow-up: r4 interpreter optimization

Report 13 establishes that r3 keeps native console timing but still has
CPU-bound private geometry work. This update reduces interpreter dispatch
overhead for common ALT/TO/FROM instructions. Fetching, pending transfers,
instruction counts, PC hooks, trace history and R14/R15 retirement retain
their existing ordering. The original general decoder remains available as
the differential reference. No geometry visibility, side cameras, edge
recovery, projection, physics, or simulation scheduling was reduced.

## Validation and observed gain

- 286,720 instruction contexts match the original full GSU state, trace and
  private RAM, covering every optimized opcode, all source/destination
  registers, ALT/B flags, clock speeds, trace modes, cache states and pending
  transfer combinations selected by the deterministic test.
- The six clock/renderer/GSU regression tests pass. The existing cache test
  also checks 236,544 full-state cache cases.
- Five paired, identically profile-trained fixed-scene runs: baseline median
  2193 ms, candidate 2069 ms for 600 complete views, about 5.7% less service.
  Both execute 255,792,400 instructions, with private RAM `36e157ad` and
  19/4/21 center/left/right wall segments.
- Broader captured-map sweep: 25 positions, four directions and all three
  cameras, 300 complete views. Baseline median 971 ms, final candidate 904 ms,
  about 6.9% less service. Both execute 109,417,046 instructions, produce
  private RAM signature `c474381e126b314f`, and capture up to 258 wall segments.
  This is a varied captured-map test, not the reporter's exact live map state.
- Floor/sky oracles report zero differences, parallel pictures match serial
  pictures byte-for-byte, and all five projectile types pass 120 private views
  through a sector boundary. Native source RAM remains unchanged.
- Two normal-audio, four-logical-CPU gameplay comparisons on the same ROM,
  route and settings: r3 71.26/69.99 pictures/s, candidate 72.50/71.60. All
  maintain approximately 60 native fields/s and add no audio underflows,
  missing frames or audible dropped samples in the measured window. The
  end-to-end gain is smaller than the isolated geometry gain.
- Sixty native binary state dumps match r3 exactly in each compared run.
  Interpolation timestamps naturally change presentation pictures; those
  pictures are not substituted for native state comparisons.

A no-audio CPU-service check measured r3 74.48 pictures/s versus r4 78.56,
with native field rates both 60.06. Normalized guest service is approximately
3.285 versus 3.263 ms/field. This diagnostic separates CPU work from audio
backpressure, which can increase the normal guest timing when the device
paces the producer. With the device disabled, queue-drop counters are expected
and do not describe the shipped build's audio quality. These local runs do
not establish target Ryzen FPS or locked 60-picture delivery.

Rejected experiments: a prefix-only fast path was slower; adding INC/DEC
fast paths gave no meaningful additional gain. The smaller register/prefix
change is retained. A preliminary Windows compiler-profile experiment could
not write valid profiles because of absolute output-path encoding; it was
rejected and repeated with verified profile generation before using results.

## Rebuild and distribution

The final diagnostic uses regenerated, atomic compiler-training profiles in
`compiler-profiles/ryzen2200g-r4`, with mode `USE` and no runtime training
instrumentation. Profile hashes are recorded in BUILD_INFO.json and remain
unchanged during final validation. Training used scripted native gameplay
and 600 complete private replay views.

The cleanup exposed a pre-existing generated-code dependency in old evidence.
Four archived generated C files were restored byte-for-byte to `generated/`;
all three retained build caches were reconfigured to this stable location.
`src/gen` is inaccessible on this machine. Both generated output and compiler
profiles are ignored by Git. The main development executable is unchanged.

The candidate is packaged separately as
`dist/DoomSNESRecomp-Ryzen2200G-Diagnostic-r4-20261210-Windows-x64.zip`.
It retains automatic reporting, requested enhancements, VSync and projectile
fixes. The Windows x64 GUI package has no console, no bundled ROM or saves,
and excludes the multiplayer experiment and its references. The r2 and r3
ZIPs remain unchanged. Candidate target-PC testing is still required; the
full optimization goal is not claimed complete.

Measurements and compact reproduction helpers are under
`optimization-work/report13`. Temporary copies can be regenerated; keep
`generated/` and `compiler-profiles/` as active build inputs.

Exact shipped archive was extracted and played with Direct3D11 VSync=1 at 4x resolution, with developer disk dumps removed. Automatic five-file report ZIP integrity passed and late-window audio counters added zero errors.

```text
Late-window summary (console fields >= 1400; menus/pauses may still be included)
Samples: 654
Guest fields/second: 60.088
Presented frames/second: 55.894
Mean guest work: 3.692 ms/presentation
Mean composition: 6.687 ms/presentation
Mean driver presentation: 4.091 ms/presentation
Audio underflows added: 0
Audio missing frames added: 0
Audible dropped samples added: 0
Normalized simulation work: 3.434 ms/console field
Normalized raster capture: 0.934 ms/console field
Cumulative audio at last summarized picture: 0 underflows, 0 missing frames

```

ZIP SHA256: `3e1c7b0d1c8038dc79d993ed0fe9e5ab96c6db9c48a820f12b314e13efb5bcc1`.
Executable SHA256: `afb68a00f957b3542ad7f02a0b771b431c3c72e0735acac8b56d41f5a1430f7a`.
