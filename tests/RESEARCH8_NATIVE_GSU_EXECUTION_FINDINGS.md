# Native GSU execution research

The actual native-cart frequency probe records52993419 GSU instructions
at11051 PCs over native fields1400–1800. Private presentation replay is
excluded by checking the live cartridge GSU instance. No sampled PC changes
opcode. The three256-byte regions00E100,00E200 and00E300 account for42.0%
of occurrences. PLOT/RPIX opcode4C accounts for5.73%,so optimizing PLOT
alone is unlikely to remove most dispatch work. These are instruction
counts,not CPU-time shares. All103 sampled camera endpoints match the
established route;instrumentation is not performance evidence.

A private GNU C direct-threaded native execution loop now uses constant
opcode bodies copied from the original instruction function. It retains
the original fetch,pipeline,trace,hook,clock-credit and retirement logic,
and checks pending replay work at the same instruction boundaries. The
original run_one and private replay paths remain available. No canonical
source or shared executable has changed.

The unit run passes131072 complete-state/RAM/trace cases:65536 exercise
the new history-on native loop for one bounded instruction and65536 retain
the history-off reference path. It covers256 opcodes,all ALT/B combinations,
source/destination register corners,both clock speeds,pending RAM/ROM
transfers and randomized pixel caches/modes. A result-parser count initially
expected262144;the executable actually passed131072. The parser was fixed
and the existing successful result recorded without rerunning the cases.

Multi-instruction qualification now passes32768 full-state/RAM/trace/job/
callback/replay-boundary cases,including16384 hook setups,5078 pending or
active replay cases,4096 master rewinds and1058 initial STOP instructions.
Nine additional guard tests include the native2000000-step cap. The replay
buffer tests cover faithful-mode pending handling;enabled wide rendering
still requires the later game/image qualification.

A fresh seven-unit native-core PGO/LTO integration of the full threaded
version completes accelerated fixed-work comparisons. Throughput changes
-1.05%/+1.01%,native work+1.24%/-1.40%,and process CPU-3.34%/-0.33%.
Audio and wall-clock pacing are disabled in these tests. Native-stage gains
are mixed,so this version is excluded;native108/PCM/image release gates
were not pursued after that performance result.

The full threaded loop occupies52880 bytes in the ordinary-O3 unit build.
A new64-opcode version covers78.39% of observed native instruction calls,
keeps the original dynamic decoder for the rest,and reduces that loop to
6496 bytes in the comparable unit executable. These sizes describe unit
builds,not final PGO game code. The smaller version passes the same131072
single-step,32768 batch and9 guard cases. Fresh independent profile training
and game benchmarks are running. No speedup is established for it yet;
neither threaded version is distributed.

The64-opcode direct-threaded game build also fails the performance gate:
accelerated throughput-0.83%/-0.12%,native work-0.09%/+0.09%. Disassembly
shows cart_sync_coprocessors calls a separate execute_native_threaded body;
CPU-r3 has its native loop inlined there. This is actual binary evidence
of an extra call boundary,not an assumption from source alone.

An equivalent structured switch-to-label dispatch removes the computed
label-address table and permits always-inline expansion. It passes the same
131072 single-step,32768 batch and9 guard cases. The fresh game binary has
no callable execute_native_threaded symbol. Independent fresh PGO/LTO
accelerated tests improve throughput12.09%/6.01%,reduce native work11.56%/
7.03%,and reduce process CPU6.02%/3.82%. Controls differ in absolute speed,
so these paired figures are preliminary and not target-hardware gameplay
FPS claims. All108 game-native checkpoint files match. Normal-timing,
real-audio,PCM and composed-RGB qualification is running. This inlinable
candidate remains private;Raster-r4 is unchanged.

Completed normal-timing results are smaller: native work-1.58%/-3.19%,
process CPU-0.46%/-1.11%,and throughput-0.11%/+0.65%. Composition is mixed
(+1.50%/-2.31%). All live-audio windows add zero audio errors. Native PCM
matches1121937 stereo samples plus24 ARAM/DSP snapshots,and all10 actual
RGB pictures match. Keep this as a verified private integration baseline;
these small total savings do not establish the requested large target gain.

A separate CPU-r3-source debug profiling build reuses byte-identical native
profile data under new private path names and adds DWARF line information.
All five nested CPU-unity C inputs match the recorded CPU-r3 manifest;
old profile files/objects and shared binaries are untouched. The sampler
measures this actual recompiled binary,not old addresses. It collects6131
samples withzero context failures;469 native-phase samples fall in fields
1400–1900. Of those,187 map to superfx.c and128 to interp_bridge.c;35 lie
outside the executable.103 camera endpoints match the established route.
These are statistical main-thread samples,not exact CPU shares,and exclude
worker CPU. Some DWARF function names are unknown while source lines remain
available. Hook-list filtering and quiescent-state bookkeeping are visible
costs,so the next probe measures actual hook-filter collision frequency
before changing algorithms. No new distributable has replaced Raster-r4.

Evidence: optimization-work/research8/native-gsu-pc-profile and
threaded-native-gsu. Shared Raster-r4 remains current;Research6 and CPU-r3
are preserved. Actual target60FPS remains unverified.
