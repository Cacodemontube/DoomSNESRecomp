# Report19: Research4 on the VAIO (2026-12-15)

Executable SHA6b0ba3c8... identifies the delivered Research4 CPU build.
Same Windows7 build7600, Core i3 M370, Radeon HD5470 and graphics settings
as report18: legacy Direct3D, VSync1, 59Hz reported refresh, 16:9,2x,
interpolation requested120, modern controls, infighting/crosshair on,
rotations off. This is a VAIO result, not a Ryzen result.

## Observed comparison

Report18 Research3 -> report19 Research4 late-window measurements:
- Presented pictures17.846 ->22.823/s (+27.9%).
- Native fields59.686 ->60.101/s.
- Native guest wall time (includes waits)10.086 ->9.228ms/field (-8.5%).
- Capture2.603 ->2.481ms/field.
- Composition9.117 ->8.815ms/picture.
- Added audio underflows24 ->0; missing samples2621 ->0.
- Mean input-event batch to composition56.116 ->47.205ms (-15.9%).
- Opening-scene gap p95 100.375 ->67.486ms.

Research4 still has one cumulative startup underflow/98 missing frames;
zero added late-window errors does not mean zero errors over the session.
Input-event to composition is not physical input-to-photon latency.
Native console fields at60Hz do not imply60 newly rendered pictures.

172 common camera buckets (128-unit XY,64-unit Z,4096-angle bins, same
scene/scale/aspect,at least3samples in each report), equal weight per bucket:
composition10.352 ->10.230ms; completed-picture gap59.911 ->49.164ms.
Actor states,routes and sampling are uncontrolled. This supports an actual
CPU improvement while preserving render cost, but does not establish a
controlled27.9% gain or predict the Ryzen's performance.

There are zero single-view fallbacks in both reports and no renderer
failures in the summaries. Geometry work remains about4.210ms/job;
host raster3.316ms/call. Dominant native work and capture together consume
11.709ms of a16.639ms field, leaving less than5ms before rendering. The
VAIO remains CPU constrained at these quality settings. There is still
substantial work before a60-picture/s claim would be justified.

## Validation follow-up

The two previously failing bridge journal assertions were caused by the
restricted test environment's default capture destination. Initializing
capture explicitly and setting SNESRECOMP_TIER2_MANIFEST to a writable
workspace path makes all191/191 checks pass, including the native
initialized-history optimization and the new ring-wrap cases. See
optimization-work/report18/qring-final-writable-bridge-tests.log.
No runtime code or delivered Research4 binary changed for this test fix.

Keep Research4 as the current hardware-validated candidate. Actual Ryzen
Research4 feedback, owner pacing and original sky-scene acceptance remain
unverified. Raw reproducible comparison is in
optimization-work/report19/analyze_reports.py and comparison.json.

## Follow-up execution-history experiment (private)

Normal interpreter execution maintains a recent-instruction ring and a
control-transfer ring. A private override can disable those debugger-only
writes, while trace builds and normal source builds retain history by
default. The previous instruction PC must remain unconditional: stable
poll recognition depends on it. Tests caught that coupling in an initial
private attempt; the incorrect attempts were stopped and excluded.

The corrected candidate passes182/182 checks with history off and192/192
with history on (the extra checks validate recorded edges). The normal
default policy passes191/191. All60 established native-state files match
with history off. Diagnostic performance reporting remains independent.

Same-binary, alternating local software/no-VSync comparisons:
- On108.581pictures/s,17.766processCPU seconds; off100.170,14.688seconds.
- Reverse off100.180,13.906seconds; on101.048,15.047seconds.
All measured late windows add zero audio errors. This is not a delivered
FPS improvement: fewer pictures also save render CPU, so total process
CPU reduction cannot all be attributed to tracing. Timing and audio pacing
need further analysis before accepting this optimization for distribution.

Research4 remains the delivered candidate and is unchanged. Current source
retains the established history default; the private build uses
SNESRECOMP_INTERP_HISTORY_DEFAULT=0, with explicit runtime override
SNESRECOMP_INTERP_HISTORY=0/1 for comparison. No Research5 is released.

## Audio backpressure follow-up

Append audio_backpressure_ms to timing.csv, retaining all prior columns and
ordering. Reuse the already measured producer wait duration; aggregate
between pictures like the other stage timings. There is no new per-frame
file I/O or change to audio scheduling. The observer matches all60 native
state files; every measured wait is a nonnegative subset of accumulated
guest+raster wall time. See audio-observer-verification.json.

