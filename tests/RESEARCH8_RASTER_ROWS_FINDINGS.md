# Repeated raster row computations

The texture-cache probe records1663716 lookups,265264 misses (15.94%),
27957056 decoded bytes andzero decode failures during the sampled route.
It matches103 native camera endpoints. This is frequency evidence only;
instrumentation and interpolation can affect requests. A larger texture
cache is not implemented from that count alone.

Actual Raster-r4 disassembly has integer DIV instructions in the wall pixel
loops (preferred addresses14008A6C4 and14008AA14 in the protected ab1945...
executable). The shader computes native_y=y/scale for every output pixel.
The private trial replaces only that integer lookup in wall/plane loops
with an equivalent quotient/remainder counter,advanced even for hidden rows.
An empty-span guard follows existing setup,so setup/cache effects remain.

The sky texture row expression depends only on output y,scale and horizon.
The trial precomputes the exact original expression alongside existing
plane preparation,then uses it only when scale/horizon metadata matches.
Stale/absent cache falls back to the original expression. It does not
approximate division or alter geometry,visibility,sampling,lighting,sky
depth/sprite clipping or existing plane depth/light calculations. The new
array is private derived renderer state;native serialized structures and
the public renderer API are unchanged. Pause saves serialize HUD/weapon
overlays,not this scene cache.

The integer transformation reverses byte-for-byte to the original shader
source. Unit tests cover313204 clipped intervals and43818000 visible-index
checks at scales1–4.4096 independent full plane/sky cases compare complete
RGBA output,depths and dithering to the original shader. Existing plane
depth/light arrays match original preparation. All128 combinations of scale,
ceiling/sky,dither,cache validity and depth-output presence are exercised
with actual visible spans. Tests include stale horizon/scale,uncached mode,
hidden rows and empty spans. Random scale selection avoids correlations
between scale and ceiling flags in the initial fixture.

All108 native checkpoint files match,and10 actual2x widescreen composed
RGB pictures match a deterministic repeated Raster-r4 control (9193110 PPM
bytes). Interpolation is disabled only for that image oracle. No performance
gain is established yet;actual-GPU/gameplay-CPU measurements are running.
This trial uses the original Raster-r4 base-copy loop and native core;the
other private SIMD,GSU and hook-filter experiments are excluded. Shared
Raster-r4,Research6 and development executables remain unchanged.

Evidence: optimization-work/research8/raster-row-lookup,
raster-row-pixel-validation,raster-row-gpu-capacity and texture-column-profile.

The counter/sky-cache GPU comparison now completes:gameplay process CPU
falls3.37%/4.77% and main CPU4.34%/6.02%,but composition changes-0.99%/+8.48%
and throughput+0.68%/-1.17%. All native endpoints match andaudio errors are
zero. This is a private precursor,not a proven whole-pipeline speedup.

A simpler separate candidate uses2304 bytes of immutable native-row indices,
selected once per wall/plane call. Supported scales1–4 use the exact integer
lookup;other scales retain the original division. Clipped-row bounds remain
the existing internal contract. All original shader arithmetic,scene layout,
sky/depth preparation and geometry are unchanged. The integer source
transformation reverses exactly to the original header. It includes none
of the counter,sky-coordinate cache,SIMD base-copy or native-core changes.

That table candidate passes313204 clipped intervals and4096 full plane/sky
RGBA/depth/dither cases across all128 shader conditions. Native checkpoint,
actual-image and GPU/gameplay-CPU qualification is running in fresh folders.
No shared archive has changed. Evidence:raster-row-table and related
raster-table-* folders under optimization-work/research8.

The immutable-table trial now completes both paired actual D3D11 tests:
gameplay process CPU -3.118%/-2.138%, composition -4.637%/-2.080%,
presentation capacity -0.061%/+1.406%. Native work is effectively unchanged
(+0.175%/+0.593%). All four late windows have zero audio errors and103
matching native camera endpoints. This is local capacity evidence,not a
physical-scanout or target-hardware performance measurement.

All108 native checkpoint files match. Actual full composed RGB comparisons
also pass at scales1,2,3,4 and scale2 with owned-IWAD rotated sprites:
10 pictures per mode,each with a repeated deterministic control. Rotation
assets and the active renderer flag were checked. Shader/index unit tests
remain passing. These fixtures do not cover every map or interpolation pose.

A distinct Raster-r5 package is being qualified from the uninstrumented
table executable and exact Raster-r4 package. Only version metadata and the
private renderer/header object change. The gameplay CPU-window helper is
excluded. Research6,Raster-r4 and the development executable are preserved.

Raster-r5 exact-package qualification now passes:108 native checkpoint
files;D3D11/VSync GPU runs on1,2,4 physical development cores at
60.002,59.996,59.999 presented FPS respectively;103 matching camera
endpoints in each;zero audio errors;automatic five-file report ZIPs;
FPS counter reconstruction checks. These are local compatibility checks.

The separate43-file diagnostic ZIP is available in dist:
DoomSNESRecomp-SingleView-Research8-Raster-r5-20261216-Windows-x64.zip
SHA256 bbe0e2ef6f7a3ee51f54daba7c3483c6055fddde860c22bc30965931b85d6175.
Executable SHA256 c535680b8d0df2dcc46c066a337cfb7bcfe09b69bb44db23a6e9a86f70f4fe6a.
Protected prior artifacts were hash-verified before publication. Actual
Raster-r5 VAIO/Win7 and Ryzen performance remains pending;the60FPS goal
is still active and unproven. See RESEARCH8_RASTER_R5_RELEASE.json.
