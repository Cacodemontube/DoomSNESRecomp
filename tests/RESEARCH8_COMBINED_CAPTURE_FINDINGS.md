# Combined compact capture and presentation trial

Private candidate55f8ee3f3877a3a0fca8e65b6a733755a3d1de9c37de2651e509667a545159d4
uses the equivalent compact register packet and unchanged frozen renderer
and rotations sources under fresh native-core/presentation PGO/LTO.
All profile data is newly generated, nonempty and consumed without missing
profile or coverage warnings. Geometry algorithms and host pacing remain
unchanged. Current shared CPU-r3 and the frozen Research6 archive are intact.

Accelerated fixed-work comparisons against CPU-r3 improve throughput10.63%
and9.57%, lower native processing7.94% and7.53%, and reduce process CPU12.02%
and4.25%. These tests disable audio and wall-clock pacing and are not gameplay
FPS evidence.

Normal timing is less convincing: presentation throughput changes-0.32%
and+1.19%, while process CPU falls2.35% and1.36%. Composition falls from
1.0083/1.0090ms per picture to0.9201/0.9260ms (about8–9%). Native-stage
measurements vary between pairs. All four live-audio windows add zero
underflows, missing samples or audible drops.

Correctness gates completed: all108 native checkpoint files match;
1121937 stereo PCM samples and24 ARAM/DSP snapshots match a deterministic
repeated control;10 actual composed high-resolution widescreen RGB pictures
also match (9193110 PPM bytes). The audio/image oracles disable playback
and interpolation respectively only in private test configurations.
These are fixed-route checks, not exhaustive map or hardware proof.

The candidate is not distributed: the accelerated gain does not establish
a consistent normal-timing gain. Rotation-on and exact-package qualification
have not run. The prepared release scripts enforce additional performance
gates and must not be used to bypass these mixed results. A separate
two-part raster trial is investigating thread competition on two physical
cores. Larger guarded native execution remains in scope.

Evidence: optimization-work/research8/combined-capture-presentation,
combined-capture-audio-validation and combined-capture-pixel-validation.
