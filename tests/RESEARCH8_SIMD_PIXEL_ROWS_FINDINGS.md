# SIMD nearest-neighbor pixel replication

Gameplay-only CPU measurement confirms that the inlinable GSU and two-plane
hook-filter experiments do not consistently improve the whole workload.
Inline total process CPU rises3.70%/2.37%,and filter CPU rises5.31%/7.58%.
Their native-stage timings and throughput are mixed. Both remain excluded
from shared builds;the CPU-window measurement and all failures are retained.

The new isolated trial replaces only the horizontal nearest-neighbor
replication inside DoomPresentationDraw. Four RGBA pixels expand with
SSE2 integer shuffles/unpacks at scales2/3/4;tails and unsupported paths
use scalar copying. The existing vertical memcpy,base fill,geometry,
depth/sky,weapon/HUD,transition,pacing and native-core code are unchanged.
No RGBA bit is converted or discarded. Internal source/output rows are
disjoint. SSE2 retains the Windows x64 baseline requirement.

The current presentation C source exactly matches the December13 rollback
snapshot (SHA2565ff75ab4bbc47aac46ca6b3074420360449c8469dfcdda13e246f4343571a18b).
The private copy normalizes line endings for source transformation;the
initial transform assertion caught CRLF before compilation,and was fixed.
No canonical source or cached presentation object is changed.

Both SIMD and forced-scalar units pass82000 guarded cases each,covering
widths0–1024,scales1–5,independent4-byte source/destination offsets,odd
tails,all32 RGBA bits,source immutability and output canaries. All108 native
checkpoint files match. Ten actual2x widescreen composed RGB frames match
the deterministic repeated Raster-r4 control (9193110 PPM bytes).

Actual D3D11/VSync-off/requested240 GPU comparisons reduce composition6.61%
and4.21%. Native work is effectively unchanged(-0.20%/+0.53%). Throughput
changes+0.49%/-0.27%. Gameplay process CPU is mixed(-9.42%/+2.88%) and main
CPU-5.70%/+1.97%,so do not claim a consistent whole-game CPU/FPS gain.
All four late windows add zero audio errors;each matches103 native camera
endpoints. The GPU driver stage also varies between runs.

A separate requested120/VSync-on comparison at the normal display rate is
running,using identical private CPU-window instrumentation and fresh report
folders. It will assess this optimization at a more representative capped
rate. No new package has replaced Raster-r4. Research6 is preserved.

Evidence: optimization-work/research8/simd-pixel-rows,
simd-row-pixel-validation,pixel-row-gpu-capacity and pixel-row-vsync-capacity.
