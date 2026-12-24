# Current XBAND multiplayer status

Updated 2026-10-28. This replaces the status descriptions in the historical
Research1/Research2 notes; those files remain as records of earlier work.

Current development executable: `build/DoomSNESRecomp.exe`,0.04-xband-coop21.
SHA25654BB9CB155C5FD28C8D84865391C9027F305A9D892B89571C03345F9265E06BE.
Includes currentXBAND additions plus audio/presentation phase fix fromreports8/9.
ExactdevelopmentDM/cooptransition/rotations andshortcut smoke pass. Matched
local2x/16:9software benchmark8.56->71.69presentations/sec, console~60Hz,
noaddedunderflows;12native snapshots identical. TwoCPUconstrained~61FPS.
This is local validation, not a guarantee for every machine. Existingconfig/
modsettings/64otherEXEs preserved. Developmentrollback:
`build-rollback-20261029-before-xband`. Evidence:
`build-evidence/report89-performance-20261029/FINDINGS.txt`.

Latest separate portable checkpoint (unchanged by development update):
Current playable folder: `build-xband-experiment/playable-coop20`.
Clean shareable ZIP: `dist/DoomSNESRecomp-XBAND-coop20-Windows-x64.zip`.
Version: `0.04-xband-coop20`.
Executable SHA256:
`74BA64765C2C3F66662C0BDDA4F2AFEEF19534B5E871672082DF0EC2A90BD7D4`.
ZIP SHA256:
`E29E3043C18EFB56B547233AD7908338512F83AF7C780CACA718FA520698D4E0`.
Coop19, coop18, coop17 and coop16 retained as rollbacks, main development EXE untouched.
Historical evidence below remains labeled by actual version/candidate.

## Coop20 shuffled deathmatch respawns

Both respawn paths previously chose the first clear start in fixed map order.
Shared per-death shuffled order now tries all authored DM starts, preserving
native occupancy/headroom checks; no wallclock/process RNG or newstate.
Co-op starts/physics/rendering unchanged. DM protocol revisiond0 means both
players need20. Random choices may repeat, especially with blocked starts.
Native fullsuite:64deaths use4clearstarts, duplicateworlds chooseidentically,
blocked-only case unchanged and native actor0death/respawn snapshot restores
exactly. Link suite passes. Exact20 pairednativeDM2700fields/role CRC120/240
matches/noengine-renderfault; fresh packaged shortcut2500fields normal/noSEH.
Previous19 build/ZIP preserved, main development EXE unchanged.
Evidence: `build-evidence/coop20-respawn-20261028/FINDINGS.txt` and
`build-evidence/coop20-portable-20261028`.

## Coop19 packaged checkpoint

Launcher deathmatch rounds unlimited/5/10/20, host-authenticated rules,
native exit fade -> red-text in-game vote -> fresh selected map. Native link
retained through voting/loading. Legacy Fire/same-map overlay removed.
Bot owned-gun ammo hunting, dead-target memory clearing and repeated unsafe
item-goal abandonment added; previous scouting/melee/safety retained.
Exact packaged6 candidate passes paired5frag/newmap with matching120tick CRC,
offline10frag/botvote/resumedplay, cooperative0->1 equipment/key behavior,
bothplayer movement/fire and actual rotations=1/CRC120/240match. Native full
suite includes24supplies, blocked-item abandonment, real5/10/20kill limits,
unlimited continuation and terminal snapshots. Historical candidate4 also
passes20frag/splitvote roulette; not relabeled as exact6 check.
Exact19 originalmarine+rotations mutual-view DM2700fields/role passes,
CRCs120/240match, actual rotations=1 and both captured opponents visibly
present (controlled nearby fixture, screenshots inspected). No renderfaults.
Portable clean x64GUI audit and fresh extracted co-op shortcut smoke pass.
Exact19 animatedmarine+rotations mutual DM also passes/visibleboth; all8angle
marine asset import/direction tests pass. Current19 real WebSocket/ICE/forced
TURN lobby case passes relayheld and CRC120/240/720match, normal exits.
Loopbackfixture only; no account login or separatehomeinternet claim.
No rendering/physics changes or new pickup respawn rule. Discord retained.
Main development EXE unchanged; coop18 source/playable/ZIP rollback retained.
Details: `build-evidence/coop19-round-rules-20261028/FINDINGS.txt` and
`build-evidence/coop19-portable-20261028`.

## Coop18 bot scouting, supplies and terrain safety

