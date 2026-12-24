# v0.04 laptop performance diagnostic, 2026-10-23

Reported symptom: roughly 90 displayed FPS but subjectively 15–20 FPS;
previous versions sometimes stopped updating video while simulation/audio
continued. These descriptions do not establish a cause. Presentations can
reuse pictures, so presented FPS alone cannot establish visual smoothness.

Windows diagnostic: the previous automatic four-file report gains cadence.csv.
A 32768-entry ring records composition timestamps, simulation field numbers,
sampled world-picture hashes, worker accepted/reused/fallback/retry counters,
capture counts, native menu state, resolution scale and widescreen selection.
Only a small grid of pixels is hashed; this is not an exact frame comparison,
nor a measurement of delivery to the monitor. Stationary scenes and menus can
repeat legitimately. Correlate this timeline with timing.csv and worker logs.
Entries are buffered in memory and written at normal exit. Forced termination
cannot finalize the report. The original late-window summary remains available.

Diagnostic platform calls now use SDL with guarded Windows hardware collection
and a Linux system-information path. Linux compilation of these new changes
has NOT been verified: this Windows workstation has no installed Linux runtime
and cannot reach GitHub, and gh authentication also fails.

The supplied Linux package instead uses the locally saved v0.04 Linux x64
release artifact, with its original source-revision manifest. The executable
is unchanged. Start diagnostic.sh enables the runtime's existing frame timing,
host profiling and renderer logs; collects CPU/RAM/PCI driver details; captures
selected video/mod settings; and creates a ZIP (tar.gz if neither zip nor Python
is available). No sampled-picture cadence.csv is available in that executable.
The launcher opens the report folder after normal exit. Always start through
the diagnostic launcher to obtain a report. Reports remain local until shared.

Both packages contain clean baseline configuration and instructions to match
the affected settings before testing, then repeat with expensive enhancements
disabled. No ROMs/WADs/saves are packaged or copied into reports. Shift+F1 and
F1 provide save/load for repeat testing; automatic credits skipping was not added.

Rendering algorithms, worker recovery policy and geometry/cache fixes are
unchanged. The only presentation-source additions are diagnostic-only calls
after composition. The development build/DoomSNESRecomp.exe remains unchanged
(SHA256 FDC18BEC2AF9625B1F56B4B87D4A60BF2D6EB8E1997FF322B9951CDE630753EB).

Evidence: build-evidence/cadence-diagnostic-20261023.
Windows extracted-package gameplay tests: native and widescreen, five archived
files verified against originals, no renderer/worker errors. Both simulation
traces match 4CB1E6B5449706861D305098220163CB1B40AEA4BF9270F1AF8040C1EB77A71F.
Cadence audit: 2102 samples per run; 436 sampled changes wide, 377 native.
Linux: ELF binary identity, ZIP integrity, executable permission bits and shell
syntax checked; mock runtime verifies logging and tar archive creation. Actual
Linux gameplay and new portable C diagnostic compilation remain untested.

This prepares evidence collection; it does not claim a performance fix for the
new laptop before the returned reports are examined.
