# Exact-input world palette cache

Source inspection found that the renderer resolves256 world colors on each
native scanline,even when the full CGRAM and display parameters are unchanged.
This is separate from the native PPU palette cache retained in CPU-r3.

The private Raster-r5-based candidate caches only that pure color calculation.
Its key contains all256 raw CGRAM values,the32 brightness entries actually
indexed by the original clamped arithmetic,fixed color,and clipping/math/
half/subtraction flags. A hit copies all256 resolved ARGB values into the
original row. Weapon palettes,DoomRotationsPalette,visibility tracking,
geometry,sky,shader row tables,native CPU/GSU clocks and host pacing retain
their original order/implementation. No held native decoder is included.

The independent original color loop matches65536 generated palette
transitions,including repeated hits and changes to individual key inputs.
All16 clipping/math/half/subtraction combinations are covered. Output
canaries and full overwrite checks pass.

An intrusive actual-route oracle independently recomputes all256 colors at
every world-palette callback reached by the script. It compares175248 rows
exactly:175245 hits,3 misses(99.998288% reuse). The route contains boot,title,
menu,pause and gameplay,but this row oracle does not itself prove rendered
title-image equality or exhaustive palette changes in all maps. All108 native
checkpoint files also match. It is not a performance/audio playback run.

The first oracle completed native comparisons but its exit stderr summary
was not captured. That collection assertion failed;its files are retained.
A distinct v2 fixture registers an atexit callback writing separate JSON;
its counts and all-row comparison pass. No candidate optimization changed
to resolve the collection failure.

Production candidate SHA256:
20b56e79e00749e7147842f2d4c63d6f47adf68bf8512263bd5b2452eab14a6e.
Header SHA256:
1b59a7a38f78fbd921873c80a6f1cb62082c49bc35ccf36e64cb631d954a1e1c.
Renderer SHA256:
4580fe1335a192b50b4e5cdc2f75282ae46a5de35c6ddc550f14fbca3c75a72b.

Normal GPU/gameplay CPU-window qualification is running. No speedup or new
shared build is established yet. Raster-r5,Research6 and prior artifacts
remain available. Evidence:optimization-work/research8/world-palette-cache,
world-palette-cache-oracle-v2,world-palette-cpu-window,world-palette-gpu-capacity.

Build audit correction:the first renderer helper omitted the extra
DOOM_DIRECT_HOST_GEOMETRY_DEFAULT=1 option used by Raster-r5. Its source
therefore selected reference geometry by default. Its native/color oracle
results remain valid for that input path,but the performance comparison
against Raster-r5 is invalid for isolating the palette change. All files
are retained and excluded from integration gates. No shared build changed.

A distinct world-palette-cache-direct candidate preserves the exact Raster-r5
compiler additions. The full compile command and direct_host_geometry_default=1
are recorded in build-proof.json. It passes the expanded CGRAM-bit-transition
unit fixture and the same175248 actual-route row comparisons(175245 hits,
3 misses),plus108 native checkpoint files. Current executable SHA256:
7c66c4ac753eb0cb87e16da34641baa5e1fbad009f8ba1a768fb550a692693f6.
Its source/header hashes match the first candidate;only the compiler default
and immutable output location differ. Performance qualification now uses
world-palette-direct-cpu-window and world-palette-direct-gpu-capacity.

The corrected paired comparison completes:gameplay process CPU-1.463%/-2.913%,
capture per native field-18.575%/-12.488%,presentation capacity+0.939%/-0.439%.
Main CPU-0.923%/+0.627% and composition-7.748%/+4.698% are mixed,so this is
a modest capture/process saving,not a broad rendering or native-core gain.
All four live late windows have zero audio errors and103 matching native
camera endpoints. Actual target hardware remains untested for this candidate.

Ten actual2x widescreen RGB pictures match a repeated Raster-r5 control.
The first rotation fixture produced identical images but failed its explicit
activation check;rotations were off,so it is not rotation evidence. The
unmodified public Raster-r5 executable activates rotations successfully in a
shorter fixture. Using shorter private case paths with the same oracle
executables enables asset import and rotations=1 in all three cases;another
ten pictures then match exactly,including the changed sprite at field1700.
These records are retained in world-palette-direct-rotation-pixel-validation-v2.
The long-path cache-import setup failure is not presented as a color-cache
or public rotation regression. No rotation implementation is changed.

The Palette-r6 package is built from the uninstrumented direct candidate and
exact Raster-r5 ZIP. Its palette-only source transform reverses exactly to
the Raster-r5 renderer. Metadata,GUIx64 and no-oracle/profiler symbol checks
pass. Exact native108 and1/2 physical-core GPU/audio/report/FPS checks pass;
the4-core check is running. Dist publication is gated on its result and
protected artifact hashes. No shared package has yet been replaced.

Exact-package qualification and local publication now complete. The1/2/4
physical-core development checks present60.000/60.002/59.994 FPS respectively,
with103 matching native camera endpoints,zero late audio errors,valid
five-file report ZIPs and passing counter reconstruction. Protected archives
and development executable hashes pass. These are local compatibility
checks,not actual VAIO/Win7 or Ryzen performance proof.

Shared diagnostic:
dist/DoomSNESRecomp-SingleView-Research8-Palette-r6-20261216-Windows-x64.zip
ZIP SHA256 db2e6a4ff4f52a7a4b6938edab4af7f81a8bf843ee2718c830fbf1aa73d90354.
EXE SHA256 6e94b9f6adfa0b8a8960776847e24c452951de544c37a2b403b57418df194eb3.
The43-file archive is byte-identical to the qualified private package.
Research6,Raster-r5 and earlier protected files are unchanged. The overall
target-performance goal stays active/unproven. See RESEARCH8_PALETTE_R6_RELEASE.json.
