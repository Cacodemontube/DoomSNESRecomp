# Background geometry research after r4

Status: an opt-in prototype now exists in `doom_async_triplet.inc`. Building
it now requires `DOOM_TRIPLET_RESEARCH=ON` before the environment opt-in;
normal distributable builds compile it out. Replay probes still include it.
It has not been promoted into a distribution. Timing
and motion-quality results below do not establish a target-PC improvement.

R4 remains the current shareable diagnostic. Report 14 now tests it; see
`REPORT14_FINDINGS.md`. Its local improvement is verified, but a locked picture rate on the
Ryzen PC is not established, so the active optimization goal is incomplete.

## Why investigate overlap

The current widescreen/high-resolution renderer joins all three geometry
jobs before native simulation can continue. Report 13's slowest ten-second
window spends about 18.8 ms composing each picture while console work also
needs time. Scheduling independent geometry work alongside native execution
may improve delivery beyond the measured interpreter gain. This is a
hypothesis requiring real gameplay measurements, not a projected FPS result.

The existing background pipeline explicitly supports only one original-size
view. Merely removing its widescreen/high-resolution gates is incorrect:
publication currently clears the side-camera scenes, and a single result
does not constitute a complete panoramic world. The native/previous endpoint
policy and scene-generation checks also differ from synchronous presentation.

## First ownership gate: passed

`doom_renderer_replay_probe --isolation` now exercises four camera directions
and four interpolation fractions: twelve complete private views in total.
For each triplet it builds serial references, freezes ROM and both RAM
endpoints, and starts three real worker threads behind a semaphore. Live
counterpart RAM and ROM are deliberately invalidated before releasing the
workers; live RAM continues changing while they execute. After joining all
workers, the live inputs are restored.

Every result matches serial instruction counts, complete private RAM,
pixel/mask/message buffers and the entire geometry scene metadata. The
original snapshot and native endpoints remain unchanged after restoration.
The test uses native sprite metadata, as the existing background path does;
rotation adaptation belongs to host publication. It does not yet test
publication, a simulated native thread, timing, cancellation or enabled
rotation adaptation.

Command (local owned ROM and retained native fixture):

```powershell
build-diagnostic-special/doom_renderer_replay_probe.exe 'Doom (USA).sfc' build-evidence/report12-performance-20261210/scene1600.rpl --isolation
```

That first gate was test-only. The subsequent prototype changes are described
below; the r2/r3/r4 ZIPs and main development executable remain unchanged.
No new distribution has been created.

## Prototype implementation and gates now exercised

The opt-in path (`DOOM_ASYNC_TRIPLET=1`) is restricted to single-player,
widescreen, interpolated high-resolution worlds. Three private geometry
workers have separate resources from the raster workers. Native palettes,
HUD and audio still belong to their original host/native paths. Raster work
uses the host thread while geometry jobs are in flight to avoid using the
same worker pool concurrently.

A synchronous bootstrap seeds the first complete view. Each later request
freezes ROM, both native endpoints, camera pose and interpolation fraction.
All three results must complete and pass epoch/generation eligibility before
any is published. Reset and configuration changes join owners before freeing
their inputs. Optional per-job serial verification compares full private RAM,
instruction counts, masks, messages and active geometry/sprite metadata.

Lifecycle probe (`--triplet`, with DOOM_TRIPLET_VERIFY=1) passes warmup,
publication held until the last camera, epoch rejection, shutdown with a held
worker, partial worker creation failure, a forced timeout/cooldown and
deliberate mismatch rejection before publication. Its mismatch log is an
intentional fault injection, not a passing gameplay mismatch. A repeated-job
test caught retained optional sprite fields in reused output slots; the
prototype now initializes those fields for every request. Existing normal
renderer algorithms were not changed to conceal the difference.

Real scripted verification on the development PC accepted 248 triplets with
serial checks enabled and no mismatch log or continuing audio failure.
Sixty native state dumps match r4 byte-for-byte. The existing renderer state,
host clock, GSU dispatch and replay-history tests also pass.

## Why the first FPS increase is not sufficient

The first four-logical-CPU software test increased late-window composed
pictures from 72.73/s to 78.04/s, but moving-window distinct camera changes
were 57.33/s versus 56.53/s. Median request-to-composition pose age was
18.855 ms, with p95 29.384 ms. Higher presentation counts alone would overstate
the benefit, so the prototype remains disabled.

A second batch removed developer disk dumps from the route, since exporting
snapshots can itself produce large age spikes. All runs used the same binary,
ROM, controls/settings and affinity mask 15. These are local i7-10700 results,
not an emulation of Ryzen IPC/cache behavior or measurements on the target PC.

