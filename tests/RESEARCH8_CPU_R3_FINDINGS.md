# Research8 CPU-r3 native-core LTO

This continues CPU-r2 with profile-guided link-time optimization across its
five-module CPU/Super FX unit plus separate SNES, DMA, APU, DSP, SPC and
existing cached PPU units. The accepted geometry, sky, high-resolution
rasterizer, host pacing and FPS arithmetic objects are retained. The PPU
cache flags and original CPU diagnostic definitions are preserved. No
packed-status, epoch-filter or forced-decoder-inlining trial is included.

All five additional canonical SNES/DMA/audio sources match the frozen
December 13 rollback source snapshot. The five CPU/Super FX inputs match
CPU-r2's recorded hashes. The PPU input is the unchanged Research8 isolated
cache implementation. Actual nonempty profile files are generated and
consumed; no missing-profile or coverage-mismatch warnings occurred. The
final executable has no profile-generation runtime.

Against exact shared CPU-r2, two accelerated fixed-work comparisons reduced
native processing work about 7.72% and 5.32%; throughput rose 5.72% and
2.24%. These tests disable audio output and wall-clock pacing and are not
gameplay FPS evidence.

Normal-timing live-audio capacity comparisons improve 0.34% and 1.84%;
process CPU falls 7.00% and 2.52%. Native capture work per emulated field
falls 3.67% and 3.94%. All four dump-free late windows have zero audio
errors. Stage work is normalized per emulated field in the raw comparison;
per-picture cost is not interchangeable. These are local results, not
measurements on the VAIO or Ryzen.

The private precursor matches all 108 native checkpoint files. A separate
instrumented, CPU-owned-audio test captures every generated DSP sample
before host mixing. A repeated control establishes determinism. All
1,121,937 stereo samples (4,487,748 bytes) match byte for byte, together with
the standard 108 endpoints and 24 sampled ARAM/DSP files. The PCM hash is
c3c5e22f61c764489dc4e3c8f2e38c439951709b78fe17da4adfc74a6d8fcb49.
Output-device scheduling is intentionally absent from that test; it proves
the sampled native generation sequence, not exhaustive audio state or
real-device playback. Intrusive checkpoint runs are excluded from audio
and performance acceptance.

The separate CPU-r3 ZIP has a new version string in main/host and reuses the
qualified native-core objects. Exact-package state, GPU, report and FPS
qualification is recorded in optimization-work/research8/cpu-r3-candidate.
Research6, Research7, the original Research8, CPU-r2, the development EXE
and the user-kept older r2/r3 diagnostics remain protected. Actual target
60 FPS performance is unverified; the goal remains active.

Qualification completed: the exact43-file CPU-r3 ZIP matches all108 native
checkpoint files. Hidden Direct3D11/VSync runs on affinity masks15 and3
measure60.002 and60.000 FPS respectively, with103 matching native endpoints,
valid automatic report ZIPs, correct FPS arithmetic and zero late-window
audio errors. The publisher uses a numeric0.02 FPS tolerance around60
instead of requiring the literal text60.000. These tests do not establish
physical monitor scanout or VAIO legacy-driver behavior.

Normal-timing native processing per emulated field falls6.80% and6.09%
relative to CPU-r2. Exact-release ZIP SHA256:
6ad3a1e6a15e71cd31f343d239646b3b30bf883afde1dd79712ba448add53aaf.
It is now available in dist and CURRENT-PERFORMANCE-TEST points to it.
All protected archive/development hashes are verified unchanged.