After user positive coop17 feedback/new bot request: co-op bounded nearby
scouting and short last-seen monster pursuit; DM closer/longer pursuit and
health/useful ammo/armour/missing-weapon priorities. Native body HP drives
medical utility (HUD can lag); no simulation health patch. Both planners
reject damaging new sectors and >24unit one-way drops; sampled movement
look-ahead slows/stops unsafe commands. Conservative, not guaranteed against
knockback/teleports/moving lifts. Native physics/rendering unchanged.

Native suite passes new14supply cases, real-portal drop/nukage rejection,
strafe direction check, scout activation and existing combat/weapon/melee
coverage. Actual6kfield moving-leader co-op has520scout updates, final gap94;
6kfieldDM has59visible/7fire/28safety stops and collected health/ammo, normal
exits/no engine/render faults. No frag asserted. Fresh packaged shortcut
2500fields normal/noSEH with scouting active. Audit/evidence:
`build-evidence/coop18-ai-20261028` and `coop18-portable-20261028`.
Respawn rules unchanged: native taken weapon still absent after~45seconds
both modes. PC classic weapon-stay vs alternateDM30second rules are distinct.
Earlier17all-map sweep/relay results are not relabeled as18coverage.

## Coop17 final multi-level relay route

Final packaged17 passes actual launcher/WebSocket/forcedTURN co-op route
native0->1->2->8->3 (secret-return),6000fields each client. Departure inventory
preserved, keys reset and MP-only allocation matched at each load; final-map
120/240/720 shared-world CRCs match, relay held, normal exits/noSEH.
Controlled native exit fixtures, not full traversal/separate home networks.
Online launcher does not capture renderer stderr; separate22-map/MapRoute
results provide renderer-failure coverage. Evidence:
`build-evidence/xband-online-20261026/coop17-final-relay-secret-return`.
Route and all-map jobs are now terminal; no pending build/test process.
No binary/package changes. Real-PC play feedback remains pending.

## Coop17 final all-map sweep

All22 native direct-boot co-op16:9 cases pass on the exact packaged17 EXE,
2400fields each/52800total. Native map, medium skill/mask, MP-only allocation,
normal exit/noSEH, renderer interval3 and active default bypass checked per
case; no engine/render faults. Aggregate and case counters:
`build-evidence/coop17-wide-map-sweep-20261028`.
Bounded startup/idle-human companion integration includes combat in some
scenes; not full traversal or subjective hardware smoothness. No binary or
package change needed. Sweep terminal exit0; do not restart. Real-PC
responsiveness/visibility feedback requested and pending.

## Coop17 final checkpoint validation

Default widescreen duplicate-draw bypass, actual viewport eligibility,
correct retail high-res guard and concurrent rotation import fix are now in
the packaged executable. Native geometry/visibility recovery, physics,
marines/options, bot improvements, difficulty and Discord login retained.
Full native suite and renderer-state tests pass. Final17 default-wide actual
MapRoute2400fields passes without engine/render faults; active bypass
verified with developer enable switch unset. Final17 actual WebSocket and
forcedTURN co-op host3/guest0 matches120/240/720 native world CRCs, holds relay,
normal exits. Local fixtures, not separate networks/account authentication.
Evidence: `build-evidence/xband-online-20261026/coop17-final-forced-relay` and
`build-evidence/xband-engine-20261023/coop17-final-default-wide-map-0`.

Clean36file archive verified x64/GUI, empty ROM selection, no ROM/WAD/imported
sprites/save/report/account; modified libjuice source/license included.
Fresh extraction shipped two-window helper passes2500fields each, medium/
six monsters, matching120/240CRC, normal exits/noSEH. Service60.036/60.020
simulations/sec is not subjective visible FPS. Packaging now excludes WAD
rotation exports. Evidence: `build-evidence/coop17-portable-20261028`.
Previous candidate-specific pixel/rotation/campaign checks support unchanged
paths but are not mislabeled as final17 runs. Broader hardware/separate-network
and full campaign traversal remain field-test limits; goal remains active.

## Latest integrated candidate: enabled rotations and campaign transition

`DoomSNESRecomp-wide-host-draw4-test.exe` SHA256
`8CCB3CB2BA32CA5FAEA4A109D1E1A53FA95A813A10C3E1A6BEF93EA987C65852`
includes import race fix and actual rotations-loaded log telemetry. Paired
script Rotations selects owned WAD in disposable resource settings, and
requires `rotations=1` on both clients. Cold application cache absent before
two-window launch; original-marine deathmatch both import/boot/play normally,
marines visible in both captured local views, bypass active, native CRCs
120/240 match, zero engine/render failures. One complete cache published;
no owned staging remains. Evidence:
`build-evidence/xband-ingame-vote-20261024/coop16-rotated-original-dm-cold`.