In the local observer runs, producer waiting accounts for about36% of
native-stage wall time (about2.49ms/field); native-stage time excluding that
wait is about4.42ms/field in both history modes. This is still wall service
time, not direct CPU time: preemption/other lock waits can remain. Earlier
references to normalized native CPU work should be read with this limit.

The SDL3 path does not forward config.audio_samples to the device buffer
hint, unlike SDL2. An environment-only512-frame device-buffer experiment
raises local output to116.379pictures/s but adds audio underruns. Do not
ship that tuning as a proven improvement. The dummy audio backend uses
integer io_delay=(sample_frames*1000)/frequency, then SDL_Delay; changing
quantum changes rounding bias. Its results cannot establish real audio
device stability. Physical-clock or target-hardware testing is needed.

No new distribution was created. Archive the unaccepted history experiment
and restore the active interpreter to the exact Research4 source. Active
bridge tests pass191/191 with a writable capture manifest. Retain the
passive wait-timing column for a future diagnostic build. Research4 ZIP
and its audio settings remain unchanged.

## Real-device validation of the local test method

SDL directly enumerated a Realtek WASAPI playback device. Private copies
of config.ini set Sound.Volume=0; shared output runs silently through the
real device clock. No system-wide audio setting is changed.

Same observer executable, software, VSync off, four logical processors:
- Default audio buffer/history on:114.602pictures/s;zero added audio errors.
- Requested512 frames/history on:115.421;zero added audio errors.
- Default buffer/history off:113.998;zero added audio errors.
- Repeat default buffer/history on:114.956;zero added audio errors.
All measured native fields run about60.05..60.06/s. Producer backpressure
is zero in each measured real-device window. The36% producer wait found
earlier describes the dummy backend, not this Realtek device or the VAIO.

These real-device tests do not support shipping the history change or
a new buffer default as an FPS optimization. They also show that dummy
audio cannot substitute for physical-clock audio pacing validation.
Research4 remains unchanged; source retains its existing interpreter.

## Larger native CPU opportunity to investigate

The active generated/bank00_v2.c has no compiled functions. Its dispatch
table contains a single NULL IRQ row. recomp/symbols.toml explicitly
marks reset/NMI emit=false, so current native CPU execution is effectively
interpreted. Safe partial ahead-of-time promotion may offer a larger CPU
reduction. Investigate with runtime coverage, byte guards, beam-clock and
full native-state comparisons in an isolated generated directory. Runtime
observations alone do not authorize a promotion; the framework's analyzer
must prove each exact register-width variant safe. Do not modify the
working generation configs or enable unverified AOT in a public build.

## Native CPU coverage and isolated AOT qualification

A bounded coverage run on real WASAPI (silent mixer) captured19346174
interpreted instructions and69877849 guest cycles.47 RAM routine snapshots
were captured;23 pass preliminary bounded decoding and the native analyzer
accepts23 exact RAM leaf variants. These are analysis results, not approval
to execute them. The hot7E29EC coroutine has indirect control flow, so it
is not automatically promotable. It is called405798 times from7E2062 in
fields868..2101. WRAM accounts for about62.7% of recorded guest cycles;
this is not host CPU-time attribution.

One ROM routine3FE186 M0X0 also passes analysis. Its isolated binary probe
confirms actual compiled execution. Native comparison fails:30/60 memory
component files match, only3/12 clock/beam metadata files match, and native
register/framebuffer differences occur. Reject for release. Its calls occur
only in loading fields5..847, so it is not the gameplay FPS optimization
being sought. AOT analysis approval proves neither exact beam timing nor
replay equivalence. No public binary or generation input was changed.

Verification scope correction: the60 .bin comparisons used throughout are
five native-memory component files (WRAM,SRAM,VRAM,CGRAM,OAM) at12 scripted
checkpoints. They are not60 independent complete machine states. New AOT
qualification additionally compares clock/beam metadata, PPU/GSU registers
and native framebuffers. Full CPU/APU equivalence would require additional
state capture and is not claimed.

All experimental generated C/configs and ROM-derived RAM snapshots stay
private under optimization-work/report19. Canonical recomp configs and the
active generated tree remain unchanged. The next candidate should target
host bookkeeping cost while preserving native instruction sequencing and
cycle timing, rather than force an AOT path that diverged.

## Scheduler-history search experiments

A scalar PC-first comparison passes191 bridge checks and matches all60
native-memory component files,12 clock/beam metadata files,24 PPU/GSU
register files and12 native framebuffers. Real-WASAPI capacity comparisons
are108.717reference ->112.193candidate, then116.040candidate ->117.233
reference. The gain does not repeat; do not claim a proven FPS improvement.

