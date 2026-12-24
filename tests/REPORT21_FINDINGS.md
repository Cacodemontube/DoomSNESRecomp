# Report21: Research7 on the VAIO

Report21 identifies the exact Research7 executable (SHA256
699c91a9d54fe8800acefa6ed7bd0058d8331f50d7be3a7510093e862619e5bd),
Windows 7 build7600, Core i3 M370 and Mobility Radeon HD5470. It uses
legacy Direct3D, VSync, 16:9, 2x resolution and interpolation at requested120.
It closes normally with no single-view fallback.

| Late-window metric | Report19 / Research4 | Report20 / Research5 | Report21 / Research7 |
| --- | ---: | ---: | ---: |
| Displayed pictures/s | 22.823 | 22.033 | 38.652 |
| Native fields/s | 60.101 | 60.100 | 60.096 |
| Native processing ms/field | 9.228 | 9.182 | 9.237 |
| Capture ms/field | 2.481 | 2.512 | 1.876 |
| Composition ms/picture | 8.815 | 9.191 | 5.790 |
| Input-batch to composition ms | 47.205 | 48.007 | 31.034 |
| Opening gap p95 ms | 67.486 | 67.406 | 35.218 |

Research7's displayed average is69.36% above Research4 and75.43% above
Research5. These are uncontrolled playthroughs, not identical benchmarks.
Supporting comparison of228 shared quantized camera regions with report20
shows composition10.498 to6.259ms and picture gaps50.050 to26.725ms.
The222 shared regions with report19 show10.362 to6.154ms composition and
50.150 to25.959ms gaps. Actor state and routes still differ.

This supports a substantial real improvement from direct geometry and native
capture optimization. Native simulation cost is essentially unchanged and
remains the largest persistent cost. The report does not prove60 displayed
FPS, either on this laptop or on the friend's untested Ryzen setup.

One late-window audio underrun adds180 missing samples at field8416.
The nearby picture intervals contain8,15,13,16 and17 native fields. At8416,
guest work totals218.228ms across13 fields, capture38.173ms, composition
9.775ms and presentation1.054ms. Producer backpressure is0. This is a
simulation/capture overload burst, rather than a single270ms drawing call.
Do not remove simulation/audio priority to make the counter look smoother.

The full comparison and event locations are in
optimization-work/report21/comparison.json. Research6 remains an exact
frozen backup. Research7 remains the qualified hardware-test candidate while
private CPU-read and PPU SIMD experiments are measured separately.

## Further experiments in this round

Direct full-WRAM reads preserve timing, open bus, cartridge bus address and
stable/dynamic read epochs; S-DD1 retains its existing read policy. The
variant passes800256 effects comparisons,192 bridge checks and108 native
checkpoint files. Ordinary O3 capacity changes+2.14% and-0.83%; native
work and total CPU changes reverse sign too. Excluded as unproven.

The eight-pixel SSE2 PPU span passes16384 complete-state comparisons.
Capture work falls4.85% and7.78%, but FPS changes+0.58% and-1.43% and total
CPU increases in both comparisons. Excluded. No rasterizer, pacing, game
logic or released executable was changed by either private experiment.

All eight dump-free capacity windows add zero audio errors. Native-dump
validation is separate from performance evidence. Research7 and Research6
archives, the development EXE and user-kept r2/r3 ZIPs retain exact hashes.
The user requested pausing once this round produced a ready build; Research7
is ready for both testers. The full optimization goal is not claimed complete.

## CPU profile bookkeeping correction

The Research8 audit found that the earlier WRAM-byte experiment helper
replaced a PGO option that was absent from both CPU compilation commands.
Its generate/use stage names did not establish profile training; those
comparisons used ordinary O3 CPU code. Its bus/state tests and measured
capacity results remain valid, and the variant was never shipped. The
Research8 helper explicitly adds generation/use flags and requires two
nonempty gcda files per variant. No missing-profile or coverage-mismatch
warnings were present in the new profile-use builds.