Animated-marine co-op+rotations also passes real exit fixture0->1, distinct
inventory carry/key reset and both actors' post-load movement/shooting,
matching post-load120/240 CRCs, rotations loaded, bypass active, normal exits.
Evidence: `coop16-rotated-coop-transition` in same parent. Local controlled
fixtures, not full traversal/separate networks/every sprite angle visually.
Original map/pose mapping tests remain separate evidence.
Still experimental version16/name distinguishes it from current package.
Next promote to separately versioned candidate and final regression/relay/
clean packaging. Keep coop16 rollback; exclude WAD/imported sprite caches.

## Earlier source rotation-import race regression

A fresh two-process rotation import reproduced an actual failure: one process
exited1 on the other's shared `.importing` directory, other exited0.
`src/doom_rotations.cpp` now atomically claims unique staging per invocation,
publishes via rename, verifies a competing published cache before using it,
and removes only its own verified staging. Legacy unfinished imports and
existing published cache checks are preserved.16 concurrent production-import/
12pose x8direction tests across4 fresh shared caches pass; legacy sentinels
preserved and owned staging cleaned. Full XBAND rotation suite passes.
New repeatable `scripts/test_xband_rotation_import.ps1` passes8 additional
concurrent imports in a fresh harness run. Evidence:
`build-evidence/coop16-rotation-concurrent-20261028` and
`build-evidence/coop16-rotation-concurrent-harness-20261028`.
Game candidate3/package predate this source fix. Candidate4 integration and
campaign-transition evidence above supersede the earlier pending gate.

## Experimental bypass: connected mutual visibility

Latest viewport-hardened candidate passes native in-game voting/boot and
local two-client2700field cases with active16:9 bypass in both views:
co-op animated marines and deathmatch original sprite mode. Shared world
CRC120/240 matches,14/14 multiplayer allocations, normal exits, zero engine
or renderer failures. Each peer's final frame2000 was visually inspected:
opponent marine visible; deathmatch FRGS/red-number HUD present. Controlled
mutual-view spawn fixture, not ordinary spawn/traversal or animation-motion
proof. Both bypass counters active. Evidence:
`build-evidence/xband-ingame-vote-20261024/coop16-wide-bypass-mutual-coop`
and `coop16-wide-bypass-mutual-dm-original`.
Paired script now selects/records MarineSprites and rejects renderer failure
logs. Earlier co-op run separately audited under the same renderer assertion.
No new package or sprite behavior change; separate-network testing and
remaining scene/effect/rotation/transition gates still apply.

## Experimental viewport hardening and 2x/original-aspect checks

Newest candidate `DoomSNESRecomp-wide-host-draw3-test.exe` SHA256
`DA6D46450421848F53383FBEDAD0D9BE7734BD7D4D42A26AD79E0F7CE21D4805`
passes actual RenderViews wide status into center/side/fallback jobs; saved
widescreen preference alone no longer enables low-res bypass. Async defaults
to false. This hardens transient width256 frames before promotion.

Two2400-field Hangar/co-op2x original-aspect MapRoute runs compare native-draw
oracle vs active bypass:401 final presentation CRC/luma/frame/alpha records
1100..1500 agree; six64KiB native SRAM snapshots agree byte-for-byte.
Counters prove oracle1080/0, active1080/1080 bypassed. No engine/render faults,
normal exits, actual automap and turning verifiers pass. Separate original
4:3 scale1 native6 combat passes2400fields/444visible/135fire, with every
sampled bypass count0 despite the experimental wide knob being on.
Whitebox renderer state test rebuilt/passed after change.
Evidence: `build-evidence/coop16-highres-parity-20261028` and referenced cases.
Still experimental/not packaged; remaining widescreen-new-candidate,
visual effects/rotations/network gates apply. Test script now supports explicit
OriginalAspect and ResolutionScale fixtures and checks high-res telemetry.

## Experimental bypass: automap and turn parity