A compact parallel-PC array can prefilter a fully initialized64-slot history
with baseline SSE2 (portable scalar fallback), then retain original slot
ordering and full-state checks. It avoids uninitialized loads by using the
vector path only when every valid bit is set. This also passes191 bridge
checks and all108 component/metadata/framebuffer comparisons. Its local
result117.479 vs116.639reference is too small to establish a useful gain.
Archive both experiments; restore the active interpreter to Research4.

Native GSU job-log windows show it active for about73..89% of guest clock
time in these E1M1 scenes. Guest-clock occupancy is not host CPU time, but
reminds us the guest stage includes coprocessor execution: attributed guest
CPU instruction counts cannot identify the host bottleneck alone. Next
profiling should distinguish native SuperFX execution from CPU interpreter
bookkeeping and private geometry work. No new distribution is accepted.

## Main-thread sampling and opaque software textures

A private main-thread sampler collected1927 samples with zero context-read
errors on silent WASAPI output. Of479 presentation-phase samples,183 land
in SDL_Blit_ARGB8888_XRGB8888_Scale. Native guest samples also identify
superfx_sync (87/327) and its instruction implementation (45/327).
Sampling briefly suspends the main thread and is not an FPS benchmark;
addresses outside the executable include runtime/driver/wait code and
cannot all be classified as idle. Raster-worker CPU time is not sampled.

The final SNES texture is opaque and already uses SDL_BLENDMODE_NONE.
A private software-only XRGB texture candidate avoids alpha-format
conversion without changing pixel layout, geometry or guest timing.
software_format_probe.c checks nearest/linear filtering, source crops,
destination clipping and unscaled drawing with mixed source alpha bytes.
All7395840 displayed RGB pixel comparisons match. Six alternating trials
per filtering mode show a repeatable isolated scaling improvement; actual
gameplay qualification remains necessary. The current source switch is
compile-time, disabled in normal builds; no public artifact is replaced.

The first candidate gameplay check matches60/60 native-memory component
files at12 checkpoints,12/12 clock/beam records,24/24 PPU/GSU register
records and12/12 native framebuffers. This is not a full CPU/APU state proof.
That run adds2 audio underruns; subsequent dump-free alternating capacity
comparisons must determine whether this is repeatable before acceptance.

Four subsequent dump-free real-WASAPI gameplay runs, in reference/candidate
then candidate/reference order, all add zero audio underruns, missing frames
or dropped audible samples. Pair A:115.549 ->116.150 pictures/s;
presentation0.805 ->0.591ms. Pair B:114.239 ->117.837 pictures/s;
presentation0.898 ->0.569ms. The software-presentation cost reduction
repeats; overall throughput improves only0.5% and3.1%, respectively, on
this machine. It is not a major whole-game optimization or evidence of
improvement in the VAIO's Direct3D backend. The two underruns in the
dump-enabled run are not causally attributed to either texture format.

Keep this qualified private software-only candidate for a separately
versioned combined build; do not overwrite Research4 or enable a GPU
texture-format change without separate validation. The normal-build switch
remains disabled for now. Next investigate native SuperFX execution
overhead, another concrete hotspot in the sampled gameplay.

## Native SuperFX journal and idle-clock experiments

Skipping the debugger's last256-instruction journal passes65536 all-opcode
complete-state/RAM comparisons against the original step oracle with
history disabled. Counting and execution remain intact. The gameplay run
matches60 memory components,12 clock/beam records,24 PPU/GSU records and
12 native framebuffers, but adds1 audio underrun while dumping state.

Private object paths initially missed the frozen GSU compiler profile.
Those non-profiled capacity results do not qualify a release candidate.
Both variants were subsequently trained on the same gameplay route with
isolated profile-generation builds; profile-use builds emit no missing-data
or coverage-mismatch warnings. Training runs are not performance evidence.
Four profile-use capacity runs, reference/candidate then candidate/reference,
produce117.246/116.758 and117.723/117.595 pictures/s. All add zero audio
errors. Whole-run CPU seconds are14.031/14.156 and14.281/13.406,
respectively. These do not establish a repeatable gain. Archive this
experiment and restore native instruction history in the active source.

Address-level inspection of the original sampler also places multiple
samples on journal stores, illustrating why a sampled hotspot alone does
not establish whole-game improvement. The next candidate batches only
idle6-clock quanta with no pending ROM/RAM transfers or presentation or
widescreen replay. It retains the original two-million-quantum cap and
never combines pending read/write completions. All4268 complete-state/RAM
clock-loop cases match, including cap boundaries, negative credit, clock
rewind, active execution, overlapping pending transfers and pending
presentation callbacks. PC-hook/save/load and replay-history tests pass.
The switch remains private and disabled in normal builds pending gameplay
qualification with separately trained compiler profiles.

