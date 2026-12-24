# Guarded native Super FX block

This separate private experiment specializes the six-byte native loop at
00E357 through00E35C(COLOR,PLOT,FROM,COLOR,LOOP,PLOT). The recorded route
executes each byte566774 times;6.417% of recorded native instructions across
fields1400–1800. This count is not a CPU-time share.

Every entry and subsequent instruction checks live pipeline PC,opcode,
running status,remaining clock credit and the original execution guard.
Hooks run before fetch/decoding as before. A hook can mutate the pipeline
without requesting redirection,so the known-opcode body is only selected
after verifying the opcode again. The original decoder is its fallback.
Trace writes,clock charges,bus completions,register retirement and replay
callbacks remain per instruction. Original run_one is retained for private
presentation replay. No shader/geometry,state-layout or host-pacing changes.

The original dynamic loop/decoder is the differential oracle. Randomized
batch/sync tests pass32768 complete-state/RAM/trace/job/callback/replay-boundary
cases,including16384 hook cases and4096 master-clock rewinds. They exercise
15218 specialized block entries and84104 specialized steps. Nine directed
idle guard tests include the2000000-step native sync boundary.

A separate directed fixture passes82944 cases:16 clock-credit values,
limits0–8,entry at all six bytes,eight hook configurations,four cache/bus
conditions and three LOOP counter values. Hooks redirect,mutate registers,
clear running status,change the pipeline opcode/change its bank,or change
the program bank/R15. Changed cache code forces dynamic fallback. The
fixture compares complete state,RAM,trace,jobs and callback observations;
19044 specialized entries and34943 steps prove the path is exercised.

Fresh isolated native PGO and capacity tests are in progress. No performance
gain,game integration equivalence,PCM or exhaustive map coverage is established
yet. The shared Raster-r5 and all prior backup/development builds are retained.
Evidence:optimization-work/research8/native-block and native-block-lto-pgo.

The initial accelerated comparison completes against CPU-r3:native work
increases10.148%/5.189%,throughput falls11.515%/6.387%,whole-run CPU rises
5.744%/7.074%. The candidate is rejected from integration;no native-image or
audio release gate is inferred from its isolated unit tests.

Binary inspection provides a concrete follow-up:CPU-r3 inlines Super FX
synchronization into cart_sync_coprocessors(0x7d0 hot bytes),whereas the block
candidate outlines superfx_sync(0x12e0 hot bytes) behind a0x60-byte cart shim.
That adds a call at a frequent synchronization point;it may explain part of
the loss,but causation is not yet established. The previously held64-opcode
inline decoder similarly has a0x60 cart shim and separate0x1b10 synchronization
body. A distinct private native-block-inline variant adds only a forced
inline attribute on superfx_sync. The same32768 randomized and82944 directed
tests pass. Fresh isolated native PGO/performance qualification is running.

Forced-inline block follow-up restores synchronization into cart_sync_coprocessors(0x1340 hot bytes,no callable superfx_sync body). Capacity is mixed:native work-7.244%/+11.501%,throughput+7.804%/-7.909%,whole-run CPU-3.745%/+10.270%. Held private;no shared integration. No additional blocks are added.