The same corrected experimental candidate passes two2400-field scripted
Hangar/co-op/16:9 runs with bypass off/on.1101 final presentation records
(fields1100..2200) have matching frame/alpha/pixel CRC/luma; six64KiB native
SRAM snapshots before/open/held/closed/resumed/turned are byte-identical.
Both MapRoute verifiers pass real map toggles and resumed native turning,
normal exits and zero engine/render failures. Active counter3240/3240,
oracle0. This scenario has no combat; previous native6 case covers that.
Evidence: `build-evidence/coop16-wide-automap-parity-20261028`.
Still experimental/not packaged. Harden wide eligibility against actual
RenderViews viewport (not just saved widescreen preference), then continue
high-res/overlay/effect/rotation/original4:3/network gates before promotion.

## Experimental widescreen duplicate-draw bypass (not packaged)

Candidate `DoomSNESRecomp-wide-host-draw2-test.exe`, SHA256
`AC78C6EA25A9F3F3A63223218A0FA9C6A363DCB1CA7456C9ACF9749BCFBD32E7`,
adds immutable widescreen job identity and opt-in `DOOM_WIDE_HOST_DRAW=1`.
It extends existing high-res native-world draw bypass, retaining all
BSP/BUILD/geometry recovery, common sprites and native miscellaneous tasks.
A safety signature typo previously kept even the high-res bypass inactive:
retail MiscA byte5 is0d, code expected0e. Corrected guard now verifies the
real bytes. **High-res also changes under this correction and needs testing
before a release.** Widescreen experiment remains opt-in; package untouched.

Active test proves6120/6120 jobs bypassed.2400field native6/medium/16:9
co-op combat: zero engine/render faults, normal exit.12 final frames at
1800..1811 match native-draw oracle byte-for-byte; native WRAM2100 identical.
Replay20.712->13.154ms mean (~36.5% lower); uncapped dummy throughput
39.585->54.061simulations/sec, single local runs, not general visible FPS.
Evidence/comparison/remaining gates:
`build-evidence/coop16-wide-host-draw2-build-20261028`.
First candidate comparison was inactive due guard mismatch and is explicitly
inconclusive. Need broader visual/overlay/high-res/network checks before
promotion to a new default playable package.

## Coop16 detailed native replay profile

Separate compile-only profiling candidate (`5354EAA1...A0BF`) passed the
same2400-field native6/medium/16:9 combat scenario, zero engine/render
failures. Existing per-job timers isolate native build/draw from metadata
capture. Evidence and final cumulative means:
`build-evidence/xband-engine-20261023/coop16-replay-detail-combat-medium-map-5`.
Build and drawing dominate; metadata/decode are minor. Jobs overlap, so
these means must not be added as host frame wall time. Source shows the
existing high-res native-draw bypass excludes widescreen scale1, although
that mode also rasterizes the complete merged world. Investigate extending
that bypass with pixel/overlay equivalence checks; preserve all visibility
and geometry work. No optimization implemented or package replaced yet.
`DOOM_REPLAY_PROFILE` restored OFF in development CMake cache.

## Coop16 isolated replay timing probe

Separate instrumentation-only candidate `DoomSNESRecomp-render-phase-test.exe`
(SHA256 `DD7B6538030882C43033AB711616D569C9F0444B3D628E228D4313E33D490DDD`)
passed2400-field native6/difficulty2/16:9 combat:444 visible updates,
135fire,245following, normal exit and zero engine/renderer faults. Opt-in
`DOOM_RENDER_PHASE_TIMING=1` separates RenderViews inclusive of worker joins
from DrawResolution. Final cumulative timings/limitations are in
`build-evidence/xband-engine-20261023/coop16-phase-combat-medium-map-5`.
Replay is the dominant stage, raster substantially smaller. Next isolate
BSP/build/metadata within replay before optimizing. Direct renderer-state
test also passes; CTest has no registered tests in this configuration.
Current packaged coop16/main development EXE untouched.

## Coop16 combat performance investigation

A second combat run with host phase timing passed3600 fields,1100 bot
updates/560 visible/142 firing, no engine or renderer failure. Local dummy
uncapped throughput49.533 simulations/sec is below60; smoothness remains
unproven. Profile120..3600: guest5.033ms, raster-capture0.776ms,
composition14.599ms, upload-present0.338ms mean. Composition dominates and
includes private replay/worker waits and overlays, so this evidence does
not justify changing native physics, bot rules or visibility. Isolate that
stage next. Gameplay-only analysis/raw CSV:
`build-evidence/coop16-combat-profile-20261028`.
Current playable EXE/package unchanged.

## Coop16 native co-op combat integration

