# Research8 NativeScanout

The requested Research8 Windowsx64 diagnostic is a separate43-file ZIP.
Research6,Research7,the development executable and the user-kept r2/r3 ZIPs
retain their exact hashes. No supplied ROM,WAD,saves or generated ROM code
is packaged. The inherited launcher selects the tester's own Doom(USA).sfc;
reports are produced automatically and never uploaded automatically.

## Accepted diagnostic changes

The PPU can skip the128-slot scanline evaluation only after a content-keyed
OAM/size/interlace cache proves that no native sprite intersects that row.
Extra host objects retain the original path. Occupied rows use the original
evaluator.303104 complete-state cases match,including warm repeats,mutation,
size modes,interlace and wrapped Y positions.

Eligible scanout spans use a palette/color-math lookup keyed by the complete
committed palette,brightness tables,fixed colour and relevant math flags.
Subscreen math is accelerated only when its input is provably backdrop.
Occupied subscreen sprites,host enhancements,extra objects and side margins
retain the original compositor.16384 complete PPU/frame comparisons match
across modes,windows,math settings and the game's actual subscreen setup.
The test uses the correct63-entry normal brightness table bounds.

100 continuation tests warm the caches,save/load with interrupted VRAM and
palette uploads,then compare22400 fully composed lines with the original
compositor. All match. PPU saved-state layout and native CPU/GSU execution
remain unchanged.3D geometry,sky,high-resolution rasterization and pacing
objects are reused from Research7.

## Exact distributed binary checks

All108 sampled native checkpoint files match the established control:
60 memory components,12 clock/beam metadata files,24 PPU/GSU register files
and12 native framebuffers. This is sampled equivalence,not exhaustive CPU
or APU state proof. Intrusive dumps added1 underrun/9 missing samples;
that run is excluded from performance/audio acceptance.

Exact ZIP Direct3D11/VSync runs on affinity masks15 and3 each reach60.000
displayed FPS and103 identical native endpoints,with zero measured late
audio errors. Report ZIP integrity and the corrected FPS arithmetic pass.
Hidden windows do not prove physical monitor scanout. Local D3D11 results
do not establish VAIO legacy Direct3D performance.

Two final dump-free capacity pairs give211.639 to214.868FPS(+1.53%) and
214.649 to212.221FPS(-1.13%). Native capture work falls15.77% and13.21%.
Whole-process CPU changes+1.11% and-2.88%. All four measured windows add
zero audio errors. Consequently Research8 is a diagnostic candidate with
repeatable capture savings;overall unrestricted throughput is inconclusive.
Actual target testing is still required. Research7 report21's38.652FPS
belongs to the predecessor and must not be reported as a Research8 result.

## Investigated and excluded

Explicitly profiled CPU interpreter/bridge builds generated and consumed
actual gcda data,but provided no repeatable whole-process improvement.
The paired WRAM-word bus and operand-read experiment passes2400768 bus
effect cases,1572864 PC/wrap/value/logical-transfer cases and192 bridge
checks,but is likewise excluded. Native GSU history is retained.

The earlier no-math-only palette trial produced smaller capture savings and
is superseded by the fixed/backdrop implementation. Its old test helper's
64-iteration write into the63-entry normal brightness array was corrected
in the accepted16384-case fixture. No such write existed in product code.

The earlier WRAM-byte experiment's stage labels overstated CPU PGO training:
its helper replaced a flag absent from the compilation commands. Its tests
and ordinary O3 capacity observations remain valid. Research8's new CPU
PGO experiment explicitly adds the flags and requires real profile files.

Release hashes,raw results and the still-active goal audit are under
optimization-work/research8. The next priority is actual target feedback
and native simulation overload;the full performance goal remains unproven.

## Subsequent native CPU research

A fresh private Research8 profile collected6108 main-thread samples with
zero context failures.1174 fell in native guest work;Super FX synchronization
and instruction decoding remain major named costs. The interpreter core
also spends samples maintaining its quiescent-state history. Sampling pauses
only the owned private main thread briefly;its timings are not benchmarks.

A private eligibility mask excludes history entries whose write/read epochs
cannot match. It retains all original slots and restores the original full
search for the remainder of a call after counters rewind or wrap. Both
191-check bridge suites pass.12 explicit monotonic,rewind,wrap and rollback
sequences produce identical execution fingerprints. All108 native
checkpoint files match. The intrusive dump run adds1 underrun/39 missing
samples and is excluded from audio acceptance.

Live capacity comparisons against the exact shared Research8 are mixed:
-1.45% and+1.30% FPS;process CPU+1.28% and-4.01%. All four dump-free windows
add zero audio errors. Consequently the variant is not distributed.

A separate fixed-work benchmark disables audio and wall-clock pacing only
in private folders. It runs the same guest workload without presentation
waiting. Process CPU falls3.70% and4.07%;throughput rises2.49% and2.52%.
Native processing wall work/field also falls. More than100 native endpoints
match in each comparison. These accelerated throughput values are not
real-time gameplay FPS and do not establish target-hardware performance.
Raw results are in epoch-filter/throughput-comparison.json. A simpler
epoch-first comparison order is the next experiment. Shared Research8 and
all protected backup/development archives remain byte-identical.

### Follow-up CPU compilation experiments

The simpler epoch-first comparison order did not establish a useful gain.
Packing the private quiescent status tuple reduced its size from 56 to 48
bytes, passed all 512 status combinations and the bridge/fingerprint tests,
and improved accelerated throughput slightly. Neither changes serialized
CPU state. Packed variants remain private and lack full native validation.

Compiling the interpreter and callback bridge together gave small, mixed
results. A genuinely generated and consumed profile for that combined unit
made native processing about 2.4% slower in both fixed-work comparisons, so
the profiled variant is excluded.

Making interpreter, callback bridge, memory bus and cartridge code visible
in one compilation unit improved accelerated fixed-work throughput by
2.94% and 5.11%; process CPU fell 4.40% and 1.81%. This benchmark disables
audio and wall-clock pacing and is not gameplay FPS evidence. The normal
timing/audio comparisons were mixed: +1.19% and -0.30% presentation
capacity, with zero late-window audio errors in all four runs. This variant
has not been distributed. Combining it with the previously validated epoch
filter is the next private trial. No original source files or shared ZIPs
have been replaced by these experiments.

The four-module/epoch-filter combination subsequently matched all 108
native checkpoint files. Its accelerated fixed-work tests reduced native
processing work 5.88% and 3.19%, and process CPU 3.64% and 4.74%.
Normal-timing capacity rose 0.44% and 1.45%; process CPU was mixed
(-4.19%/+2.89%). All four dump-free late windows had zero audio errors.
Its intrusive checkpoint run added 1 underrun/12 missing samples and is
excluded from audio acceptance. This remains a private alternative.

A broader five-module build also includes the unchanged Super FX source.
Unlike earlier two-module profiling trials, this consumes a newly generated
and verified execution profile spanning CPU and Super FX code. Its initial
accelerated tests reduced native processing work 8.46% and 11.06%, process
CPU 4.11% and 7.68%, and raised fixed-work throughput 5.28% and 9.75%.
The second control was slower than the first, so these pairwise numbers
should not be treated as a precise expected gain. All 108 native checkpoint
files matched. Normal-timing/audio comparisons and exact-package checks
are still required. Geometry, sky, native instruction semantics and
original CPU/GSU history remain unchanged by this compilation experiment.
