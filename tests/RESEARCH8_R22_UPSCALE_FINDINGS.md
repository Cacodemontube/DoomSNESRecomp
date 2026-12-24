# Research8 r22: exact 2x frame enlargement

R22 is a local Windows x64 diagnostic test build. It optimizes the nearest-
neighbor enlargement of the native base frame used with 2x high resolution.
It retains R21's CPU, geometry, visibility, rasterizer, host, launcher UI,
audio and reporting objects. It does not contain the experimental native
wall-color or quiescent-PC-index CPU candidates investigated on 19 December.

Archive: `dist/DoomSNESRecomp-r22-Experimental-Win64.zip`.
SHA256: `673a8a9b5c6768e6345b53ab1c6459628e9cf118752dd699a4393a7c13328052`.
Executable SHA256:
`26e735c1d137ddae866cce1d11d8729a7404c028c6f67b56e70f587da8d81243`.
Version: `0.04-research8-r22-20261219`.
Rollback: the unchanged R21 distribution archive.

The SSE2 path expands four RGBA pixels into eight output pixels per vector
pair and copies the expanded row to its second row. Other scale factors
and non-SSE2 builds retain the scalar algorithm. This requires no instruction
set above the existing x64 SSE2 baseline. No camera, clipping, simulation,
interpolation or geometry policy changes.

Validation evidence:

- 8,192 reference comparisons check every RGBA byte, unchanged source,
  output padding/canaries, scales 1-4, short/odd/vector-tail widths, input
  and output pitches, and 4-byte alignment offsets.
- The isolated 2x benchmark averages 35-39% less time across representative
  widths. This is a kernel benchmark, not an FPS result.
- All 108 native RAM/register/metadata/framebuffer artifacts match.
- Fresh repeated R21 controls and the candidate match 222 sampled images
  per variant across normal play, rotations, ordinary/transparent automap,
  full title/menu/game transitions, one-frame runahead and turbo.
- Four normal-clock, real-WASAPI, dummy/software-video E1M3 runs use the
  same selected host and HLE staging flag 1. Each completes 700 native
  phase pairs, 699 compositor samples and 127 matching native-camera
  checkpoints, with zero measured-window audio underflow/missing/dropped
  deltas or observer errors.
- Those runs average 3.406% fewer compositor cycles per picture, 2.851%
  less main-thread CPU time and 1.811% less gameplay process CPU time.
  Native CPU code is unchanged; its measured cycles vary by +1.180%.
  Small aggregate differences are within observed run-to-run variation.
  Interpolated rendered poses can vary with wall-clock scheduling; matching
  native checkpoints alone does not establish identical rendered work.
  These averages suggest a modest benefit and do not establish target FPS.
- Rebuilding the unmodified presentation source first matches the selected
  object's text/data sections. The versioned R22 executable has identical
  machine code to the qualified prototype. Only main's version string changes.
- Link normalization proves only the presentation object and main's version
  object change from R21. PE imports, GUI subsystem and minimum PE versions
  match R21. This is compatibility evidence, not an actual Windows 7 test.
- Windows Shell's compressed-folder handler extracts all 53 final archive
  files; all payload hashes match before runtime. Actual extracted modern
  and legacy launcher paths start the game with the user's private ROM,
  real WASAPI and 180 native fields. Both exit successfully and identify
  the expected executable hash in the automatic report.

Runtime auto-saves config.ini, mod preferences and ROM selection. The two
independent package smoke checks save identical values. Distribution keeps
the original R21 default configuration; it does not include those test saves
or the private ROM.

Detailed evidence is under
`optimization-work/research8/presentation-upscale-sse2`,
`presentation-upscale-sse2-images`,
`presentation-upscale-sse2-headless-e1m3` and
`presentation-upscale-r22`.

Remaining work: VAIO/Ryzen testing is pending. No locked-60 or physical display
FPS claim is made. The broader optimization goal remains active. A read-only
compositor profile (`compose-cost-20261219`) identifies world rasterization
and weapon composition as the largest remaining composition category;
its stage totals are development-machine wall times, not VAIO timings.