Final coop16 passed6000 fields on selectable5/native6 with difficulty2,
83 monsters,8/8 multiplayer-only allocations and explicit16:9. This uses
native direct boot, an idle human and ordinary bot inputs, without scene
placement/cheats. Bot totals:1900 updates,661 visible,156 fire,1032 routing,
1228 following,1 Use,1182 escort,29 yield. Both players take damage and the
bot spends ammunition. Normal exit, no SEH/engine faults; renderer telemetry
shows zero failures. Evidence:
`build-evidence/xband-engine-20261023/coop16-native-combat-medium-map-5`.
This is a bounded combat scenario, not a confirmed kill/full traversal test.
Uncapped headless service measured47.594 simulations/sec; it is not visible
FPS or normal paced hardware performance. Offline verifier now rejects
renderer failures in every scenario, rather than automap cases alone.
Playable executable/package unchanged.

## Coop16 additional projectile boundary regression

`build-evidence/coop16-projectile-capacity-20261028/all-weapons.log` records
another full native suite pass. Synthetic inert, non-solid linked filler
records occupy98/99/100 moving slots. Both players hold rocket/plasma/BFG
fire for180 shared updates:18 cases across both modes and all three weapons.
At98, peak99 and ammo spending prove actual allocation (5 rockets/plasma
cells,200 BFG cells total). At99/100 all three native weapon paths refuse
allocation without spending ammo. Both actor identities and100 health
survive every update. This checks capacity refusal, not sustained crowded
NPC combat or visual performance. Only tests/evidence changed; the current
coop16 executable/package remains unchanged.

## Coop16: bot interaction, nearby positioning and co-op difficulty

User requests: reduce empty-space Use grunts from `Coop.mp4`; let the bot
stay nearby/helpful without crowding the player, with some local wandering;
add launcher co-op difficulty with harder map monster placements.

The bot no longer presses Use unconditionally every12 ticks. A read-only
native linedef query requires a usable face in front, within48 units; solid
walls block it. Open manual doors are left alone and the same interaction
has a60-tick retry delay. Native tests prove actual door opening in DM/co-op,
zero empty-space Use inputs over120 decisions, correct native exit-switch
facing, and lift/switch eligibility in decision-only linedef variants.

Following now tries rear/flank positions and sidesteps the leader's forward
lane when close. Offset targets use the existing clearance routing; native
movement/collisions still own every step. Nearby patrol adjustments have
quiet pauses; combat, pickups, close yielding and catching up take priority.
A native test uses authored co-op starts and real player approach, rather
than arbitrary placements without wall clearance:47 yield updates,240 escort
updates, maximum separation109,127 quiet input updates, always within320.
Existing native combat, pickup, fist/chainsaw and original/animated marine
tests pass. Tight/complex routes still need field testing/player assistance.

`CoopDifficulty` persists0..4, defaults to Hurt Me Plenty(2), and appears in
the launcher when Cooperative campaign is selected. It sets native GSU
SkillLevel before allocation and retains native spawn/monster/damage rules;
saved single-player skill preferences are not rewritten. Offline early
coop16 runs covered all five choices: Hangar counts4/4/6/29/29 and native
spawn masks1/1/2/4/4. The authenticated native ballot now conveys the host's
difficulty (header revision2); both players need coop16. A startup bug found
in the first candidate initialized the guest with its own preference. It was
fixed before release by applying the agreed value before native allocation.

Validation by artifact: candidate2 (`ED261BFB...`) passed native two-client
Nightmare host/easy guest, both allocated29 monsters, map0->1, distinct
inventory carry, post-load movement/fire and matching120/240 checksums.
Candidate3 (`C943B0FF...`) passed actual WebSocket/forced-TURN co-op with
host3/guest0, both native difficulty3 and83 monsters on native map8,
matching120/240/720 checksums and normal exits. Final candidate4 adds only
the offline bot patrol pause; native full suite passes and a6000-field
moving-leader app case passes (human554/bot627 cumulative movement,
final spacing192, no faults or renderer failures). These scripts are local
fixtures, not separate-home-network or subjective smoothness validation.

Final extracted package two-window helper:2500 fields each,59.823/59.842
simulation FPS, both difficulty2/six Hangar monsters, matching120/240 CRCs,
normal exits. ZIP contains the tested EXE/helper, empty ROM selection and no
ROM/save/log/account data. Earlier packages and main development EXE retained.

