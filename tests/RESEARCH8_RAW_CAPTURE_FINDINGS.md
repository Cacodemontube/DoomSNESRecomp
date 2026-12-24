# Private compact register capture experiment

This trial replaces only the bridge's internal quiescent-state register
representation. It retains all entries, epochs, flag values, repeat counts
and search order. A checked24-byte register copy has a scalar fallback;
neither the public CPU structure nor save-state layout changes. Native
timing, geometry, host pacing and FPS arithmetic remain unchanged.

Both implementations pass191 bridge checks,274432 semantic-key cases and
12 history fingerprints. Fresh native-core PGO/LTO accelerated tests lower
native work2.55% and2.88%. Normal-timing tests lower native work about1.90%
and1.53%, but presentation capacity improves only0.11% and0.39%; process CPU
is mixed(+1.12%/-1.18%). All four live-audio windows add zero audio errors.
These are workstation measurements, not VAIO or Ryzen gameplay results.

All108 native checkpoint files match. The repeated-control audio oracle
matches1121937 stereo samples (4487748 bytes), plus24 ARAM/DSP snapshots.
Ten actual high-resolution widescreen composed RGB frames match exactly
(9193110 PPM bytes). The private image oracle disables interpolation, and
the audio oracle does not use a playback device; separate live-audio tests
provide the device checks. These checks cover their fixed route only.

The candidate remains private; no shared archive has been replaced. Its
small native-stage gain needs combined measurement with the separately
validated presentation compilation trial before a new release is justified.
Evidence is under optimization-work/research8/raw-capture-lto-pgo,
raw-capture-audio-validation and raw-capture-pixel-validation.
