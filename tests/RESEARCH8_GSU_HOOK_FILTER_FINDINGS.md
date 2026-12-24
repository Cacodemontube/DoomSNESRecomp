# Native GSU hook-filter research

Source-level native sampling identifies hook scanning among the GSU costs.
A separate probe captures the actual12-hook registry at native field1400.
Its103 camera endpoints match the established route. The registry is then
evaluated against the earlier52993419-instruction native-PC histogram.
Only286 occurrences match actual hook PCs. The existing low-byte filter
allows2558689 occurrences through to the full list scan. Simple page/bank
XOR hashes are slightly worse,so do not implement those as presumed wins.

A page-only256-bit filter predicts51242 positives. Splitting the existing
256 bits into128 page bits and128 low-address bits predicts5387 positives
(5101 false positives). This is collision-frequency evidence for one hook
set and route,not a speedup or a general result for all mods.

The private two-plane implementation keeps the public SuperFx structure,
serialized state,hook list,full24-bit key comparison,callback order and
redirect handling unchanged. Only the rejection bitset's internal meaning
and its rebuild/check operations change. No hook or native instruction is
removed. Other hook distributions can have different performance,so fresh
game benchmarks are required.

The unit run passes327680 full-state/RAM/callback/redirect/return-value
comparisons against the original hook scan with its prefilter removed.
It covers every16-bit PC in banks00,01,70 andFF for the actual hook set,
then randomized registries,exact matches,bank collisions and unknown PCs.
1024 actual registry add/replace/remove/clear updates preserve all required
filter bits. The reference does not share the new rejection algorithm.

Fresh independent PGO/LTO benchmarking is complete:accelerated native work
falls4.60%/1.28%,throughput improves5.37%/0.86%,and whole-run process CPU
falls1.31%/1.00%. These disable audio and wall-clock pacing and are not
gameplay FPS evidence. Actual-GPU inline-candidate comparisons separately
show only1.9–2.2% native-stage savings and mixed total CPU,so that earlier
candidate remains private.

Existing total CPU measurements include startup. A private identical host
hook now captures process and main-thread CPU counters at the first exposed
native-field1400/1900 main-loop visits. This500-field gameplay window excludes
startup;counter snapshots occur only at its two boundaries,and output is
written at exit. No game state,clock,pacing,geometry or standard report code
changes. All three CPU-r3/inline/filter private executables use the same host
hook. A six-run D3D11 normal-timing/audio comparison is queued after native108
verification,with no compilation during timing. PCM,actualRGB and exact-
package gates remain necessary before distribution. The filter-only game
executable has now passed all108 native checkpoints. The first private GPU
counter run completes exactly fields1400–1900 over8.3199 seconds,recording
6.765625 process CPU seconds and4.9375 main-thread CPU seconds. These verify
the new measurement window,not an optimization gain;the remaining matrix
cases are still running. Raster-r4 is unchanged and Research6 protected.

Evidence: optimization-work/research8/gsu-hook-profile/classification.json,
gsu-page-filter/unit-result.json and native-debug-sampling/source-analysis.json.
