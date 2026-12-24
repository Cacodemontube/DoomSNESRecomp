# Preserving native Super FX synchronization inlining

This separate private candidate starts from the held64-opcode inline GSU
decoder and adds only an always-inline annotation to superfx_sync. The
held decoder's hot synchronization body(0x1b10 bytes)was outlined behind a
0x60-byte cart_sync_coprocessors shim. In the new linked image,synchronization
is integrated into the0x1c10-byte cart function and has no separate callable
body. This verifies the compiler-boundary change;it does not prove a speedup.

The original differential fixtures pass131072 all-opcode full-state/RAM/trace
cases and32768 batch/sync state,RAM,trace,job,callback and replay-boundary
cases. Nine idle guard-limit cases include2000000-step native sync. The
original fetch,clock,hook,history and retirement operations remain;the
original dynamic fallback and private presentation replay are retained.
No row-table,geometry,pacing or state-layout change is added by this candidate.

Fresh isolated seven-unit native PGO generation/consumption succeeds.
Trained native executable SHA256:
bde872c8acc51b6f714677974d34a5ca88c8137d927735e8a210089d7a9510d7.
Against CPU-r3,the accelerated fixed-work comparisons show native work
-12.239%/-12.949%,throughput+10.916%/+10.139%,whole-run CPU-3.366%/-3.967%.
Audio and wall-clock pacing are disabled in that fixture;these are not
real-time gameplay FPS or target VAIO/Ryzen measurements.

The qualification helper inherited a console sentence saying accelerated
total results were mixed. That sentence is stale for this candidate;the
actual pair data above both improve. It does not change benchmark data or
the qualification decision. The reusable template message is corrected.

An isolated native-core relink uses Raster-r5's exact renderer and version
metadata. Native108 and normal-timing D3D11/real-audio/CPU-window checks are
in progress. No shared integration or PCM/RGB release qualification is
established yet. Raster-r5,Research6 and protected artifacts are retained.
Evidence:optimization-work/research8/inline-gsu-sync,
inline-gsu-sync-lto-pgo,inline-gsu-sync-integrated,
inline-gsu-sync-cpu-window and inline-gsu-sync-gpu-capacity.

The user pause interrupted the first GPU matrix after its first control.
No live process/command handle remained on resumption. The partial matrix
is retained;it is not combined with runs after the roughly85-minute pause.
A fresh complete matrix uses inline-gsu-sync-gpu-after-resume.

The resumed uncapped D3D11 test is mixed:native work-6.348%/+3.523%,
gameplay process CPU-1.008%/+2.100%,main-thread CPU-2.812%/-3.041%,
presentation capacity+3.009%/-0.881%. Composition-3.048%/+15.351%.
All four live-audio windows have zero errors and103 matching native camera
endpoints. Native108 integration files also match. Main-thread savings in
both pairs do not establish lower whole-process cost;no shared integration
is justified by these capacity results alone.

A distinct normal VSync-on/requested120/60Hz matrix is now measuring the
default presentation mode,using the same frozen executables and identical
CPU-window instrumentation. This is not a repeat of the uncapped test to
get a favorable result. Its fixed picture rate reduces rendering-work
variation and directly evaluates the user's usual VSync configuration.
The uncapped results remain part of the assessment. PCM/RGB release
qualification is gated until ordinary gameplay benefit is established.

The ordinary VSync matrix completes:native wall work-1.967%/-1.020%,but
whole gameplay CPU+14.213%/+0.980% and main CPU+11.310%/+0.575%.
All runs retain approximately60FPS,103 native endpoints and zero late
audio errors. The candidate remains private;no shared integration follows.

Private phase probes were then added to investigate attribution rather than
repeating the speed comparison until it passed. Coarse per-phase CPU-second
counters have large quantization/coverage problems and are not accepted as
precise attribution. The cycle-based probe covers over95% of main-thread
cycles with no marker errors. Native phase cycles change-1.946%/-7.325%,
presentation cycles+34.885%/+19.289%,main cycles+6.102%/-2.298%. Total
performance remains inconsistent. Waiting is under1% of measured main
cycles in both controls,so these data do not support claiming deadline
busy waiting is the major local CPU problem. They also do not identify the
cause of driver presentation differences. No pacing change is made.

Cycle counters are not converted to elapsed time or compared across machines:
https://learn.microsoft.com/en-us/windows/win32/api/realtimeapiset/nf-realtimeapiset-querythreadcycletime
Evidence:cpu-phase-vsync-profile and cpu-cycle-vsync-profile/phase-analysis.json.
