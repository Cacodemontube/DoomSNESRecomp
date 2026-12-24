# Target feedback

On2026-12-17,the user reported that their friend now has the game running
at60FPS,and explicitly identified Palette-r6 when asked which build.
That is target-user feedback supporting the Ryzen goal. No new diagnostic
CSV,renderer/settings list or test duration accompanies the statement,so
those details and sustained frame-time behavior remain unverified.

The named published diagnostic is
DoomSNESRecomp-SingleView-Research8-Palette-r6-20261216-Windows-x64.zip,
SHA256 db2e6a4ff4f52a7a4b6938edab4af7f81a8bf843ee2718c830fbf1aa73d90354.
The ZIP is hash-verified and preserved as the comparison/rollback build.
The user's statement names the version;it does not independently supply
the executable or archive hash from their friend's machine.

The last detailed VAIO evidence remains report22(CPU-r3,47.170 presented
FPS). It is not a Palette-r6 VAIO result. Continue the separate raster
optimization experiment without treating the whole goal as complete.

17 December follow-up: user reports occasional58-59FPS in complex scenes on Palette-r6. This is near60,not evidence of a permanently locked60. No new raw cadence report/map/settings supplied for those dips. An async map/settings question remains unanswered. Launcher-r7 retains the same engine while addressing input defaults and report22 launcher context failure.

18 December update: reports26 and27 supersede report22 as the latest detailed
VAIO evidence. Both identify the i3 M370 / Mobility Radeon HD5470, Windows
build7600 and executable SHA256
6d86fde4c5b36d0837518635425f0bb61cecfcb14dc9fe5a3a672470c19a2034.
Report27 records14495 Direct3D presentation calls, all S_OK; no busy,
occluded or failed returns. Requested settings are VSync1, FPS120,
interpolation1, 16:9 and resolution scale2. API acceptance is not monitor
delivery. The scene analysis in
optimization-work/research8/report26-27-analysis/report27.json records
58.38 composed pictures/s in scene00589ed4, 55.24 in00500000 and55.38
in00520000. Corresponding native costs are7.36,7.93 and7.81ms/field,
with4.25,5.11 and5.31ms composition costs. Whole-session stderr profiles
report7.604ms guest and4.847ms composition means. There is still CPU
headroom to recover; this is not evidence that the full VAIO goal is done.