Idle batching's profile-use gameplay check matches all108 sampled memory,
clock/beam, PPU/GSU and native-framebuffer files. It adds2 audio underruns
while dumping state; this does not establish a texture/core regression.
All four subsequent dump-free240-FPS capacity comparisons add zero audio
errors. Raising the test request removes the previous120-FPS ceiling;
normal user settings are unchanged. Reference/candidate pictures/s:
196.883/198.679 then199.141/200.955, a repeatable0.91% local gain.
Whole-process CPU seconds:20.047/19.422 then20.313/19.141,
reductions3.1% and5.8%. Keep this small, exact idle-clock optimization for
a combined private candidate; do not infer60FPS on actual target hardware.

A separate private opcode-dispatch candidate replaces the general
decoder's sequential top-level tests with explicit switch cases. All40
disjoint original instruction bodies remain intact and cover all256
opcodes. A saved original decoder plus the original fetch/retire step
forms the oracle:131072 complete-state/RAM/trace cases match, spanning
every opcode, four ALT states, both B states, source/destination registers
0/5/10/15, both history modes and both clock speeds. This candidate keeps
ordinary instruction history and does not include idle batching yet.
Fresh-profile gameplay qualification is still required before acceptance.

The profile-use switch candidate subsequently matches all108 sampled
native-memory, clock/beam, PPU/GSU and framebuffer files. Dump-enabled
validation adds2 audio underruns, so throughput/audio qualification uses
separate dump-free alternating comparisons. No full CPU/APU state proof is
claimed and no switch candidate has been packaged yet.

For next-build provenance, the exact frozen Research4 host source was
reconstructed from the retained Research2 snapshot plus only the accepted
pacing diff hunks. Its SHA256 is
e97fbafb9e8c1d2229d767e40c26be272c234031201c330b4840480e38727904,
matching the actual Research4 SOURCE_REVISIONS manifest. The private
host_main-next-build.c adds only passive audio-wait reporting and the
software-only opaque texture switch. It excludes unrelated preview edits
and sampler markers. This permits controlled next-build linking without
replacing the user's current development source or executable.

## Research5 diagnostic artifact and acceptance limits

Distinct comparison ZIP:
dist/DoomSNESRecomp-SingleView-Research5-CPU-20261215-Windows-x64.zip
SHA256 a07066cc4fd097b29d14c4558d10977393e900670fae1d6a0506980dc5d2cf60.
Executable SHA256
9e05fbc39f3c34e52e7bcc173eaef5654a064538487668c524648d090d0f476d.
The43-file GUI x64 package includes no supplied ROM/WAD/save or private
compiler artifacts. Research4 ZIP and the main development EXE hashes
remain unchanged. The inherited renderer objects preserve the existing
geometry/sky implementation. The journal and opcode-switch experiments
are excluded; idle batching, software opaque textures and passive audio
wait reporting are included.

Exact Research5 binary matches all108 sampled native component/metadata/
framebuffer files. The first Direct3D11/VSync/WASAPI acceptance run records
one late underrun and198 missing samples during a multi-stage stall;
audio_backpressure_ms is zero around it. Preserve this failed run at
research5-packaged-test. A separately extracted exact Research4 control
and exact Research5 repeat pass with103 identical native endpoints,
roughly60 displayed pictures/s and zero added audio errors. A further
Research5 run restricted to two logical CPUs passes the same checks at
59.996 pictures/s. Diagnostic report ZIPs and FPS-counter checks pass.
The initial stall's cause remains unproven; hidden-window presentation
timestamps do not prove physical scanout or owner-visible smoothness.

Final software240-FPS capacity pairs compare the actual Research4 and
Research5 executables, not just component candidates. Pair A:
195.194 ->192.071 pictures/s (-1.6%). Reverse pair B:
187.842 ->192.083 (+2.3%). All four add zero audio errors. Software
presentation time falls0.781 ->0.610ms and0.829 ->0.613ms (22..26%),
but there is no repeatable overall FPS improvement in these final pairs.
Do not recommend Research5 as a proven general speed upgrade. It is a
separate diagnostic comparison build, with Research4 retained as the
stable baseline. Fresh compiler-profile weighting and host scheduling
remain possible influences, not established causes of these differences.

The active GSU source is restored byte-for-byte to frozen Research4, so
private preprocessing branches do not invalidate the development cache's
old compiler profile. The canonical host retains passive audio wait and
prior user edits; private sampler/texture scaffolding is removed. Frozen
private source copies and linked objects retain Research5 reproducibility.
Actual Ryzen comparison, owner-visible pacing and lowered-sky acceptance
remain unverified. The overall optimization goal stays active.
