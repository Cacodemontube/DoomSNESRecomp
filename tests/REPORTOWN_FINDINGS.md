# Reportown: synchronized presentation pacing (2026-12-15)

The report is from the owner's i7-10700 / RTX 2060 SUPER, 60 Hz,
D3D11/VSync, widescreen 2x interpolation setup. Its executable matches the
frozen Research2 distribution. This is not a new Ryzen report.

## Finding

The counter is arithmetically correct as an average, but that average hides
uneven spacing. Late-window native fields run at 60.093/s and presentations
at 59.973/s. Near the opening gameplay section, completed-presentation
intervals alternate around 25 ms and 8 ms; short catches can repeat a pose.
Cadence.csv timestamps composition before swap; timing.csv present_seconds
is measured after presentation returns. Neither measures physical scanout.
No reportown video was supplied or viewed.

A VSync wait was included in the scene-cost prediction, even though its
length depends on refresh phase. Together with a strict next-native-field
admission cutoff this can defer an affordable interpolated picture, then
produce a short catch-up interval. Credit observations also show denial
with a full render budget and only a few milliseconds of deadline slack.

## Research3 change

Separate the CPU picture estimate from full synchronization wait. Keep
actual budget charging, including synchronization that delays native work.
For synchronized interpolated pictures only, permit predicted CPU work to
cross the upcoming deadline by at most one quarter of a native field
(about 4.16 ms), only when native work is not already due. Native priority,
catch-up, overload throttling and the unsynchronized admission path remain.
Append budget/estimate/deadline/sync observations to timing.csv and include
first-scene gap percentiles and variation in report.txt.

## Validation and limits

An estimate-only experiment did not improve pacing and was not sufficient.
Repeated scripted hidden D3D11/VSync comparisons with the bounded grace:
control gap p95 26.141 / 22.502 ms; candidate 18.185 / 20.347 ms.
The final version measured p95 20.350 ms and p99 22.878 ms, versus the
16.667 ms ideal. This improves the pattern; it does not eliminate all judder.
Hidden-window VSync is not proof of actual monitor delivery. Different
control runs vary, so these results do not establish a universal percentage.

Host-clock tests cover eight display phases, four load profiles, missed
refreshes, overload and bounded admission. Renderer-state tests pass,
including sky occlusion, projectiles and interpolation boundaries. All 60
native-state files match the previous native control. First-scene report
statistics independently match the raw CSV. Packaged tests verify native
camera endpoints, accurate FPS arithmetic, VSync and automatic report ZIPs;
see optimization-work/reportown/*validation*.json for exact results.

The renderer, sky clipping, single-view geometry and GSU interpreter sources
hash-identically to Research2. Research2 and older distributions remain
unchanged. Main development build is not replaced. Research3 is a separate
Windows x64 diagnostic archive; real owner and Ryzen retests remain needed.
