# Two-part raster experiment

The fixed two-part private renderer divides only the existing high-resolution
raster column range between one worker and the caller. The two original
geometry workers remain available. No ray, geometry, sky, sprite, texture,
pixel calculation, native-core or host-pacing algorithm changes.

Read-only Windows topology confirms development affinity15 selects two
physical cores/four logical processors;mask3 is one physical core/two
logical processors. This describes the development machine, not target
CPU speed. It makes the two-core scheduling comparison relevant to the
VAIO's topology without making it a VAIO benchmark.

The paired fixed-two-part normal-timing tests improve presentation capacity
0.94% and0.55%, reduce process CPU4.01% and1.53%, and reduce composition
8.35% and4.06%. All four late audio windows have zero underflows, missing
samples or audible drops. All108 native checkpoint files match.

The actual composition oracle matches10 high-resolution widescreen RGB
pictures byte-for-byte,9193110 PPM bytes, against a deterministic repeated
CPU-r3 control. It disables interpolation/audio only in private fixtures.
The image test initially lacked a harness file;after fixing that fixture,
only the unfinished image comparison was rerun. These checks cover a fixed
route, not all maps or interpolation fractions.

A separate private adaptive renderer selects two parts only when Windows
reports exactly two physical cores available to the process. It keeps
three parts for other core counts, topology failures and other platforms.
It uses the older GetLogicalProcessorInformation API and the process
affinity mask, logs the chosen policy in diagnostics, and caches the result
outside per-column work. Runtime policy cases1/2/4 physical cores pass,
with108 native checkpoints matching in each case. The adaptive version's
10 RGB frames match the deterministic repeated control. Its paired
normal-timing tests reduce process CPU4.72% and2.67%, and composition6.55%
and4.33%. Throughput is essentially unchanged(+0.38%/-0.05%);these savings
are CPU headroom,not proof of increased target-hardware gameplay FPS.

Evidence: optimization-work/research8/two-raster-threads,
two-raster-pixel-validation, workstation-topology.json and
adaptive-raster-threads.

## Raster-r4 diagnostic package

The distinct43-file GUI x64 archive is now available in dist:
DoomSNESRecomp-SingleView-Research8-Raster-r4-20261216-Windows-x64.zip.
ZIP SHA256:6dc84dbdf2310602a9e780619c748114486d96022c4d0493391daa3bd0a0479b.
EXE SHA256:ab1945f31e5c4602f2bb2b04d41426b4b52d28c66ec85c5b64b649a8d699f38c.
It retains the CPU-r3 core and adds only the adaptive raster split plus
version metadata. It contains no game data;users select their own ROM.
Automatic report generation and the existing FPS verifier pass.

Exact-package108 native endpoints match. The two-physical-core GPU/VSync
test presents60.002FPS with103 matching camera endpoints,zero single-view
fallbacks andzero late audio errors. Initial one-physical-core stress
averages58.866FPS,so the first publish gate stopped before copying to dist.
A sequential exact-archive CPU-r3/Raster-r4 follow-up gives60.000/59.999FPS,
both with103 matching endpoints andzero audio errors. The earlier dip is
retained in RESEARCH8_RASTER_R4_RELEASE.json;its precise cause is unproven.
Do not advertise that all stress runs were60FPS or call the dip fixed.

The release requires CPU/composition savings in both normal-timing pairs,
at most0.5% throughput regression,exact native/image results,correct policy
selection,and packaged GPU/audio/report checks. The0.5% throughput tolerance
reflects that the measured gain is CPU headroom rather than FPS. The
one-core follow-up requires a paired baseline and candidate at60FPS and
preserves the original observation. Shared CPU-r3,Research6,all protected
archives and the development executable retain their previous hashes.

Actual Raster-r4 VAIO/Win7 and Ryzen results remain pending. On four
physical cores it retains three raster parts;do not promise a new Ryzen
gain over CPU-r3 from this policy alone. Larger native CPU/GSU execution
optimization remains active research.