Coop15 baseline sweep also completed all22 configured16:9 selectable maps:
15432 companion updates,1933 visible-enemy updates,444 firing inputs,
correct native map/allocation checks and no renderer failures. This is
startup/short gameplay coverage on coop15, not a coop16 full-map playthrough.
Evidence: `coop15-wide-map-sweep-20261028`, `coop16-companion-build4-20261028`,
`xband-ingame-vote-20261024/coop16-host-nightmare-fixed`,
`xband-online-20261026/coop16-host-difficulty-turn`, and the portable evidence.

Additional coop16 capacity evidence:
`build-evidence/coop16-difficulty-capacity-20261028`. The stock ROM's22 maps
were analyzed at all three native placement masks (covering five settings)
under the retail84 moving/180 fixed initial allocation caps. Adding player2
leaves at least15 moving slots; no multiplayer-only items are dropped by
these caps. Original retail cap behavior is preserved. Actual Nightmare
Toxin Refinery and House of Pain starts completed2400 fields each with83
monsters, normal exits, no engine/renderer failures and capture interval3.
No visible combat occurred, so this is capacity/startup evidence, not a
projectile-saturation test or full-map playthrough. The coop16 ZIP is unchanged.

## Coop15 shortcut upgrade fix (same game executable)

Existing development `play-checkpoint/host` and `guest` configs retained
`DisableFrameDelay=1`. The old helper corrected only newly created profiles;
reused profiles could still run uncapped. It now migrates that retained key
on shortcut startup and preserves other preferences. Existing native launcher
profiles had the correct0 setting; no native launcher or engine change made.

Actual updated helper, two deliberately reused uncapped profiles, VSync off:
2500 fields per peer at59.872/59.884 simulation FPS, matching CRC120/240,
normal exits, no faults. VSync and unrelated custom settings were preserved.
This measures the simulation clock, not subjective visual smoothness.
The new paced ZIP contains the exact executable/helper hashes tested, an
empty ROM selection, and no ROM/save/log/account data. See the evidence above.

## Coop15: preserve local automap captures

Continuation found a boundary case in coop14's direct multiplayer snapshot
delivery: a local automap capture can precede a delayed shared 3D view.
The latter could replace the map snapshot while the local map was open.
The renderer now respects both the prepared view and local display map flag.
A regression failed on coop14 and passed with this guard, for both aspect
settings; closing the map restores normal capture. No simulation, physics,
network protocol, sprite or geometry algorithm changed from coop14.

Actual Select-input tests in co-op and DM verified native RAM map states
before/open/held/closed/resumed and a changed player angle after turning,
2400 fields, normal exits and no engine/render failures. Evidence:
`xband-engine-20261023/coop15-automap-{coop,dm}-map-0`.
`xband-ingame-vote-20261024/coop15-camera-transition` verified explicit16:9,
two native clients, map0->1, distinct inventory carry, movement and firing
after the load, matching120/240 checksums and normal exits.

Coop14's longer movement run also completed12000 fields,3710 companion
following updates, cumulative native movement2350/1849 and final spacing45,
with no engine/renderer failures and capture interval3. Evidence:
`xband-engine-20261023/coop14-long-motion-20261028-map-0`. This is a scripted
route on one map; blocked route legs and lack of combat limit its coverage.
Coop14 and earlier packages remain available as rollbacks. Separate-network
and subjective responsiveness/performance testing remain outstanding.

## Coop14: widescreen sprite seam and shared multiplayer camera delay

References inspected: `photo.png`, `Coop.mp4`, `coop2.mp4`. User confirmed
that intermittent jumpiness/unresponsiveness also affects deathmatch.

Widescreen scale1 without rotations mixed original centre sprite pixels
with reconstructed wing billboards. The complete compositor now uses the
merged common-camera sprites across the whole panoramic view, including
cache hits. Original 4:3 native sprite composition is retained. Wall/plane
raster, merged visibility, recovered edges, workers and low-detail density
are unchanged.

The shared simulation already steps native movement/collisions every3
fields. Presentation previously waited for the retail strip-transfer loop
to publish those ticks; a stationary coop13 baseline captured every5 fields.
Both modes now copy each completed tick's prepared native BSP view directly
into the private presentation snapshot. Late retail snapshots cannot rewind
it. Simulation cadence, native physics and wire protocol are unchanged.

