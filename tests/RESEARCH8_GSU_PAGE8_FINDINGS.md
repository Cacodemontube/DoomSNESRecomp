# Single-page Super FX hook filter

Private follow-up to the earlier two-plane hook filter. The new variant
uses the original256-bit field as one instruction-page bitmap. Only the
two hash expressions change:both insertion and lookup use(pc>>8)&255
instead of pc&255. The full24-bit address comparison,hook ordering,
redirect handling,register writes,trace history and clock accounting are
retained. Public and serialized layouts are unchanged. No shader/geometry
or native dispatch experiment is included.

The recorded native instruction histogram predicts51,242 positive page
tests out of52,993,419 instructions versus2,558,689 with the original
low-byte filter. This predicts fewer unnecessary linear searches,not a
runtime speedup. Bank aliases are resolved by the original full-key scan.

The differential unit fixture passes327,680 queries against the original
linear scan with its prefilter removed. It compares all SuperFx bytes,RAM,
callback observations,redirects and return values. It includes exhaustive
16-bit addresses in four banks and randomized registries/queries. Another
1,024 registry updates exercise registration,replacement,removal and clear.
The registry-mask assertion was adapted from the earlier two-plane fixture
to the new single256-bit representation;behavior comparisons are retained.

Fresh seven-unit native PGO generation and consumption complete,without
missing-profile/coverage warnings. The ordinary existing FORCEINLINE macro
redefinition and serial-LTRANS notices remain. SourceSHA:
cc4818c20ae6d58c49bcd7900e062178d60d2f6a7acec927cf8abef18d896156.
Private trained EXESHA:
04824db6c67b0349ba1c3b09ca1d179127d78930659d12a3dae0c5516e5b579e.

Accelerated two paired comparisons versus CPU-r3 show normalized native
work-1.622%/-7.627%,throughput-3.120%/+6.513%,whole-run CPU+8.253%/-7.989%.
Audio and wall-clock pacing are disabled in this fixture;these are not
gameplay FPS. Total results are mixed,so no shared-build promotion follows.
Both normalized native-work comparisons improve,which justifies a separate
normal-timing gameplay-CPU-window measurement before deciding integration.
The mixed results are retained. The next measurement uses Raster-r5's exact
renderer/metadata baseline and identical private CPU-window instrumentation.
Native checkpoint and actual GPU/audio qualification are in progress.

Raster-r5,Research6 and the development executable remain unchanged.
Evidence:optimization-work/research8/gsu-page8-filter,
page8-filter-lto-pgo,page8-filter-integrated,page8-filter-cpu-window,
page8-filter-gpu-capacity.

Normal-timing Raster-r5 renderer comparison completes:108 native checkpoint files match;all four runs match103 camera endpoints and have zero late audio errors.
Paira:native work%=0.079,gameplay process CPU%=5.797,main CPU%=8.795,presentation capacity%=-2.131.
Pairb:native work%=0.869,gameplay process CPU%=0.244,main CPU%=-2.744,presentation capacity%=-1.542.
Private integration performance gate passed:False. No package is published from this trial. Canonical five-input CPU source audit and unchanged six other native-unit hashes pass;the two-expression transform reverses exactly. All protected artifacts including Raster-r5 are hash-verified.