| Variant | Late pictures/s | Moving camera changes/s | Position error p95, units | Yaw error p95, degrees |
| --- | ---: | ---: | ---: | ---: |
| Synchronous control | 76.10 | 58.69 | Not recorded | Not recorded |
| Plain background triplets | 83.67 | 60.40 | 6.0 | 2.812 |
| Background with bounded interpolation lead | 82.85 | 54.64 | 3.0 | 1.406 |

Console progress remains about 60 fields/s and all three runs add zero audio
underflows/missing/dropped samples in the measured window. Camera changes use
fields 1415..1744; the late picture summary uses 1400..1900. Different windows
must not be treated as the same FPS metric. These preliminary comparisons
show a motion/latency tradeoff rather than a release-ready improvement.

`DOOM_TRIPLET_LEAD=1` is a second research opt-in. It uses observed pipeline
delay to choose a later interpolation point inside already captured native
endpoints, with a 25 ms estimate cap and a monotonic same-generation fraction
guard. It does not extrapolate or advance native simulation. The lead probe
passes nine complete private views, shared fractions/cameras, endpoint clamps,
serial equivalence and monotonic request checks. It reduces position error in
the sample but also produces more held camera poses near native endpoints.
It has not been accepted as a solution to movement smoothness or input delay.

Diagnostic cadence now records whether a composed world used this pipeline,
request age, interpolation lead, and position/yaw differences from the desired
pose. These are presentation measurements, not physical monitor delivery or
end-to-end input latency. The original columns remain available.

Compact results and reproduction helpers are under
`optimization-work/report13`, including `triplet-lead-comparison.json`.

## Remaining implementation and acceptance gates

### Direct3D11 VSync follow-up and promotion decision

Three hidden-window Direct3D11 runs used actual VSync=1, 2x resolution,
normal audio, the same no-dump route and four-logical-CPU affinity. In the
moving window, synchronous control composed 57.36 pictures/s with 54.80
camera changes/s; plain background rendering composed 59.06 with 55.78
camera changes/s; bounded lead composed 59.00 with 53.54 camera changes/s.
Plain background request age was 19.59 ms median and 32.72 ms p95, with
position error p95 6 units and yaw error p95 2.812 degrees. Bounded lead
reduced those errors to 3 units and 1.055 degrees but reduced distinct
camera changes below control. No serial-verification mismatch was logged.
Raw measurements are in `triplet-vsync-comparison.json` under the research
directory. Request age is not a measured input-latency delta against control.

Decision: do not promote either background variant. The small camera-cadence
gain in plain mode and the endpoint holds in lead mode do not establish an
acceptable responsiveness improvement. Both remain disabled research options;
no new distribution replaces r4. These local runs are not Ryzen 2200G results.
Report 13 was the newest target report during these experiments. Report 14
has since supplied the r4 target test; `REPORT14_FINDINGS.md` records that
review and the separate r5 interpolation-clock correction. The background
pipeline still has not passed promotion gates. Keep the goal incomplete.

The ownership/publication portions of these gates have progressed as above.
Real VSync/motion-quality, rotations/mod transitions and target-PC behavior
still need acceptance; the full list remains the criterion for promotion.

1. Build an initially disabled three-view pipeline with private frozen ROM,
   endpoint RAM, working RAM and geometry outputs. Every camera in one result
   must share the same capture generation and interpolation pose. Never
   publish a partial triplet or mix center/side results from different jobs.
2. Keep geometry workers separate from the current host raster worker pool.
   The pool currently changes job types for rasterization and cannot be
   reused concurrently without synchronization. Measure a host-serial raster
   option while geometry workers are busy to avoid oversubscribing four CPUs.
3. Publish complete triplets into host-owned state only after all three
   completion signals. Private sector relinking, recovered edges, lighting,
   sprites and the matching presented camera must remain coherent. Keep the
   existing synchronous renderer as the reference and resource-failure path.
4. Validate generation/epoch invalidation, bounded stale-result age, monotonic
   camera progress, and input-to-visible-world latency. Higher picture counts
   obtained by repeatedly displaying old worlds do not satisfy the goal.
5. Test reset/shutdown, partial worker creation failures, resize, 4:3/16:9
   switching, resolution changes, pause, transitions, cartridge/mod changes,
   rotation adaptation, and deliberately delayed workers. Join owners before
   freeing their inputs; preserve native timing and current HUD/audio updates.
6. Compare native state and complete geometry with synchronous output across
   moving scenes, then measure normal-audio gameplay on four logical CPUs
   with actual VSync enabled. A private-replay isolation test alone is not
   evidence of improved whole-game frame pacing.
7. Preserve r4 until these gates pass. Target Ryzen testing remains required
   before claiming the full performance objective achieved.

Raw report 13 and the prior geometry sweep remain the evidence guiding this
work. Its scene coordinates do not contain the reporter's full native world
snapshot; exact reproduction of those states remains unverified.