Validation: renderer state regression covers actual sprite sampling across
both panoramic joins, cache reuse, immutable multiplayer snapshots, regular
3-field intervals, stale-hook rejection and restored single-player capture.
Native engine/session/link tests pass. Real two-process DM and co-op runs,
both 4:3 and explicit16:9, completed voting and matched world CRCs at ticks
120/240 with normal exits and no renderer failures. Both marines are visible
in widescreen captures. Evidence: `xband-ingame-vote-20261024/coop14-camera-*`.
Offline native co-op and DM bot runs completed2400 fields without faults;
DM observed35 visible combat updates and7 firing inputs. See
`xband-engine-20261023/coop14-camera-*` and
`coop-responsiveness-20261027`. These are local checks, not confirmation on
the user's or friend's hardware. Subjective smoothness still needs playtesting.

## Requested behavior and evidence

| Requirement | Implemented behavior | Authoritative evidence and limits |
|---|---|---|
| Playable deathmatch | Independent native movement, weapons, damage, scoring, respawn, two-player rematch | `xband-distance-audio-20261027/native-expanded-full.log`: native duel, death/respawn, snapshot restore, noisy link/rematch. `xband-engine-20261023/distance-audio-rematch/verified.json`: two real app processes, one-field Fire consent, synchronized rematch. |
| Original or animated marine | Launcher selection; original frontal firing pose or native standing/walking/firing/pain poses | Same native log: both opponent views rendered; all four walk frames observed for either actor; original mode remains firing-only. |
| Rotations in both sprite modes | Rotations mod supplies directional poses; original mode uses firing rotations | Same native log: 96 native pose/direction cases per view. Imported directional-frame selection remains covered by rotation tests; this is not visual QA of every custom mod. |
| Two-player co-op campaign | Retains monsters, uses co-op starts/respawns, shares keys per map, carries individual survivor inventory, advances both peers through exits | Same native log: native enemy targeting/death/respawn for both actors, inventory and noisy transition checks. `xband-ingame-vote-20261024/distance-audio-coop-secret-route/verified.json`: native11 ->17 ->12, secret switch, prepared yellow-door key, walk-over exit, inventory carry and key reset. |
| Co-op final ending | Native final-boss death and score/episode ending, then completion screen | `xband-ingame-vote-20261024/distance-audio-coop-finale`: real native boss death in a prepared combat fixture, matching terminal state on both clients, CPU map27, normal exits. This is ending/progression evidence, not an entire unassisted campaign playthrough. |
| Multiplayer-only objects/enemies | Mode-aware allocation retains map-supplied multiplayer pickups/enemies | Native allocation audits; prior `coop-map-sweep-20261027/FINDINGS.txt`: all22 map startups on coop1. Stock USA has no multiplayer-only enemy records; an earlier one-byte enemy-flag fixture verified that case. That sweep is historical, not a claim that coop12 was swept through all22 maps. |
| LAN and convenient two-window play | Launcher creates two clients and uses real SDK LAN lobby | `xband-distance-audio-20261027/actual-local-launcher/verified.json`: packaged coop11; synchronized co-op and normal exits. Subsequent coop12 changes are offline bot planning only. |
| Online setup | Lobby negotiates DM/co-op, native ballot, ICE transport, shared snapshots | Current coop12 `xband-online-20261026/coop12-online-coop/verified.json` and `coop12-online-dm/verified.json`: actual WebSocket test server and ICE, both modes matched ticks120/240/720. Co-op guest preference was deliberately deathmatch. These are loopback tests. |
| Preserve Discord login | Existing login functions and launcher integration retained | `snesrecomp/lib/recomp-net/src/auth/rnet_auth.c` and launcher auth integration. Test profiles used empty stores and RNET_TEST_NO_ACCOUNT; no real account was signed in. Retention does not constitute a new security audit; see historical `XBAND_AUTH_REVIEW.md`. |
| XBAND-style in-game voting | Native red-text art, zoom entrance/exit, equal-vote selection or lottery, intermission music and pickup/switch cues | Current online runs complete different-vote lotteries and direct native map loads. Earlier native captures establish entrance and pre-entrance flash fix; native menu/vote tests cover transitions/equal and different votes. |
| Offline companion | Follows leader, runs to catch up, fights visible monsters, uses melee without gun ammo | `coop-companion-build-20261027` and current `xband-bot-weapons-20261027/native-full.log`: routed following and real pistol/fist/chainsaw kills. Crowded decision fixture checks discovery beyond occluded neighbours. Complex/custom-map navigation is still limited. |
| Bot weapon pickups | Nearby unowned weapons, native movement/pickup, co-op leader bounds, combat priority, blocked-goal timeout | Current `xband-bot-weapons-20261027/native-full.log`: six weapon types x two modes x both actors =24 native pickup cases; no inventory/world writes by planner, other actor inventory unchanged, taken items rejected. Five item types are deliberate replacements of the stock shotgun in the test fixture. |
| Remote player sound distance | Quieter native sample variants with distance; remote sounds outside hearing range dropped; own sounds local | `xband-distance-audio-20261027/native-expanded-full.log`: actual pistol emitters for both actors plus six-effect boundary fixtures, read-only local views, snapshot roundtrip. No subjective audio-hardware listening claim. |
| Frag HUD, moving face, blocked cheats | Native red-number frag/status artwork, per-player native face timers; multiplayer cheat/control guards | Native HUD/settings/control tests and face updates for both players in native log. Gameplay cheat gating is in `doom_cheats.c`/`doom_input.c`. |
| Preserve performance and geometry fixes | Existing BSP visibility, recovered edges, workers and low-detail raster retained | Coop14 changes panoramic sprite composition and multiplayer snapshot delivery as described above. Performance on the friend's hardware still requires their testing. |

