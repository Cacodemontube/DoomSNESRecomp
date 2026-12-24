# Research8 CPU-r2

This candidate keeps the Research8 scanout caches and the accepted direct
geometry, sky, interpolation, pacing and FPS arithmetic. It compiles the
unchanged CPU interpreter, callback bridge, memory bus, cartridge and Super
FX sources together, with a freshly generated and verified execution
profile. Original CPU quiescent history and GSU history are retained. The
epoch-filter and packed-status experiments are not included.

The private precursor's two accelerated fixed-work comparisons reduced
native processing work 8.46% and 11.06%, with process CPU reductions 4.11%
and 7.68%. Throughput rose 5.28% and 9.75%. Those tests disable audio and
wall-clock pacing and are not gameplay FPS. The second control was slower,
so these pairs do not establish a precise expected gain.

In two normal-timing, live-audio comparisons, presentation capacity rose
0.77% and 0.90%, while process CPU fell 2.57% and 0.42%. All four dump-free
late windows had zero audio errors. Native work is normalized per emulated
field in the raw comparison; per-picture figures are not interchangeable.
These are local results, not VAIO or Ryzen measurements.

The precursor matched all 108 native checkpoint files: 60 memory components,
12 clock/beam metadata files, 24 register files and 12 native framebuffers.
This is sampled equivalence, not exhaustive state proof. Intrusive dump
runs are excluded from audio and performance acceptance.

The final ZIP differs from that precursor through version metadata in main
and host objects. Exact-package native, VSync, report and FPS checks are
recorded under optimization-work/research8/cpu-r2-candidate. The release
record is RESEARCH8_CPU_R2_RELEASE.json once qualification succeeds.

Research6, Research7, the original Research8, the development executable and
the user-kept r2/r3 diagnostics must retain their exact hashes. No target
60 FPS claim is established; actual new hardware reports remain necessary.

Qualification completed: the exact CPU-r2 ZIP matches all 108 checkpoint
files. Hidden Direct3D11/VSync tests on affinity masks 15 and 3 each report
60.000 FPS, 103 matching native endpoints, valid automatic report ZIPs,
corrected FPS arithmetic and zero late-window audio errors. This does not
prove physical monitor scanout or legacy VAIO driver performance.
Normal-timing native processing per emulated field fell 8.36% and 8.45%.

The separate 43-file Windows x64 GUI ZIP is now in dist. Its SHA256 is
b6bdc45d6f3b783ec92a58f824d7670069eabf56268a64c0dd1f0f0bbd1fed71.
It uses the tester's own ROM and produces reports automatically.

## Follow-up private research

A fresh instrumented CPU-r2 run collected 6104 main-thread samples with no
context failures. Native work is still concentrated in cart/Super FX
synchronization and interpreter bookkeeping. Inlining moves much of the
former superfx_sync attribution into cart_sync_coprocessors. This sampling
pauses the private main thread briefly, excludes worker-thread CPU, and
does not establish performance changes by itself.

The previously tested 48-byte packed-status tuple was integrated into a
freshly trained five-module build. Against the exact shared CPU-r2 EXE,
accelerated throughput rose about 3.35% and 1.25%, process CPU fell 2.22%
and 1.06%, and native processing work fell about 3.32% and 1.35%.
All 108 native checkpoint files match. Normal-timing/audio qualification
is pending. No shared ZIP has been changed by this experiment.

A further 40-byte tuple reorders only private fields, narrows repeats
(only 0/1 can be inserted; a second repeat yields before insertion), and
copies the contiguous register and bank blocks. It passes 191 bridge
checks, 512 status combinations and 12 rewind/wrap/rollback fingerprints.
Its initial accelerated throughput gains were smaller (about 0.73% and
0.56%). Smaller local storage did not establish a larger speedup; this
variant is not selected for promotion. These are separate comparisons,
not a direct interleaved 40-versus-48-byte trial.

The 48-byte version's completed normal-timing comparisons are mixed:
presentation capacity +0.32%/-0.11%, process CPU +1.68%/-3.47%.
All four dump-free late windows have zero audio errors. Consequently it
remains private; the current shared CPU-r2 ZIP is unchanged.

The new decoder-inlining trial changes only a private compiler annotation
on the original GSU instruction function. Its fresh full-unit profile is
generated and consumed before comparison against CPU-r2. Removing the
decoder call may avoid the prologue/epilogue cost visible in the new sample;
code growth and register pressure may instead lose performance. No gain
is assumed before the benchmark and native-state gates.

Forced decoder inlining lost performance in both accelerated comparisons:
throughput -0.94%/-2.50%, process CPU +2.71%/+4.66%, native processing work
+3.30%/+4.35%. It is excluded without further release qualification. The
broader native-core LTO experiment is documented in RESEARCH8_CPU_R3_FINDINGS.md.
