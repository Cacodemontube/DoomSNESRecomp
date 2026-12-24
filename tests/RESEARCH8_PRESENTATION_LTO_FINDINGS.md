# Research8 presentation compilation research

Current shared diagnostic is CPU-r3. No new target report was present at
the start of this turn; report21 still describes Research7 on the VAIO.

A fresh instrumented CPU-r3 run collected6106 main-thread samples with0
context failures. Native work remains concentrated in cart/Super FX and
interpreter bookkeeping. The software-dummy presentation test spends a
large part of its main-thread time in SDL scaling. These statistical
samples briefly pause the private main thread and exclude worker CPU;
they do not independently establish a speed change or GPU-driver behavior.

Two additional link options were measured using identical CPU-r3 source
objects and profile inputs. A single LTO partition lost throughput2.52%
and0.82%, increasing native processing work6.71% and1.71%. Extra pointer
analysis was mixed:+1.41%/-2.87% throughput and-0.84%/+1.61% native work.
Both remain excluded. No native/pixel release qualification was pursued
after their performance gates failed.

The new presentation trial adds the unchanged frozen direct-geometry
renderer and existing rotations implementation to the freshly profiled
LTO unit set. The rotations source matches the December13 rollback
snapshot. Geometry algorithms, sky, host pacing and all instruction
semantics are unchanged. Compiler inputs and verified nonempty profile
files are recorded in presentation-lto-pgo/profile-proof.json.

Initial accelerated fixed-work comparisons against CPU-r3 improved
throughput about3.19% and1.75%. Native processing was essentially unchanged;
any useful gain should come from presentation work. Audio output and
wall-clock pacing are disabled in those private tests, so these numbers
are not gameplay FPS evidence.

A separate actual-composition oracle disables interpolation only in its
private configurations to compare the same native poses. It captures10
complete high-resolution widescreen RGB pictures before host OSD/blend,
covering fire, forward movement, turning and enemies. The repeated
CPU-r3 control is deterministic; all9,193,110 PPM bytes match the candidate.
This verifies the10 sampled game pictures, not every map or interpolation
fraction. All108 standard native checkpoint files also match. Neither
the oracle nor intrusive checkpoint runs are performance/audio evidence.

Normal-timing live-audio comparisons and a full native sample/ARAM/DSP
comparison are pending. The current public/local distributions, including
Research6 and CPU-r3, remain unchanged while this candidate is assessed.

Completed normal-timing comparisons improve presentation capacity0.54%
and0.89%; average composition work per picture falls5.65% and9.83%.
Process CPU is mixed(-3.39%/+2.55%). All four measured late windows add
zero audio errors. Native processing per field increases slightly in
these runs, so composition savings must not be advertised as a native
CPU improvement.

The repeated-control native audio comparison passes: all1,121,937 stereo
samples and24 ARAM/DSP snapshots match, together with the standard108
endpoints. A second RGB oracle verifies rotations enabled, imported
assets present and rotations=1 in the renderer. All10 sampled frames
match CPU-r3 byte for byte. Frame1700 differs from the rotations-off
picture, confirming that the test exercised visible rotations.

Rotations-enabled normal-timing comparisons improve capacity1.33% and
0.88%, reducing average composition time9.40% and11.50%. All four late
windows add zero audio errors. Whole-process CPU includes cold IWAD
import, so steady-state conclusions use late timing/FPS rather than
interpreting that total as purely gameplay cost.

This remains a private integration candidate while native CPU work is
investigated. A new instruction-frequency probe found95.23% of generic
decoder calls in the main FrameDone wait loop and weapon updater; that
is instruction frequency, not whole-process CPU-time share. Details and
guardrails for a larger execution-path change are in NATIVE_CPU_NEXT.md.