Evidence paths in this table are relative to `build-evidence/` unless explicitly
named as source/test files. Current package instructions and hashes are in its
`START HERE.txt` and `checkpoint.json`.

## Remaining validation

The goal remains active. Current evidence establishes substantial playable local
coverage, but does not establish a full unassisted campaign, reliable behavior
on arbitrary custom-map companion routes, or separate-internet NAT traversal.
A previous forced-TURN run later selected a direct peer-reflexive path. Coop13
fixes that gap with an enforced local relay-only candidate-pair policy. Both
isolated20-second continuous-relay cases and a real co-op lobby/ballot/game run
through720 matching updates now pass, ending on TURN on both peers. See
`build-evidence/xband-relay-policy-20261027/FINDINGS.txt`. These remain controlled
local tests, not separate-network field evidence. Do not describe the loopback online tests
as testing a real Discord account or two separate home internet connections.

Current-build co-op/companion startup now passed all22 maps: see
`build-evidence/coop12-companion-maps/FINDINGS.txt` and `audit.json`. Each real
app run loaded the requested native map and checked allocation, bot activity,
normal exit and absence of engine faults. The independent audit re-read all
reports and CPU WRAM captures and matched the packaged EXE hash. There were
15432 companion updates in total and combat in six runs (444 firing inputs).
The human remained idle; this is initial-play coverage, not full-map traversal.

A longer moving-leader app run also passed on coop12: see
`build-evidence/xband-engine-20261023/coop12-long-moving-leader-map-0/FINDINGS.txt`.
It completed12000 fields and3710 companion updates, with checkpoint movement
of2350 units for the human and1849 for the bot, ending45 units apart. This
uses explicit scripted input; several legs hit native walls, and no enemies
were visible. It proves sustained following/updates in that route, not native
boot, unrestricted navigation or combat while a human traverses a whole map.

A combined moving-player/combat app case also passed on native map6:
`build-evidence/xband-engine-20261023/coop12-moving-combat-map-5/FINDINGS.txt`.
It completed6000 fields with native damage to both players,127 bot firing
inputs,1125 following updates and final separation95, without faults or
abnormal exit. This is one scripted map scenario, not a full playthrough.

Coop13 also passed an actual online-path co-op campaign route while forced to
TURN: native11 ->17 ->12, native exits, inventory carry, prepared yellow key
then key reset, and matching120/240/720 checksums after the final load. Both
clients completed4800 fields and ended on the required relay. Evidence:
`build-evidence/xband-online-20261026/coop13-relay-campaign-2/FINDINGS.txt`.
This checks exit fixtures and transport continuity, not full map traversal.

Additional coop13 relay routes passed: native0 ->1 ->2 ->8 ->3 (6000 fields)
and native23 ->26 ->24 (4800 fields). Both clients retained the required relay
and matched final-map120/240/720 checksums after all expected stages, with
inventory/key/allocation checks and normal exits. Evidence is under
`build-evidence/xband-online-20261026/coop13-relay-secret-return/` and
`coop13-relay-episode3-secret/`. All three episode secret-return exit fixtures
now have controlled relay coverage.

Separate-network field testing and broader campaign traversal remain missing.
Additional work should follow failures or actual missing coverage;
passing local tests should not be presented as universal compatibility.
