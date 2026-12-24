## User feedback + ref1/ref2 examination, 2026-10-25

User tested checkpoint: voting FUNCTIONAL, but wants original full behavior:
- intermission music during level selection;
- Mode7-style text enters from right to middle, reverse enlargement/off-right
  when chosen; static bars/skulls/countdown must NOT zoom with the text;
- item pickup beep on cursor changes AND each roulette step;
- Doom switch sound when final map selected;
- immediate selected-level initialization, WITHOUT executing Williams/title
  logos/music behind the loading overlay;
- BOTH players must use the map's actual DM starts, never ordinary P1 start.
User then supplied ref1.mp4/ref2.mp4 as reference. These take priority over bot
navigation. Do not modify current playable-ingame-vote checkpoint (EDDE9018).

Inspected local videos via C:/ffmpeg/bin/ffmpeg.exe and ffprobe.exe. ref1 is
581.125805s, ref2 576.133515s, both480x360@30fps with audio. Examined first120s
contact sheets of BOTH, and dense entrance/exit sequences. Evidence in
build-evidence/xband-reference-20261024: ref1/2-overview, first120s, enter, exit.
Do not say audio was listened to: visual frames were inspected; audio cue
identity independently confirmed in original xbmenus.a source.

Original source matches requested sequence:
_XBMenuLevel plays inter_sng before drawing; M7A=D+6, M7D=D. Entry D=$20..$da
in steps2 (94fields ~1.567s); exit D=$da..$22 (93fields ~1.55s). Only Mode7 BG1
text transforms. Source level name tiles begin col8,row1 (bitmap x64,y8;
next name every8pixels). Cursor/timer OAM and HDMA bars stay fixed. Videos
visibly show huge text entering from far right then settling, reverse on exit.
itemup_eff is explicitly sent on roulette steps and movement (lines412/449),
swtchn_eff on completion(line462), then20field hold, DCOM_FADE_AND_STOP0201,
then exit zoom. Source also uses noway on nonmatching start and plpain when
roulette begins; user explicitly requested pickup/switch, don't substitute
other clips or generated beeps. Existing vote consensus was accepted by user;
do not casually replace its locking semantics just to imitate unrelated details.

SOURCE-ONLY changes made after checkpoint (NOT in any new app build):
1) Found real spawn bug: runtime added player2 at DM start but left player1 at
   normal single-player start. New DoomXbandLevelPlacePlayer validates fresh
   context, health/alive state and linked sectors, relocates SAME native actor
   to a clear DM start atomically, preserves context/inventory/HUD/keys. Runtime
   now places first actor from actual level.deathmatch[] before adding second;
   second collision test prevents sharing that start. Single-player code path
   never calls it. Explicit loopback exit-scene developer override remains.
   New native test validates different actual DM positions/angles, inventory,
   rejection atomicity/pending RAM latch, three real native updates and BOTH
   camera positions. Existing native engine suite passed (spawn-tests.log and
   reference-regressions.log). Compile failure from mistyped SimulationTick
   corrected to existing SimulationStep before tests; no stale binary tested.
2) doom_xband_menu now implements exact BG-only source matrix sampling.
   MenuView.matrix optional (0=>settled218, otherwise32..218). Text is drawn to
   indexed native Mode7 plane and sampled with A=D+6/D; other UI layers stay put.
   Tests cover all94 matrix values/stationary left cursor/bar layer/settled
   equality plus original source art/guards/fuzz. Menu input now also confirms
   with native X button, per source mask. Mode7 renderer is ready, but temporal
   entrance/exit stages are NOT wired into pregame yet. No audio implemented.
   No logo/direct-load behavior fixed yet. Current pregamemode still holds
   machine at cold reset during voting then injects old853field boot inputs.

Critical next architectural work: original native APU driver isn't initialized
while current guest is held at reset. Need native hardware/audio bootstrap and
idle/menu stage, ORIGINAL intermission/_PlaySong + driver effects, then direct
native selected-level entry. Simply hiding logo pictures or muting audio is
NOT the requested fix. Source init.a: RESET->InitSystem->ColdBoot legal/logos,
then HotBoot2 RestoreVars/CheckSumVars->RAGE. rage.a RAGE2000 InitSNES+Title,
RAGE3000 sets level0, RAGE4000 sets Level; RAGE4100 initial100HP/50bullets/pistol,
RAGE5000 _RLInit/_RLInitLevel, then _RLMain0. Need validated retail addresses/
signatures and native execution, not speculative arbitrary PC jumps.
Existing doom_music.c uses interpreter hooks to run native _PlaySong at4efeb4,
SongTable1f3782, RAM main loop7e205c/menu7e20ea(return7e20ee). Could reuse its
ABI/save-register technique; it currently only works after full game boot and
only maps27 level tracks. Audio/SPC core already exists; editor NativeAudio/
SpcPreviewPlayer are C# tool frontends, do not bundle tools or fake WAV music.

When wiring zoom timing, defer ballot's15-second selection countdown until
entrance94fields finishes; existing Ballot defaults begin on connection and
have no delay parameter. Add bounded optional menu delay (default0 preserves
portable tests), block menu controls until entry done, keep network retries
running. On final selection play switch, hold20fields, fade native music,
reverse93field zoom, then enter chosen map directly. Need native CPU running
APU while menu idle, so hold_guest_frame approach must be reconsidered safely;
world hooks still must NOT initialize a level before ballot choice.

Previous turn BEFORE new feedback: began DRAFT read-only bot routing source
src/doom_xband_navigation.{c,h}. NOT registered in CMake, NOT compiled/tested,
NOT integrated into bot. It parses native linedefs/portals and plans sector BFS
with floor/door rules. Stop bot work until requested reference fidelity done.
Original bot unchanged. Native line layout verified from rle/rlram7/rlmove2:
BSP bankRAM7e, vertices84, lines86, numVerts8e, numLines90, faces94, sectors9a;
line12bytes, flags+4, face offset+8; solid1/impassible8/door16. Hangar fixture
bank58,469lines,160passable portals,8door boundaries; native maxVerts1056.

User checkpoint hash rechecked EDDE9018... unchanged. Source UI/first-spawn
changes are unbuilt into app; do not tell user these already changed their copy.
Goal remains all DM/online/bot/visibility/animation requests, then co-op AFTER DM.

## PLAYABLE in-game voting checkpoint delivered, 2026-10-24

User is now invited to test:
C:/Projects/DoomSNESRecomp/build-xband-experiment/playable-ingame-vote
Open Play XBAND two windows.cmd (Up/Down, Enter/Fire) or offline shortcut.
KEEP THIS CHECKPOINT UNCHANGED while user tests, including its profiles.
Executable SHA256 EDDE9018A9E081C63AAA6ECDC3F59B609A11A3016B043D5A1971994F93B0E94E.
Main parent playable remains F3586E59...; original regular build FDC18BEC...;
status-bar-only candidate FF270D5... . Parent in-game candidate also EDDE9018.
The standalone checkpoint's automated offline smoke run finished naturally,
parent helper exit0, last report reason atexit. No process was stopped for user
handoff (attempted check found it already exited). Evidence smoke-status.txt.
This checkpoint is NOT completion of goal: online/bot/remaining DM QA/co-op remain.

Implemented src/doom_xband_menu.{c,h}: bounded failure-atomic RLC and Eclipse
ROM asset decode. Exact native font, base palette, skulls and StatNum digits
from user ROM; no substituted font/cursors. Original22-map list, dual skulls,
choice bars, 15s digits, lottery highlight; waiting/error/loading states.
Normal/wide/HD stride guards, release-to-arm, edge confirmation, Up/Down wrap
and 300ms/100ms key repeat tested. All skull/digit bytes match supplied archive;
all5000 malformed/truncated decoder trials preserve guards/failure atomicity.
CMake adds doom_xband_menu_test.

src/doom_xband_pregame.{c,h} owns ballot/socket through native boot and native
link IO takeover. Startup provider creates it for DXL3 launch, blocks guest
boot while voting, consumes local controller1 menu input, sets agreed native
level then feeds timed intro/menu button pulses with controller-present bits
preserved. Draw uses original menu before ordinary presentation; no 3D renderer
changes. Runtime skips hooks while vote holds guest, borrows ballot IO at Setup,
then marks Playing to hide UI/stop ballot retries. Runtime/link destroyed BEFORE
pregame ballot/socket. Main reset/shutdown honors ownership. MP cheats/host
control guard remain active via existing engine-probe pending flag.

Generic desktop SnesDesktopHostGame gained optional hold_guest_frame callback;
only experiment sets it. Main loop still services input/network/presents but
skips RtlRunFrame while held, so title boot never runs behind voting. Host frame
counter still advances at normal pacing (native guest counter stays held).
Existing LNG_SCRIPT + LNG_TEST_HIDDEN automation policy now also hides the game
window, enabling full GUI-to-game checks without desktop focus disruption.

New native launcher payload DXL3 has fresh id/key (84chars) and enables in-game
vote; old DXL2 remains accepted for explicit legacy developer paths (84/87).
Default launcher starts native game immediately; in-game ballot then chooses
map. Legacy ImGui vote only when DOOM_XBAND_LEGACY_LAUNCHER_VOTE=1 for old tests.
Lobby tests cover new flag/legacy flag/reset cleanup. SDK Discord remains intact.
Two-window C++ helper now launches Executable(), not hard-coded main exe, so a
candidate starts its own children. Legacy developer env allowed through helper.

Evidence under build-evidence/xband-ingame-vote-20261024:
- original-menu.bmp, menu-test/fuzz logs: authentic visual/native asset/input tests.
- ingame-vote-live/verified.json (79A74018... predecessor): choices3/9 original
  lottery selects index9/E2M3, actual native WRAM6d1=11 at frame2000; both worlds
  CRC agree120/240. Screens host/vote-screen.png and frame_002000.bmp inspected:
  actual running red in-game list and E2M3 with native FRAG counter visible.
  Verifier initially looked for frame_002000.bin instead of _wram.bin; corrected,
  -VerifyOnly inspected the SAME existing run, no rerun/pass inflation.
- ingame-vote-same/verified.json (79A74018...): matching9/9, immediate selection,
  actual WRAM level11 and matching120/240. These hashes predate self-exe/helper
  and hidden-window/controller-present changes; do not label them EDDE.
- candidate-build.json/link.exit.txt (exit0): latest EDDE build.
- 4 menu/vote/lobby/link CTests passed (menu-lobby-regressions.log).
- candidate-udp-smoke.log: latest EDDE real socket authentication acceptance.
- ../xband-engine-20261023/ingame-vote-combat-regression/verified.json: EDDE real
  two-process combat, world CRC120/240/360, frag/respawn, camera/HUD/sound passed.
- ../xband-engine-20261023/native-launcher-ingame/verified.json: EDDE ACTUAL
  hidden OpenGL launcher pair, LAN joining/new DXL3 lobby handoff, in-game votes9/9,
  native gameplay CRC120/240, same executable children, duplicate pair refused,
  clean exits/zero faults. Dummy SDL driver test had bypassed launcher entirely;
  it failed assertion, was corrected to Windows driver + SDK hidden automation,
  and actual GUI test then passed. Do not count dummy run as launcher evidence.

scripts/build_xband_candidate.ps1 rebuilds all main objects/libs and manually
links to separate candidate via Ninja-generated response inputs, with actual
compiler exit checks. Never touches main playable. scripts/test_xband_ingame_vote
runs no --script: exercises true title pregame and boot; -VerifyOnly handles
recorded first run, run.json preserves executable identity for later reverify.
Native launcher test accepts -IngameVoting -HeadlessLauncher -Executable; hidden
means actual Windows SDL/OpenGL UI with LNG_SCRIPT wait + hidden flag, NOT dummy.

Standalone checkpoint copied ONLY exe, assets/mods/config/keybind/ROM-path/MP
options/probe-config/shortcuts/helper. No ROM or user save files copied. 4.3MB
assets, small mods, static exe. Offline helper now inherits parent MP settings
and normal pacing for new profiles. Its source change is in standalone helper;
parent helper file was not replaced in this last packaging step.

Next: finish deathmatch QA/bot navigation, native online transport/no-forward
where feasible, user visibility/keyboard/animation feedback. Co-op with normal
and multiplayer-only enemies ONLY AFTER deathmatch finished. Continue source
work without altering user checkpoint or running intrusive tests against it.

## In-game voting transport groundwork, 2026-10-24

Source-only, NOT in either playable executable. Default remains F3586E59...;
status-bar candidate remains FF270D5... . Do not mark in-game voting finished.

New src/doom_xband_ballot.{c,h} wraps DoomXbandVote with DXV1 HMAC-SHA256
packets bound to match ID and peer role. Guest authenticated DVH1 greeting
permits host socket pinning before any game world exists. Host nonce is match
ID; lottery random comes from random match key. Both peers auto-confirm their
current selection after15seconds following connection. Unconnected initial
wait allows120seconds; vote peer disappearance times out15seconds. Snapshot
retry100ms. Late/duplicate greetings do not reset votes or deadline.

Transfer returns an IO wrapper for the native link using the SAME UDP socket.
Before transfer Pump receives ballot packets; after transfer Pump only sends
retries and proxy receive consumes ballot packets while forwarding native
packets byte-for-byte. Keep ballot alive while link uses the IO; destroy native
link BEFORE ballot/UDP. Playing stops ballot retries. This avoids reopening a
socket or losing guest confirmation while one machine is still booting menus.
Guest may complete locally before host learns remote_done; keep Pump running
through native boot so the host receives the done offer. Host completes only
when DoomXbandVoteReady (both confirmation/lottery completed).

src/doom_xband_udp gained ListenAuthenticated with a required validator.
Existing Listen still uses DoomXbandLinkGuestHello. New ballot listeners use
DoomXbandBallotGuestPacket. Wrong-key senders cannot pin peer; pinned source
is permanent. No extra port/socket for voting. No launcher/startup/runtime/UI
integration has been changed yet. Launcher still does voting.

CMake adds ballot source to experiment and ballot/vote/UDP/platform sources to
native link test (Windows ws2_32/bcrypt). Native link regression passed after
successful compile, plus detailed direct executable run. Evidence:
build-evidence/xband-ingame-vote-20261024/{build.log,test.log,udp-build.log,
udp-test.log,native-link-detail.log,udp-objects-build.log}.
Queue tests force actual lost+duplicated greetings and reversed bursts,
same/different choices, late join,15s auto-confirm,120s absent-peer timeout,
stale/wrong-MAC packet handling after transfer. Real loopback sockets reject
wrong-key greeting, pin real peer, complete vote, then actual native LinkHost/
Guest bootstrap and30 matching world updates without close/rebind. Existing
native seed,180-update loss/reorder/combat/rematch tests still pass.
NOTE: this portable real-UDP test seeds Hangar regardless of its ballot choice;
it proves transport takeover, NOT loading the voted map or an in-game screen.

NEXT integration plan (not code yet): game-owned pregame module opens ballot
socket at startup before native boot; launcher starts match immediately without
its ImGui vote (validate fresh native payload). Startup provider returns NULL
for this mode, postponing its old boot script. XbandFilterInput can feed timed
native intro/menu boot pulses AFTER in-game ballot completion; before that it
consumes controls for the vote (emulation may continue hidden behind black UI).
Set DOOM_XBAND_VOTED_LEVEL from agreed map BEFORE native Setup. Runtime Setup
borrows ballot Transfer IO instead of binding a second r.udp; don't drop/move
ballot while IO is live. Keep Pump receiving through boot until native Setup
transfers IO, then native link receives via proxy. MarkPlaying after link joins.
Guard title pending state through session controls/cheat rules. Preserve old
explicit developer scripts and non-voting tests rather than routing all through
new interactive phase. Error handling must give a visible message/exit path.

Art source facts for authentic screen: actual RL font58*64 indexed8bpp
ASCII !..Z begins2037006 (0x1f150e) in user USA ROM. FULL BASERGB.RGB7168bytes
matches user ROM at1839960; first512 is _RLRGBs native palette used by xbmenus.
Use actual ROM font/palette. MenuSkulls raw256bytes is4x2 SNES4bpp tiles:
frame0 top tiles0,1 bottom4,5; frame1 top2,3 bottom6,7; palette OBJ0(CGRAM128).
Source MenuSkull OAM attribute31. Compressed ROM skull blob2074711 uses
Eclipse12, while StatNum blob1702877 uses RLC4. Raw archive artwork is also
available if needed (same source supplied by user).
xb2.png viewed again: text starts around native x78, two skull columns20/44,
red22-map list with dual pale-pink horizontal choice bars, timer15 bottom-right.
Original cursor Y table:7,16,25,35,44,54,63,73,82,92,101,110,119,129,138,148,
157,167,176,186,195,204. Timer OAM x198/214,y190 (raster+1). Choice bar color
0x39d5 when choices differ;0x0280 when same, per xbmenus HDMA setup.
No screen renderer or game-level input integration exists yet. Continue that,
then deathmatch QA/online/bot work; co-op remains AFTER deathmatch.

## Original status-bar FRAG candidate, 2026-10-24 22:30

Default playable executable remains F3586E59... . Separate candidate:
build-xband-experiment/DoomSNESRecomp-statusbar-test.exe
SHA256 FF270D5BD7D28B47F49203DE7DD4FBCA852B9D0818A91D2DB09661D45C76943A.
Regular build still FDC18BEC... . No DoomRenderer source change.

Replaced floating in-round score rendering with original StatusFrag panel,
40x32 at native x148,y167; digits x153/168,y171. Uses original patch artwork
(src/doom_xband_statusfrag.inc, raw source SHA256
3B4AE4F33759763AB92235099D5A5B2FD35D4F99A17FAD7AE8E87CF0C4FC9836),
and actual loaded ROM digit tiles in OBJ VRAM/palette6. Original retail tile
mapping is ((0xcc+digit*2+0x10)&0x1ee); do not use a direct linear VRAM offset.
Two digits display 00..99 (saturates at99; authoritative score is unchanged).
Local viewpoint determines displayed score. Result/rematch banner remains.

Live capture exposed an initial black panel: end-of-field PPU brightness is
zero below the HUD. Corrected by identifying the native BG2 raster brightness
from its top two status rows in the unmodified 256-wide field (96 columns).
Works for all16 native fades in fixture tests. Does not mutate PPU/GSU data.

Evidence: build-evidence/xband-statusbar-20261024 contains unit/native preview,
all2560 digit pixels matched original StatNum artwork, guard/stride tests at
256x224,398x224,512x448,1368x896, local/remote score checks and saturation test.
brightness-link.log/.stderr.log: final direct candidate link exit0. Initial
link wrapper incorrectly treated a compiler warning as a PowerShell error;
second link used explicit exit-code handling and passed. Candidate has passed
real UDP tests. HUD CTest passed.

Latest real paced2-process acceptance:
build-evidence/xband-engine-20261023/native-statusbar-brightness/verified.json.
World CRCs match at120/240/360/480, actual combat/frags/respawn/cameras/pistol
HUD/audio transfer pass, clean exits and zero engine faults. Reports show
59.875/59.879 simulated fps. ACTUAL PRESENTED screenshots (not bare PPU dumps)
host/guest/presented-hud.png visibly show red01/red00 in FRAG status section,
matching log scores1,0. Native02 preview also saved. Earlier candidate
87AA54... captured black panel; superseded by FF270D5... .

Added optional -Executable, -CaptureHud and -Paced parameters to UDP live test,
so candidate test preserves the user's main exe. Two-window helper still
starts main DoomSNESRecomp.exe; do not claim its button uses the candidate.

Also corrected offline shortcut pacing: scripts/start_xband_checkpoint.ps1
now clears DisableFrameDelay for NEW playable configs instead of copying
uncapped probe settings. Existing play-checkpoint/offline config repaired to0
and helper copy updated with backups in xband-statusbar-20261024. Root ordinary
experiment config has no DisableFrameDelay override (normal default).

NEXT: synchronized original IN-GAME voting with red ROM font/skull UI and
countdown/lottery (still launcher-based in both executables); native online
transport, bot navigation, remaining deathmatch QA and player-visibility/user
keyboard+audible-playback confirmation. Co-op remains AFTER deathmatch.
The current candidate is isolated, not promoted to the user's default exe.

## Controls/pacing repair checkpoint, 2026-10-24 22:18

Current executable F3586E59CEE9505A74D9DC40D5E49C0BA5D2F64CFAC31D839E8391435E418458.
Repaired both existing local-native-test configs: DisableFrameDelay=0,
SourceP1=1, SourceP2=0, gamepad seats disabled. Enabled AnimatedMarines in
root and child XBAND INIs for the user's next test. No game was running.
Backups including previous 684A1358 executable and old config/INIs are in
build-evidence/xband-controls-repair-20261024-221121.
Helper source now creates paced keyboard profiles and refreshes child XBAND
options from the parent before each pair (after checking both profile locks).
The native all-keys source work is now included in this executable.

Evidence: helper object/full executable build passed; refreshed test targets,
13 non-UDP XBAND CTests plus UDP CTest passed. New executable actual two-process
combat in xband-engine-20261023/controls-repair-live/verified.json agrees at
updates 120/240/360, with cameras, pistol HUD, frag/respawn, sound transfer,
normal exits and zero faults. Paced LAN startup (prior 684A executable with
normal pacing) passed: host 60.101fps, guest 60.033fps, agreement 120/240.
No physical keyboard or audible music verification yet. Original geometry
source has no diff; regular exe remains FDC18BEC... .

Asset refinement: StatNum COMP blob matches user USA ROM at decimal1702877;
Status COMP at2075044 and MenuSkulls COMP at2074711. StatusFrag ART/COMP
is absent from vanilla ROM; it is an XBAND patch asset in the supplied archive.
Do not claim that special panel can simply be extracted from the vanilla ROM.
Need authentic artwork/digit integration and synchronized IN-GAME vote screen;
current executable still has launcher vote and floating HUD. Co-op remains later.

# Native multiplayer engine groundwork, 2026-10-23

## Current user requirements and test feedback, 2026-10-24

Keep the COMPLETE goal, including later co-op. Current priorities:

1. Fix reported two-window fast music and missing keyboard movement. User is
   controlling only Controller 1 with the keyboard; the other player stays idle.
   Latest local-native-test reports show 126.240/136.575 simulated fps. Both
   profiles have DisableFrameDelay=1 and SourceP1=2/SourceP2=2 (gamepad).
   Helper omits explicit Controller sources, so legacy EnableGamepad defaults
   seed gamepad-only input. Correct pacing and keyboard defaults; preserve old
   settings backups. Animation is also absent in child INIs and defaults off.
2. Move voting INTO THE GAME, replacing launcher voting UI with the original
   red level list, two player/skull indicators and original-style lottery.
   References: xb1.png (intro/how-to), xb2.png (22-map red list, highlights,
   skulls and 15-second timer), xb3.png (gameplay), xbmenus.a, and the user's
   https://www.youtube.com/watch?v=-P3JGxBNUyM . Video fetch failed; use actual
   images/source and do not claim it was watched. Preserve synchronized votes.
3. Move frag display into the status bar. Use the ROM's native RED StatNum
   digits and dedicated StatusFrag artwork/section, as in xb3.png. Remove the
   substitute floating score panel. Native _XBInitStatusBar/_XBUpdateStatusBar
   source is the reference. This is a specific artwork/layout requirement.
4. Animated marine sprites must visibly work when enabled. With rotations on,
   use directional standing/walking/firing/pain poses; with animations off,
   use firing rotations only. Ensure test profiles inherit selected options.
5. Investigate the invisible opponent. The user could not verify it because
   movement was broken. Do not call it fixed based only on passing pixel tests.
6. Finish stable/playable deathmatch, LAN/two-window and offline bot behavior,
   retaining original XBAND behavior and adding optional multiplayer effects.
   Keep Discord login; complete native online transport and no-port-forward
   lobby access where feasible. Bot navigation still needs work.
7. After deathmatch is finished, add separate co-op with ordinary enemies and
   multiplayer-only enemies. Do not start co-op prematurely.
8. Keep rendering/geometry/performance fixes, regular development build and
   rollback intact. Deliver experiment to build-xband-experiment. Current
   playable exe is 684A1358...; user was promised it would stay fixed during
   testing. Source-only changes since then include the all-keys rule below;
   they are NOT in that executable yet.

Useful asset findings: actual compiled RL font found verbatim in USA ROM at
0x1f150e, 58*64 bytes, ASCII !..Z, indexed 8bpp. Source rltext.a skips the first
64-byte blank tile from rlfont.def0. Native palette indices 46/211/217/225 are
red shades in the captured default CGRAM. Archive binaries are under
ArchiveBKUP/HD2/REALITY2/DATA/ART (rlfont.def0, StatNum.def0, StatusFrag.def0,
MenuSkulls.def0); similarly named HD/make/art files are build scripts, not art.
Runtime UI should derive assets from the user's ROM.

Source-only all-keys work: DoomXbandLevelDeathmatchKeys updates only the native
key byte and fresh respawn template, preserving weapons/ammo. Runtime calls it
before adding the second player. Original xbpatches.a _XBRLI500 grants all keys.
Direct isolated engine-test compile passes both native death/respawn key paths,
rejected-input atomicity and existing tests. Evidence:
build-evidence/xband-engine-20261024-keys/{build.log,native-tests.log}.
No CMake/app rebuild or user-profile changes were made for that test.

## Native session host-control guard, 2026-10-24

Current experiment SHA256:
`684A1358D64C292CFB968C6C6FE8AEEF4E5004589375EA9E7399544835337C7E`.
All 17 relevant CTests pass after successful test-target rebuilds
(`session-controls-tests-build.log`, `session-controls-ctest.log`).

The private native world was invisible to the runner's generic netplay flag.
As a result, ordinary local pause/reset, save/load, rewind, run-ahead and
in-game launcher paths could operate on only the machine/presentation state.
They now respect a NULL-safe external-timeline callback registered only by this
experiment. Native pending/active modes lock those local controls; regular
single-player returns false and keeps normal behavior. File snapshots, slot
operations and SRAM writes refuse while private play owns the world. Rewind
does not capture or open; run-ahead remains configured but inactive. Settings
are not rewritten. Host turbo and pause are refused. Script load/reset/turbo
follow the same rule, and debug slot loads no longer call GameReset after a
refused load. The local in-game launcher is refused rather than freezing one
peer until it times out. Existing volume/window/FPS/screenshot controls remain.

A title input-filter hook removes SNES Start from both seats only AFTER native
world activation, matching the original XBAND pause-menu removal. Intro/menu
Start remains usable during automatic startup. The filter runs after all local
keyboard/gamepad/script inputs combine. No geometry or rendering algorithm was
changed. The regular build binary still hashes FDC18BEC...; Discord remains.

Actual two-game lifecycle with RunAhead=2, rewind enabled and autosave enabled
passes. Scripted SNES Start, console reset, load state and turbo attempts do not
break the round. A developer probe invokes real host hotkeys, snapshot APIs,
rewind/menu admission and SRAM write, recording all refused, with run-ahead
inactive. Native exit, result HUD, one-frame Fire rematch, matching new-world
CRC at update 120 and clean exits all pass. No save files were created in these
test profiles. Evidence: rematch-live-controls/verified.json and both reports,
including the session-controls-probe breadcrumb. Reproduce with
scripts/test_xband_rematch_live.ps1 -FireFrames 1 -TimelineControls.

The same executable passes a normal single-player save/load lifecycle with the
guard inactive: an actual 382,955-byte save file is created, and loading at
host frame 1250 restores the state from 1050 (guest frame counter is 200 behind
the uninterrupted host script counter). Exit is normal. Evidence:
session-single-player/verified.json and report; test_xband_single_player_controls.ps1.
The first harness check incorrectly looked for slot-operation breadcrumbs even
though the overlay calls the file API directly; it now checks the actual saved
file and restored frame counter. No game fix was needed for that check.

The standalone rewind test also passes external-mode refusal/no capture and
ordinary capture/order/restore after the guard clears; see session-rewind-test.log
and stderr log. Normal actual two-process combat agrees at 120/240/360 through
frag/respawn with correct views, score HUD and independent sound settings,
zero faults and normal exits (session-controls-combat/verified.json).

Open work remains: online native transport, map changes between rounds, stronger
bot routing, invisible-player reproduction and wider physical-PC/controller/
weapon/map QA. Co-op still follows completed deathmatch; goal is incomplete.

## Same-map rematches and real end-to-end round lifecycle, 2026-10-24

Current executable SHA256:
`48F5394EF38E9D2D0A6F6F19A8877A873D8B566ACC4AF38C1B053670D3394899`.
All 17 relevant tests pass after rebuilding changed test targets with explicit
build-success checks (`rematch-verification-build.log`,
`rematch-delivery-ctest.log`). Regular build remains FDC18BEC...;
doom_renderer.c has no diff. Discord remains available.

At the result screen, release Fire and press it again to request a same-map
rematch. Both network players must agree. The result panel shows local waiting,
opponent ready, or starting status. Offline play needs only the local request.
The initial world snapshot restores players, scores, items and geometry state;
offline bot state is reset too. This is not a return to map voting: choosing a
different map between rounds remains unfinished. Result input is sampled at
every host poll so short Fire taps are retained, independent of the world cadence.

The link uses a per-round session identity inside authenticated input packets;
late earlier-round inputs/results cannot affect the new round. Ready/Start/Ack
messages retry through packet loss, and duplicate Start never restores a running
round again. The Hello capability byte is now 0xc3; older native engines are
rejected before seed transfer. The initial snapshot and authentication key stay
private to this existing link. No extra socket, server, account or executable
copy is used for rematching.

Fresh core tests start beside Hangar's actual exit and use native Use, then
exercise two consecutive rematches with lost/reordered/duplicate packets.
A one-sided request waits. The second player enables restart; 40 new updates
match; old input/Finish and duplicate Start packets are harmless; a second
rematch restores the exact original snapshot byte-for-byte. Evidence:
rematch-final-core-ctest.log and rematch-final-tests-build.log.

Full desktop-game lifecycle now passes, not just a seeded terminal fixture.
An isolated developer scene places the second actor at the actual exit face;
native Use ends the round. Both real draw callbacks report the result HUD.
Both players then submit a ONE-FRAME Fire press on the final executable and
resume play, with equal world CRC at update 120, normal exits and zero faults.
Native CPU-facing ExitLevel remains zero, preventing unilateral map changes.
Evidence: rematch-live/verified.json, reports, current-engine logs, native
scene captures and input routes; scripts/test_xband_rematch_live.ps1 -FireFrames 1.
The captures are native pre-overlay images; they do not show the final HUD.
The standalone rematch-result-preview.bmp was visually inspected for the banner
and rematch hint. Physical button/controller and two-physical-PC QA remain open.

An offline full game lifecycle also passes on preceding executable 9B165943...
using the same seed-restore path (bot disabled, second-controller Use):
rematch-live-offline/verified.json. It does not establish bot route coverage.
Actual two-process UDP native-exit/rematch testing reaches round 1/update 40,
with identical snapshots and reset scores: round-rematch-udp/verified.json
(also 9B165943...). The full normal combat regression on that executable agrees
at 120/240/360 with correct camera/HUD/sound, a frag/respawn, normal exits and
zero faults (rematch-combat-regression/verified.json). The final executable's
only subsequent behavior change is faster result-screen input polling, which
the one-frame full lifecycle test above covers.

Validation correction: an earlier version of the updated network test failed
to compile because a local variable named exit shadowed the CHECK macro's
exit(1). A shell command then ran an older test binary. Earlier round-link and
initial rematch-core test output must not be used as proof of that updated
test. The variable is now exit_start and fresh successful build/test output
above supersedes it. The separate native exit-switch test and earlier socket
terminal-fixture checks were unaffected. No known game crash was involved.

Still open: map changing between rounds, Internet relay integration, stronger
bot navigation, invisible-marine reproduction, native menu/save-state behavior,
and wider map/weapon/visual QA. Co-op follows finished deathmatch as requested;
the goal remains incomplete.

## Original exit-triggered round completion, 2026-10-24

Current executable SHA256:
`3E102B86D30EB1A4BA642B0670E2B3D0CE783800401ADC2A6DF109148C3CBBAB`.
All 17 relevant CTests pass (`round-final-ctest.log`).

Original xbpatches.a at _RLMain20000 ORs both XBExitLevel values: a positive
result ends the match; negative death/restart values instead continue gameplay.
The native adapter now recognizes that same condition from the existing shared
player contexts. Either normal or secret exit freezes further world updates;
no invented frag limit is imposed. Snapshots already contain both exit values,
so no world format changes are needed. Local presentation clears ExitLevel in
the CPU-facing copy to prevent unilateral single-player level loading, while
the private shared world retains its result. Geometry code is unchanged.

A persistent centered ROUND OVER / YOU WIN / YOU LOSE / DRAW banner supplements
the final score panel, from each viewer's own perspective. Guarded canvases test
both active/finished states and native/wide/HD sizes. The standalone preview
round-result-preview.bmp was visually inspected; it is not an in-game capture.

Transport now repeats an authenticated Finish message carrying final tick and
world CRC, including early-arrival handling. Conflicting final results fail the
session. Finished peers can stay connected without world progress; a missing
peer still times out after 15 seconds. Hello capability/timing byte 0x83 rejects
older engine peers before seed transfer. Both players need this build.

Native switch tests place the second marine at Hangar's actual exit face
(2944,-4768, facing west), submit ordinary Use, and observe that actor's native
ExitLevel=11 on update 1. No direct exit-value write is used in that test.
The noisy in-memory network test starts the same scene, exchanges normal inputs
with delay 2, and both worlds finish on update 3. Final snapshots/scores/CRCs
match; later input cannot advance the world; 20 seconds of heartbeat-only
traffic does not time out; an authenticated conflicting result is rejected;
disconnect still times out. Evidence: round-native-exit-ctest.log and
round-link-ctest.log.

Real two-process UDP testing also agrees on full final snapshots and confirmed
round status over a 20-second hold (round-finished-udp/verified.json). That
socket test uses an explicitly terminal fixture, not an in-game switch route.
The normal full desktop combat regression passes at 120/240/360, with correct
views/HUD, sound on/off, frag/respawn, normal exits and no faults. Evidence:
round-results-combat-regression/verified.json and logs. A complete S-CPU/gameplay
exit-to-banner route still needs manual visual QA; rematch/return controls are
not implemented yet. Discord remains; regular build remains FDC18BEC... and
doom_renderer.c has no diff. Goal remains incomplete; co-op still comes after
finished deathmatch.

## First native offline bot connected, 2026-10-24

Current experiment SHA256:
`7171472C4A75FEE68B7496FC45D71559632559FD318B389E213B1D3FE4FFE53E`.
The launcher Offline bot tab now selects any catalog map and starts an actual
native deathmatch via the same title-owned startup and level loader. The offline
shortcut also enables the bot; its copied helper matches the source hash.
The old grid navigation preview is now under a collapsed prototype section.

doom_xband_native_bot.c generates ordinary native movement/fire/Use and modern
yaw/weapon commands. It uses real native portal sight, remembers only previously
visible opponent coordinates, patrols spawn destinations when searching, and
backs off/turns when blocked. Native player code retains collision, weapon,
damage, inventory and respawn behavior. There are no bot position writes or
damage shortcuts. Empty pistol ammo switches to fists. Dead bots submit neutral
commands until the engine respawns them. This is basic reactive navigation,
not a finished route planner; complex doors/corridors remain a limitation.

Both actor slots pass native duel tests starting 180 degrees away: turn/aim,
real ammo/fire, opponent damage and one frag; also physical patrol movement,
neutral dead input and resuming after respawn. Repeated decisions from identical
worlds/brain state match byte-for-byte and leave all native RAM untouched.
Strict C11 -Wall -Wextra -Werror passes. All 17 relevant CTests pass; see
native-bot-final-ctest.log. No protocol/snapshot/render changes.

Full desktop lifecycle tests use isolated profiles, automatic startup and no
human input. Hangar: 509 bot updates, 114 visible-target updates, 75 firing
inputs, a bot frag and player respawn, normal exit and zero faults. E2M3:
457 updates, normal exit/zero faults, but no opponent sight/contact in this
bounded run. Do not infer combat/navigation coverage for E2M3 from that result.
Evidence: offline-bot-map-0/verified.json and offline-bot-map-9/verified.json,
with both game logs/reports. Initial 5,000-frame harness run exceeded its
45-second limit and was terminated; final tests use 2,400 frames and exit
normally. scripts/test_xband_offline_bot.ps1 reproduces these tests.

The actual two-process LAN combat regression also passes on this executable:
world agreement at 120/240/360, frags/respawn, correct camera/HUD and sound
preference handling, normal exits/zero faults. The harness deliberately leaves
OFFLINE_BOT=1 in both network environments: the runtime still refuses to run
AI while a network link exists. LAN launch also explicitly disables the bot.
Evidence: native-bot-network-regression/verified.json and audio/game logs.
Regular build remains FDC18BEC...; doom_renderer.c has no diff; Discord remains.

Manual launcher selection and visual gameplay, robust bot route planning,
invisible-marine reproduction, match completion/rematches, Internet transport
and broader weapon/map QA remain open. Co-op still follows completed deathmatch.

## Multiplayer sound-effects setting implemented, 2026-10-24

Current executable SHA256:
`D848442642A8496A5DE6431A3EFD6BD85CDFE318622B1FA226196B7DF1B4C57F`.
All 17 relevant CTests pass (`sound-final-ctest.log`).

The saved MultiplayerSoundEffects preference was previously unused. Fixed
native matches now suppress RLNumSounds ($01ec) in the local presentation copy
when off, or forward the native list once per newly presented world update
when on. The shared simulation, snapshots, protocol, music settings and geometry
are unchanged. The existing duplicate-presentation suppression remains active.
The checkbox no longer says planned and explains next-match/local behavior.
Original reference: rlmisc.a resets RLNumSounds each simulation update; rlirq.a
transfers its sound list to the regular CPU queues; rlsound.a sends START_EFFECT;
ArchiveBKUP/HD3/REALITY/MUSIC/dcom.i defines that driver command as 4.

Real two-process combat test with host enabled/guest muted passed (runtime build
286B2139..., before the label change): 23 commands forwarded/21 suppressed,
21 CPU sound-start writes and zero on the muted peer. On the final executable,
the reverse settings also pass: host muted, guest enabled. Guest forwards 22
native commands, and the actual CPU -> SPC trace records 19 START_EFFECT writes
and 19 SPC reads; muted host records zero. Queue forwarding totals may exceed
driver writes because the native sound driver applies priority/queue handling.
Both peers agree at updates 120/240/360 through a frag and respawn and exit
normally with zero faults. WAV captures are retained, but no listening quality
assessment is claimed. Evidence: sound-host-on/verified.json and
sound-guest-on-final/verified.json, per-role audio-verified.json/APU traces/WAVs.
The latter exercises both cameras with different marine animation preferences.
The setting applies when the next match initializes; existing isolated profiles
retain their own preferences. Standard build still hashes FDC18BEC... and
doom_renderer.c has no diff. Non-fixed developer probes are outside this option.

Deathmatch still needs match completion/rematch handling, bot AI, Internet
transport integration and broader gameplay/visual QA before moving to co-op.

## Normal launcher voting route verified, 2026-10-24

Current executable SHA256:
`B73E93F53A49ED6F6791710C0B09787837E8365C9BD26D3D2324D9B541240F17`.
Normal two-window helper -> two real SDL/ImGui launchers -> LAN room -> confirmed
E2M3 ballots -> agreed-map startup -> synchronized gameplay now passes, with
matching native world CRCs at updates 120 and 240, normal exits and zero faults.
Duplicate pair creation is rejected. Evidence: native-launcher-voting/verified.json
and the two game/vote logs; vote-gui-final-build.log and vote-gui-final-ctest.log.
The harness uses automatic developer confirmations, not mouse interaction.
Launcher appearance/manual clicking still needs visual QA. PrintWindow returned
black OpenGL content, so voting-host-window.png is not visual evidence of the UI.

The test initially stalled because the helper intentionally filters inherited
XBAND environment variables, including the developer automatic-vote setting.
That specific test setting is now allowlisted alongside NO_UI. Ordinary users
still confirm their own choices. Duplicate-check modal suppression applies only
to the rejected test helper; both actual launcher windows run their normal UI.
Voting now logs state transitions in xband-vote.log without recording session
keys, round nonces, account information or packet bodies.

Native pixel visibility coverage expanded from standing/classic poses to all
12 marine poses x 8 opponent orientations x both cameras (192 cases), comparing
each against an opponent-hidden render. Every case changes actual image pixels.
Evidence: marine-all-poses-ctest.log. This strengthens the investigation but does
not establish a fix for the user's intermittent invisible-player report.

## Level voting and multiplayer cheat isolation, 2026-10-24

Current experiment executable SHA256:
`06D13FF9188A8D27F94F3B6B407CFFE514CC3ADE9289873B802EAB415A7DFE5F`.
Build completed (`voting-final-build.log`); all 17 relevant CTests passed.
Regular build hash remains FDC18BEC...; doom_renderer.c has no diff.

The LAN launcher now offers the original 22-map catalog before Start. Matching
confirmed choices start that map; different choices animate a slowing lottery.
Catalog and lottery stepping/timing were checked against ArchiveBKUP/HD/source/
xbmenus.a. The supplied YouTube reference could not be loaded; no claim of a
frame-for-frame visual match is made. Ballot state is retried over the existing
seated-peer LAN socket, with round nonces and immutable confirmed choices.
Host waits for both animation completions; guest verifies the launch map against
its own result. Fresh match credentials include the agreed catalog index.
Runtime uses the native level loader before creating the private match world.
The ordinary two-window shortcut now enters local lobbies and voting. Its
explicit developer NO_UI path still bypasses the launcher for engine tests.

Actual two-process LAN handoffs passed for equal votes (0/0) and different votes
(0/21), followed by 120 native updates, combat/frag and identical full snapshots.
Evidence: lan-handoff-native/verified.json and
lan-handoff-native-votes-0-21/verified.json. These fixture tests verify the
handoff/result agreement, not loading the selected map.
A separate full desktop-game lifecycle selected catalog 9 (E2M3/native 11):
both processes passed the runtime's selected-level equality gate, initialized
their worlds, agreed at updates 120/240, and exited normally with zero faults.
Guest startup was delayed 25 seconds; host waited 26,133 ms. Evidence:
lan-startup-live-map-9/verified.json and copied per-process logs/reports.
The dummy video backend does not verify launcher appearance. Interactive voting
and normal two-window GUI flow remain to be visually checked; other maps still
need gameplay QA.

Multiplayer now independently disables cheats before input/cheat processing,
clears pending cheats and restores cheat-owned visual changes. Normal single-
player preferences remain intact. Unit coverage proves cheats cannot mutate
RAM during multiplayer and normal activation returns after leaving it.

Invisible-marine investigation: the native duel renderer test now renders both
views in classic and animated standing poses, checks sector visibility, and
requires actual image pixels to differ when the opponent is removed. All pass.
This does not reproduce or establish a fix for the reported intermittent
invisibility; other poses/rotations and real gameplay still need investigation.
Discord remains available. Deathmatch completion/rematches, online relay,
working bot AI, audio option and broader QA remain open; co-op follows finished
deathmatch as requested. The goal is not complete.

## Read-only deathmatch score overlay, 2026-10-24

Current experiment executable SHA256:
`20E2A8E80580A39348281206CDFF596DBB3FF1850E1CCEF741B4BF59EA2F0AD6`.
The prior CED7E49D... automatic-start build is preserved as
`DoomSNESRecomp-last-tested.exe.rollback` beside the game.

`doom_xband_hud.c/.h` draw a small top-right FRAGS YOU : FOE panel using the
runner's existing 2D overlay/font primitives. The text uses shared player
contexts, indexed by the actual local view; it does not use or modify native
health/ammo fields, GSU RAM, world snapshots, targeting or geometry. The runtime
provides a completed-world snapshot of the two scores only in active gameplay,
after initial bootstrap and outside native menus. Main's existing post-composite
draw hook paints it; other builds do not include this module. A changed-score
diagnostic records the values observed in the actual draw callback once per
change, not every frame. Protocol/simulation formats are unchanged.

The original `ArchiveBKUP/HD/source/xbpatches.a` _XBUpdateStatusBar and
_XBRLMain24000 confirm per-player frag counts and once-per-death credit; the
new panel exposes the already implemented shared counts. No assertion of an
original frag limit is made. Match rules/end/rematch remain open.

Fifteen relevant CTests pass. The new HUD test checks each perspective, maximum
native score and invalid input, padded/guarded canvas writes, small and misaligned
buffers, and stock/wide/HD sizes through 1368x896. Strict C11 warnings pass.
The rendered standalone preview `score-hud-preview.bmp` was visually inspected
for label readability and placement; it is a widget preview, not a live game
screenshot. The actual two-game UDP route also passes on this executable:
independent cameras/ammo, combat, frag/respawn and CRC agreement at updates
120/240/360, normal exits, zero faults. At update 302 the real host draw callback
reports YOU 0 / FOE 1 while the guest reports YOU 1 / FOE 0. The live verifier
compares each final displayed score against its authoritative player context.
Evidence: `score-hud-build.log`, `score-hud-ctest.log`, `score-hud-live/verified.json`
and both game logs/captures. Main geometry source and regular executable remain
unchanged. Discord remains available.

## Automatic LAN startup and bounded peer wait, 2026-10-24

Final build in `build-xband-experiment/DoomSNESRecomp.exe`:
`CED7E49D9AB8F76DDC714748B9E6990DABBFF9E7F0EACFAD26CA8E9E4B8E913E`.
All 14 relevant CTests pass on this final build; see
`lan-startup-final-manifest.json` and `lan-startup-final-ctest.log`.

The runtime/source in executable
`B921C9CACBD9851DEEEF9A18E1FDE81AA90D5970982E3389A6EFFAA509C52D8C`
passes a real desktop-game delayed-start test. Both processes use the actual
LAN callback/Start/credential handoff, then normal desktop initialization and
the new title-owned startup callback, with NO explicit --script. The guest
waits 25 seconds before initializing its game. The host stays in bootstrap
for 26,234 ms, then both peers agree at native updates 120/240, exit normally
and report no engine faults. Evidence: `lan-startup-live/verified.json` plus
both game reports/logs/automatic scripts. `scripts/test_xband_lan_startup.ps1`
runs this loopback-only check using the same executable and isolated profiles.
The initial unpaced harness reached its frame limit before the delayed peer
arrived; evidence retained in `lan-startup-unpaced/`. The corrected harness
uses normal real-time frame pacing, not a test-only gameplay delay hook.

The optional appended `SnesDesktopHostGame.startup_script` callback runs only
when neither --script nor resume-state takes precedence. The title arms it
only on an accepted native LAN handoff; it supplies the previously verified
first-map boot sequence and consumes the request once. Ordinary single-player
startup and other titles stay on their existing path. Title-owned environment
settings and pending boot are cleared on gameplay shutdown.

LAN sessions select a 120-second initial bootstrap deadline through
`DoomXbandLinkStartupTimeout`; other sessions keep the default 15 seconds.
The setting can only be applied before pumping and is bounded to 15..120
seconds. Once playing, missing-peer and stalled-world timeouts remain 15
seconds. Native tests prove a guest arriving after 20 seconds connects, a
never-arriving guest expires at 120 seconds, and a connected session still
fails after 15 seconds without progress. All 14 relevant CTests pass.

Runtime OSD messages show waiting, connected, peer departure and readable
ROM/level/build/timeout/sync errors. Failure/departure messages are refreshed
while the frozen session remains open; their detailed event codes stay in
diagnostics. OSD pixel appearance still needs interactive visual QA. The
experiment window title now says deathmatch rather than no multiplayer.
The final launcher help text describes automatic boot instead of telling
players to navigate menus manually; this is the only source change after
the delayed-start runtime test above.

The pre-startup executable is retained as
`DoomSNESRecomp-pre-startup-fix.exe.rollback` (55D767BF...). Discord remains,
geometry code and the regular executable are unchanged. Match rules/HUD/end,
restarts/rematches, online relay, broader maps/weapons and manual two-PC QA,
bot/audio, then co-op remain required before calling the goal complete.

## Native deathmatch from LAN lobby Start, 2026-10-24

Current experiment executable SHA256:
`55D767BFC632615EB79655C84313F71682A8296D2A9CE12D9F3C30A5CC266661`.
The preceding transport checkpoint is preserved as
`build-xband-experiment/DoomSNESRecomp-pre-lan-handoff.exe.rollback` (1B2CD1B6...).

LAN lobby Start now hands native two-player sessions to the title runtime.
The optional `RNetLanLobby.launch_data` travels as a trailing START and registry
field; old messages leave it empty and old readers ignore it. It is not included
in JOIN_OK/CAPS/discovery advertisements. The title registers a per-start payload
producer through `recomp_netplay_host_set_lan_launch_data`. It generates 40 random
bytes with the existing platform RNG: independent nonzero 64-bit match ID and
32-byte HMAC key, prefixed by native protocol DXL2. It never derives these from
the public lobby session ID, an account token or Discord. LAN control/registry
messages are unencrypted and trust the local network; this does not add end-to-end
identity or confidentiality to them. The START receiver now checks source IP/port
against its selected host before accepting per-start data.

`doom_xband_lobby.c/.h` validate the agreed payload, two-player launch shape and
endpoints before applying native runtime configuration. Invalid/old/online/
spectator/relay launches cannot partially install native settings. The real UI
commits the lobby mod plan, applies this title handoff, and clears the generic
controller-netplay launch descriptor before launching the game. LAN uses the
native two-update lead and forces generic rollback off. Generic controller-sharing
launches remain refused; online lobby Start stays guarded. Discord remains.

Fourteen relevant CTests pass, including fresh credential generation, host/guest
configuration and rejection tests. Changed title C sources pass strict warnings.
`--xband-lobby-link-test` uses the ACTUAL shared lobby callback table (create,
direct join, ready, request_start, fill_launch) in two processes, applies the
title handoff, then performs a real native duel through the handed-off sockets.
`scripts/test_xband_udp_accept.ps1 -Lobby` passes: 120 updates, frags [0,1], zero
link errors, identical full snapshots SHA256
`32B5F269AC7381765DE27827C4C5AF3BD92EF75CABE895020B256544A6CB89C2`.
Evidence: `lan-handoff-native/verified.json`, reports/worlds, build logs and
`lan-handoff-final-ctest.log`. The harness correctly waits for all_ready: LAN
member_count reports two row slots even before a guest occupies its row.
The existing production two-window helper passes again on this executable:
same path for both children, duplicate pair rejected, matching tick-120/240
world checksums, normal exits and zero faults (`native-launcher/verified.json`).
Run its process-count check separately from CTest's same-executable UDP test.

This proves the callback/UDP/native handoff on loopback, not manual GUI flow or
two physical PCs. Both players still navigate the original menu to the same map;
the first game's bootstrap has the existing 15-second peer timeout. Automatic
game boot/wait/error/recovery flow, robust rematches/finish, wider weapons/maps,
actual bot, audio option and eventual co-op remain. No geometry algorithm was
edited. Remaining high-priority integration work is player-friendly startup and
failure handling, followed by the online native relay adapter.

## LAN transport handoff work, 2026-10-24

Verified current executable SHA256:
`1B2CD1B63FE4603B824BA959495ED0DC75B0EE8227D28C119D1F2594978EE956`.
Thirteen relevant CTests pass, including real loopback transport authentication.
Strict C11 -Wall -Wextra -Werror syntax checks pass for the changed transport,
link validator and executable test entry point. A real two-process native duel
with listening host and ephemeral guest completes 120 updates, frags [0,1],
zero errors, byte-identical full worlds (SHA256
`32B5F269AC7381765DE27827C4C5AF3BD92EF75CABE895020B256544A6CB89C2`).
The actual two-window production helper also passes same-executable launch,
duplicate rejection, normal exits, no faults and common tick-120/240 CRCs.
Evidence: `udp-accept-ctest.log`, `udp-accept-native/verified.json`, and
`native-launcher/verified.json` under the usual evidence root. Historical
fixed-peer launcher evidence was retained as `native-launcher-fixed-peer/`.
The current build is in the requested experiment folder; regular build and
geometry source are unchanged, and the 1DA4442C... rollback remains available.

Authoritative lobby source `recomp-ui/src/netplay/recomp_netplay_host.c`,
`arm_lan_launch`, closes its direct-lobby socket before handing the game a
host bind endpoint with no peer endpoint. Guests receive a host endpoint and
bind port zero. The previous XBAND UDP adapter required both nonzero fixed
ports and a preselected peer, so enabling the old lobby Start alone would fail.
This is a required integration gap, not a reason to remove its launch guard.

`DoomXbandUdpListen` now accepts the first source that sends an authenticated
DXL2 guest Hello for its configured match ID/key. `DoomXbandLinkGuestHello`
validates the fixed header, role/type/length and constant-work HMAC comparison;
ROM/map/delay checks remain in the native link. Invalid packets cannot pin an
endpoint. Once pinned, the source cannot be replaced, including by another
socket sending a valid Hello. The discovery key copy is erased at pin/close.
Guest bind port zero is supported; `DoomXbandUdpPort` reports the OS-selected
port. The runtime selects listen mode for a host with no configured peer.

The native two-window launcher now uses this same handoff shape: known host
port, no predetermined guest address, guest bind port zero. Existing direct
fixed-endpoint mode remains supported. `--xband-udp-test` runs loopback-only
transport checks in the same executable, avoiding another network executable
path. CTest includes that check in experiment builds. The headless native pair
test accepts `listen` as host peer; `scripts/test_xband_udp_accept.ps1` tests
authenticated discovery then native combat and full snapshot equality.

Remaining lobby handoff work includes fresh shared credential negotiation,
session identity/version/caps, mod agreement, transferring launch configuration
into the title runtime without activating generic controller-sharing netplay,
and user-facing first-map/start/error/recovery flow. Existing lobby launch has
only a public 32-bit session ID, not a shared secret; do not derive the key from
that ID or silently reuse an account token. Online SFU transport still requires
its own native payload adapter. Discord and generic launch guards remain.

## Native two-window launch from the real UI, 2026-10-24

Current experiment executable SHA256:
`DEBB05A059E071BDD4917CE951F19B240594B868E3B5562F9C797D38EEE85399`.
The previous playable checkpoint is preserved beside it as
`DoomSNESRecomp-play-checkpoint.exe.rollback` (SHA256 1DA4442C... below).

`DoomXbandLaunchTwo` now launches the native engine/link rather than the old
lobby-only prototype. The real launcher button at XBAND > LAN and CLI
`--xband-two-windows` both call this same function. It uses the original executable
path, isolated `local-native-test/host` and guest profiles, first-map boot, two
loopback ports and CryptGenRandom-generated match credentials. Child environment
blocks carry the credentials, without changing the parent's environment or
putting keys on command lines/in files/logs. Both child processes are created
suspended before either starts; a creation failure cleans up those owned children.
Both existing profile locks are checked before refreshing files. A duplicate pair
is rejected while either profile is running. No executable is copied into profiles.
Control/mod/animation preferences are copied initially and then preserved.

The launcher describes this local gameplay path accurately while retaining
Discord and guarding generic online/LAN lobby Start. The two-window .cmd now
calls the executable directly, without PowerShell. Offline checkpoint script
remains available; this is still not a complete multiplayer release.

`scripts/test_xband_native_launcher.ps1` invokes the actual production CLI/helper,
checks both children use the same executable, verifies a second launch is rejected,
and inspects normal exits, no faults and matching authoritative world checksums
at updates 120/240. Test passed on this executable. Evidence:
`build-evidence/xband-engine-20261023/native-launcher/verified.json`, reports/logs,
and `native-launcher-build.log`. The automated run uses dummy video/audio and
bounded real gameplay; interactive UI/focus/controller QA remains open. Windows
WMI was unavailable; the test uses ordinary process handles and the production
profile mutexes instead. PowerShell Start-Process -Wait waits descendants, so
the verifier waits the helper's own process handle before inspecting its children.

## Native modern-control verification after checkpoint

`SimulationCommandTests` now exercises the real retail movement and weapon
routines: player zero strafes while adding +64 mouse yaw, player one adds -128
without movement, and both exact independent angles are verified. Saving and
restoring then sending neutral commands produces identical native RAM without
repeating either turn. Sixty native updates after each selection verify fists
then pistol for player zero while player one retains the pistol. An unowned
BFG request does not set WeaponNext to BFG. Invalid flags, out-of-range slots
and unflagged yaw are rejected without changing the complete saved world.
All 12 relevant tests pass again (`native-modern-command-tests.log`).
This adds verification only; the user's playable checkpoint executable and
shortcuts remain unchanged at SHA256 `1DA4442C6B8F1D81A6FB2BE481F0E3EAA73FA013E903775907F269ECC3E0F286`.
Manual input/visual QA and the broader remaining requirements below are open.

## Playable checkpoint requested by user, 2026-10-24

This checkpoint supersedes the executable/protocol statements below. The user
requested a local build to play and test before resuming development later.
Executable: `build-xband-experiment/DoomSNESRecomp.exe`, SHA256
`1DA4442C6B8F1D81A6FB2BE481F0E3EAA73FA013E903775907F269ECC3E0F286`.
No regular-build executable was replaced. Source changes remain in the working
tree; no commit, publication, account login or external networking was done.

New synchronized commands carry mouse yaw and number-key weapon requests to
each player's private native movement hook (81c1). The local hook cannot consume
these commands; pending host input commits only after a NEW queue entry accepts
it, and remains pending through link stalls. Match mode keeps input capture
eligible while private simulation bypasses the live movement hook. Native menu
input is neutral; entering/leaving match mode clears stale pending requests.
Rollback input state includes match mode. Jump/crouch/map-wheel remain unsupported
in the private match and must still be completed and tested.

Wire versions are now DXL2 envelopes and DXI2 60-byte command payloads, rejecting
old peers. Modern yaw/weapon/flags are covered by packet checksums and HMAC.
Native world/context snapshot formats remain unchanged. Simulation commands are
ephemeral; their applied effects live in native RAM/context. Legacy native-input
APIs wrap zero-modern commands. Renderer/geometry algorithms were not modified.

Verification: all 12 relevant CTests pass, including native simulation, session,
link, modern input adapter and replay history. Link tests now carry relative yaw
and weapon requests through loss/retry traffic and compare a third native world.
Specific real-native assertions for each weapon/yaw case and interactive modern
mouse QA remain useful next work. Build/test evidence: `checkpoint-build.log`,
`checkpoint-tests.log` under `build-evidence/xband-engine-20261023/`.
The rebuilt executable's scripted two-process test passes: checksums match at
120/240/360, separate views/HUD, pistol damage, frag and respawn, both exit 0,
no engine faults (`checkpoint-play-build/verified.json`).

User entry points beside the executable:
`Play XBAND offline.cmd` and `Play XBAND two windows.cmd`, both invoking
`start_xband_checkpoint.ps1` (source in scripts/). They use isolated persistent
profiles under `play-checkpoint`, the existing selected ROM, automatic first-map
boot, same executable path and no sign-in. The pair uses fresh random credentials
and loopback endpoints only. The helper's -SmokeTest mode verifies these same
profiles/boot/launch paths with dummy video/audio and bounded scripted exits.
The pair smoke run completed with matching tick-120/240 CRCs, separate views,
damage and fault=0. This does not replace interactive control/visual testing.
See `START HERE - PLAY CHECKPOINT.txt` beside the executable for instructions.

Resume priorities: verify modern commands in native tests and manual gameplay;
finish synchronized controls and focus/menu handling; connect player-facing
launcher Host/Join to the new engine/link; agree match finish/rematch; broaden
weapon/map/item tests; finish bot and audio options. Online relay/no-port-forward
setup is still pending. Co-op follows finished deathmatch. Discord remains.
Normal lobby Start remains guarded; the old bot panel is not gameplay AI.

## Direct UDP bootstrap and two live game instances, 2026-10-24

Current executable SHA256:
`3E8B23C663D0E8F7AAE1787D3CBB6C324E279907064FD14E1B43C0B9109AFEBB`.
Destination remains `build-xband-experiment/DoomSNESRecomp.exe`.

`doom_xband_link.c/.h` now connects the native session barrier to a bounded
datagram transport. Bootstrap checks ROM, loaded level and input-delay settings,
transfers the host's complete world in 65 independently retried 1024-byte chunks,
acknowledges the chunk bitmap, restores the guest world and agrees Start.
Packets are at most 1076 bytes. The host is authoritative for the initial world;
the guest's local player/weapon timing before bootstrap is not a second seed.
Both sides then queue a two-update input lead, beginning with neutral input,
and advance the same native world through the existing session barrier.

DXL1 envelopes bind match ID, sender, message type, length and payload with
HMAC-SHA256 using a shared per-match 32-byte key. The SHA implementation is the
existing networking library's; the HMAC test matches the public RFC4231 vector.
This authenticates datagrams under the shared key, not a Discord/account identity,
and does not encrypt game state. Keys are supplied explicitly, never taken from
account credentials or printed in diagnostic logs. The UDP adapter exclusively
binds its local endpoint, pins the configured peer address/port, uses nonblocking
I/O, ignores wrong sources and handles transient/oversized UDP receive errors.
No UPnP, STUN, account login or external-server access is performed by this path.

Retries and heartbeats use the caller's monotonic clock. Bootstrap, lost-peer
liveness and stalled-world progress each have a bounded 15-second timeout;
heartbeats alone cannot keep a stalled world alive indefinitely. Corrupt/unsigned
data is ignored before touching a session, incompatible starts fail, and a
verified Bye closes the session. Normal peer quit now freezes the last world
without labelling it an engine fault. Unexpected timeout/I/O/desync remains an
explicit failure. Agreed match completion and rematch recovery are still needed.

`doom_xband_udp.c` reuses the networking library's platform socket primitives.
The opt-in live runtime accepts:

- `DOOM_XBAND_ENGINE_PROBE=1`
- `DOOM_XBAND_UDP_ROLE=host` or `guest` (view is bound to role)
- `DOOM_XBAND_UDP_BIND` and `DOOM_XBAND_UDP_PEER` as explicit IPv4 endpoints
- shared `DOOM_XBAND_UDP_ID` (fresh nonzero hexadecimal match ID)
- shared `DOOM_XBAND_UDP_KEY` (fresh random 64 hexadecimal characters)

These are development controls, not the finished player setup flow. Role mode
selects the private fixed-duration simulation automatically. Input and world
state come through the link; the existing native rendering chain displays the
local view. A local native menu sends neutral local input while the network
world continues. Modern mouse/jump/weapon commands and comprehensive host-menu,
focus, save/restart behaviour are not integrated yet.

`--xband-profile <directory> --config <directory>/config.ini` now allows isolated
profiles under the experiment directory while using the SAME executable path.
This avoids repeatedly copying network executables for local tests. Config,
reports, saves and mod preferences remain separate; the old lobby helper is
retained. The developer helper `scripts/test_xband_udp_live.ps1` prepares two
task-owned profiles, generates an ephemeral key/ID in memory, restores its
environment afterward and runs a scripted loopback pair. It does not sign in.

Verification includes both deterministic loss/reorder tests and actual sockets:

- Eleven relevant CTests pass. The link test transfers the seed under lost,
  reversed and duplicate chunks/datagrams and then matches an uninterrupted
  third native world for 180 updates, including death and respawn. Wrong keys
  time out without restoring/advancing a guest. ROM, level and delay mismatch
  are rejected, modified input fails authentication, and verified peer quit
  closes the other endpoint. New C sources pass strict warning checks.
- Two headless native-world processes using the existing game executable and
  real loopback UDP each complete 120 updates and record frags [0,1]. Their
  complete 66,052-byte world snapshots are byte-identical (SHA256
  `32B5F269AC7381765DE27827C4C5AF3BD92EF75CABE895020B256544A6CB89C2`).
- Two REAL desktop-game processes with isolated profiles, separate cameras,
  controls and animation settings connect, shoot, damage, score and respawn.
  The animated host and classic-pose guest produce matching authoritative
  world checksums at updates 120, 240 and 360. Both exit 0, normal atexit, no
  SEH and no engine fault. Camera coordinates, pistol ammo displays, classic
  marine pose and the frag/respawn are checked from captures and logs. Native
  captured images were visually inspected: each view shows its opponent,
  pistol and HUD, with different animated/classic opponent poses.

Evidence root `build-evidence/xband-engine-20261023/`: `link-ctest.log`,
`link-native-results.log`, `link-final-build.log`, `udp-process-pair/`,
`udp-live-final/` and `udp-live-final-build/`. The last helper run validates the
current executable and self-contained profile preparation. Match quit can leave
one peer with an unconfirmed input-lead tail; compare shared update checksums,
not different final update numbers. A finish barrier remains a required feature.

This is real native multiplayer in the direct development path, NOT completion
of the requested release. Launcher/lobby routing, online relay/no-forwarding,
modern controls, broader weapons/maps/geometry/rotation QA, match HUD and end
rules, multiplayer-only items, audio option, actual bot, saves/restarts and then
co-op remain. Generic controller-netplay lobby launch stays guarded. Discord
functions and the existing geometry rendering algorithms are retained. The
regular build executable remains unchanged.

## Peer input agreement and live fixed-step prototype, 2026-10-24

Current experiment executable SHA256:
`677606BE7E52E4714C5274BF8DEC00AA82CA8E86F5470FFEBD8196AC9E068DFA`.

`doom_xband_session.c/.h` now owns one independent native simulation per peer.
It waits for both inputs for the same absolute tick, then advances once using
the greater agreed field duration (the original XBAND agreement rule). The
56-byte DXI1 datagram explicitly encodes session ID, tick, cumulative input
acknowledgement, sender/player, duration, converted controls, world tick/hash
and packet CRC. Original eight-byte XBAND packet support is unchanged.

Inputs remain immutable after submission. Reordered/duplicate datagrams are
handled without replaying a world tick; conflicting input is rejected. A
32-entry future window also preserves every unacknowledged local input until
the peer confirms receipt. Retransmissions refresh the cumulative ack and world
digest, including recovery when final acknowledgements are lost. A checksum
for a future world tick is compared when that tick is reached; an immediate or
deferred mismatch stops advancement. Session IDs reject earlier-session data,
and shared world snapshot recovery starts with a fresh ID and empty queues.
CRC is corruption/desync detection, not authentication. This layer does not
open sockets, authenticate a remote identity, impose wall-clock deadlines or
replace Discord/lobby transport; those remain integration requirements.

The new native session test runs two separate worlds through 128 updates with
reversed, dropped and duplicate datagrams, retries and differently timed peer
advancement. Their complete serialized worlds match each other and a third
uninterrupted native simulation. This includes real pistol damage, death and
respawn, private views with differing animation settings, and snapshot recovery.
Additional tests cover all 32 unacknowledged inputs under lost acks, immutable
inputs, malformed/role/session/CRC/ack checks, immediate/deferred desync and the
last two uint64 sequence values without wrapping. No network processes run.

The complete simulation backend is now connected to the live native rendering
path in an opt-in offline prototype: set `DOOM_XBAND_ENGINE_PROBE=1` and
`DOOM_XBAND_FIXED_PROBE=1`. It advances one private three-field world update
every three host emulated fields, pausing for the native local menu. At the
native phase-zero boundary it publishes a complete selected-player view and
continues through _RLMisc2 and the existing BSP/render observer. Native render
frequency no longer decides the simulation duration or update count in this
mode. A repeated view suppresses the already-published sound command list;
complete audio delivery/optional SFX still needs integration. Neither the
renderer's geometry algorithms nor the normal build are changed.

Both final real executable runs of `xband_view_route.txt` exit 0, normal atexit,
no SEH/fault/input replacement. View 0 and view 1 each complete exactly 354
private world updates / 1,062 agreed fields, despite different rendering work.
The last published picture is update 353; the next update can finish before
the script quits. In both views the primary controller moves its player,
camera X/Y match that body, the second controller fires only its own ammo,
and the local pistol display agrees with inventory (50,50,50,43). Both actors
finish with 43 bullets. A native captured view was visually inspected and
shows valid corridor geometry, pistol, HUD and the item-pickup message.

Evidence: `session-ctest.log` (10 passing relevant tests),
`session-native-results.log`, `session-final-build.log`,
`runtime-fixed-final-0/`, `runtime-fixed-final-1/`, `fixed-views-verified.json`
under `build-evidence/xband-engine-20261023/`. The view verifier accepts
`-CasePrefix runtime-fixed-final- -Fixed` and checks equal elapsed ticks.
New sources pass `-Wall -Wextra -Werror` syntax checks.

This is still a prototype, not a completed deathmatch release. The fixed mode
currently uses native pad conversion, not the modern mouse/jump/weapon-command
hooks. Actual socket/lobby session setup, peer pacing/retry/timeouts, shared
seed negotiation, broader visual/mod/weapon testing, menu/restart/save behavior,
match HUD/completion, multiplayer-only items, bot and optional audio remain.
Ordinary launches and the existing legacy probe keep their prior behavior.
Online/LAN Start stays guarded; Discord functions remain. Co-op follows finished
deathmatch, as requested.

## Complete native simulation, portable world state and private views, 2026-10-24

Rebuilt experimental executable SHA256:
`E858E08EC9D34E68D38DFBD9F22F13BE22F9CA8038C76266A6D0A9DD5F5EB49C`.
Earlier checkpoint hashes below describe their own builds.

`doom_xband_simulation.c/.h` now drives an isolated native world from retail
_RLMisc (d50f) through timers, tasks, movable states/animations, targeting and
movement, both players/weapons, sectors and _RLMisc2, stopping before BSP (b9fe).
The caller supplies both converted inputs and an agreed duration of 1..15 SNES
fields; a three-field step is the intended nominal 20Hz update. No S-CPU,
host clock, local render camera or presentation callback advances this world.
The fixed nine-entry native task chain and entry opcodes are validated first.
Execution is bounded and a faulted simulation refuses further steps/saves.

The world always selects player zero between steps and initializes the previous
camera/sine values from that body. Per-player damage contexts, canonical aiming
(including props), frag scoring and respawn run inside the same private task.
The caller explicitly supplies the original alive 100-health respawn template;
current damaged inventory is not substituted for it.

The new DXSW v1 world snapshot is 66,052 bytes: a 32-byte header, the current
240-byte engine context block, a 240-byte seed/template block, all 65,536 RAM
bytes and a trailing CRC32. It includes agreed elapsed fields and a ROM CRC32.
Restore rejects incompatible ROMs, corrupt/truncated data, reserved fields,
unsupported task chains, inconsistent context/RAM and inconsistent clocks.
CRC is corruption detection, not transport authentication. Restore creates a
new private world atomically; it does not overwrite a live CPU/audio machine.

`DoomXbandSimulationView` prepares either player's independent native camera,
health/HUD and optional marine poses on a second private RAM/core. It returns
a BSP-entry snapshot for the existing private presentation replay. Animation
and classic firing poses never alter shared world state. Both actors still use
the established native/imported rotation selection when the presentation path
consumes these image numbers. No BSP/portal/geometry rendering algorithm was
changed. This API is a rendering handoff, not yet a live-window integration.

Native fixture verification now covers:

- 100 complete three-field world updates from opposite initial view contexts,
  with identical player contexts and every RAM byte after each step;
- exposed barrel destruction and obstruction-preserved barrel, plus ordinary
  movement, timers, both weapon passes and one shared sector update;
- byte-identical snapshot roundtrip and 60 more variable-duration updates
  matching an uninterrupted world, including strict malformed-state rejection;
- reciprocal close-range native pistol fire: actor zero dies on update56,
  opponent receives one frag, snapshot while dead restores the identical next
  update's respawn, 100 health and 50 bullets (trigger released for inspection);
- both private views and both animation settings completing all six actual
  native build/draw phases at their expected STOP addresses, with the source
  view and complete world snapshot unchanged;
- native diagnostic job history unchanged by private world/aim/view work.

Private jobs now initialize the pipeline with the same technique already used
by the renderer, rather than fake CPU R15 writes that polluted diagnostic job
history. This title-only helper also fixes existing private sight/aim jobs.
The original _XBPlayer resets each actor's RLRGB to rgbNone (-1) every update;
the two-actor adapter now does that too, preventing stale off-screen tint
requests. The native test explicitly seeds distinct tint requests and checks
both are cleared. This change also applies to the existing offline live probe.
The first edit incorrectly treated HUD offset0 ($01d0, displayed ammo) as tint;
the live check exposed this and it was corrected to HUD offset10 ($01da).
The test now verifies the retail SM($ed) RGB-reset instruction at ROM$5565,
distinct tint reset and preservation of the ammo display. The temporary
runtime-simulation-checkpoint/ run and 3DD02D40... executable are superseded
by runtime-simulation-corrected/ and the executable hash above.
The corrected executable's real view1 route exits0, normal atexit, no SEH or
engine fault at132 pair ticks. Camera X/Y matches player1 in all captures;
displayed pistol ammo matches inventory (50,50,50,43). RLRGB is ffff at rest,
0006 during the armor pickup and ffff again in the later captures. Both actors
finish with43 bullets. This verifies the live regression fix, not integration
of the separate non-rendering simulation backend into the live loop.

All eight XBAND tests plus replay-history pass. Sources pass strict C syntax
checks. Evidence: `build-evidence/xband-engine-20261023/simulation-ctest.log`,
`simulation-native-results.log` and `simulation-checkpoint-build.log`.

Integration remains incomplete: the live probe still uses its render-paced
native loop. The new complete simulation/snapshot/view APIs are tested engine
code, not yet connected to the live windows, a peer input barrier or transport.
The prior render-paced viewpoint runs therefore still do not demonstrate
network synchronization. Online/LAN Start remains guarded. Actual bot, match
completion/HUD, multiplayer-only items, audio setting and subsequent co-op
remain required. Discord login functions are retained.

## CPU input isolation and selected-view runtime, 2026-10-24

Current executable SHA256:
`5A5B56F60ED6F77173284BE5488A939637B250AA5BED86598B5B98CB8219392B`.
This supersedes the executable hash in the preceding checkpoint below.

The title now owns a CPU input mailbox (`doom_xband_bus.c`) while the offline
two-player engine is active. All eight converted input bytes are queued by
the CPU bus and sampled once before running either actor. CPU writes therefore
cannot replace off-screen movement or weapon input during an extended GSU task.
HUD/context reads are routed to the selected local player while an opponent or
damage victim is temporarily selected. Native bus-lock/open-bus behavior wins
over the adapter, and unrelated RAM accesses retain their original behavior.
Detach restores the latest CPU input to ordinary native ownership.

The core addition is an optional title-owned CPU RAM adapter, inert by default.
It adds no per-GSU-instruction callback. Its tail fields are outside the unchanged
696-byte architectural save range. Reset preserves it, and all three private
replay paths explicitly clear it. The normal build executable is unchanged.
Full multiplayer snapshot/rewind integration remains unfinished: this mailbox
and the engine contexts are not yet part of a whole-machine session snapshot.

The native engine test injects 640 CPU writes at player and weapon entries over
20 two-actor ticks. Both player contexts and all 65536 world RAM bytes match
the no-injection baseline after normalization to the same selected actor.
Context tests cover queued/masked stores, local HUD reads, native bus locks,
reset, detach and ordinary RAM writes. Replay-history tests assert adapters
are absent from private snapshots. Eight XBAND tests and replay-history pass;
new title sources pass `-Wall -Wextra -Werror` syntax checks.

`DOOM_XBAND_PROBE_VIEW=0` or `1` now selects either native player for the camera,
HUD and primary controller. The second controller drives the other actor.
The return-fire probe also targets the nonlocal actor. Invalid view options
fail closed. This is a developer-only offline selection, not a synchronized
two-window match or completed online transport.

Real executable runs of `tests/xband_view_route.txt` exited normally for both
views, with fault=0 and no input-replaced event. The viewed player moved while
the opponent stayed still; camera X/Y matched the viewed body at all four
captures. Opponent firing left local ammo at 50; local firing lowered it to43.
Both actors finished with43 bullets. View0 ran195 native pair ticks and view1
132: camera/render-driven timing is still not a canonical network clock, and
these runs do not prove cross-view lockstep determinism. A view1 framebuffer
was visually inspected and shows its actual corridor, pistol and HUD.
`tests/verify_xband_views.ps1` validates these captures/reports/logs without
starting any process or using the network. Evidence:
`runtime-view-0/`, `runtime-view-1/`, `views-verified.json` under the evidence root.

The real mailbox barrel run also exits0 at179 pair ticks, with passive actor
ammo50, exposed fixed barrel6b6e removed and obstructed barrel6bae unchanged.
Evidence: `runtime-bus-barrel/`. No network helpers or Discord login were
started. Discord functions are retained. Online/LAN launch remains guarded;
canonical timing/input, synchronized peers, full state/restarts, match rules,
actual bot and audio setting still precede co-op.

## Build destination verification, 2026-10-24

The requested executable is built directly at
`build-xband-experiment/DoomSNESRecomp.exe`. SHA256:
`5BB11F865BC25D786C72E2C40D58E0F1F62BD6DD8EF51361E11DEC06A65DC320`.
The build target is up to date and all eight XBAND CTests pass.
The regular build executable retains SHA256
`FDC18BEC2AF9625B1F56B4B87D4A60BF2D6EB8E1997FF322B9951CDE630753EB`.

Canonical native target construction now gathers movable and fixed shootable
objects, including barrels, with private native projection and sight checks.
Marine poses are normalized privately for aiming. Player drawing uses the
native RAM dispatch pointer so private presentation replays can reach it.

The barrel test previously exposed one unintended bullet spent by the idle
second actor. The weapons-entry hook now restores that actor's captured input.
The latest run recorded one second-actor input replacement at tick 123; player
zero finished with 39 bullets, while the passive second actor retained 50.
It exited 0 at tick 179 with fault=0. This supports the targeted correction,
not a claim of complete CPU/GSU input isolation under every timing.
Evidence is in `build-evidence/xband-engine-20261023/runtime-final-destination/`.
The copied engine log is cumulative; its final probe-armed/shutdown block is
the latest run. The report records normal atexit.

This remains an engine-development build. Online/LAN match launch is guarded;
separate synchronized views, transport/restarts/snapshots, complete match rules,
live bot gameplay and the sound-effects option still require implementation.
It must not be described as a finished multiplayer release.

## Research2 results supplied by the user

The main launcher, local host and local guest reports all show normal atexit,
frame 0 and no recorded SEH exception. Both local logs contain three successful
connections: setup_result=0 and members=2 on ports 58765, 57265 and 50844.
The earlier cycles record peer departure; both final reports record normal quit.
The host lobby registry is absent after exit. These results support working
lobby setup/cleanup, not gameplay or multiplayer performance. They do not prove
that every earlier symptom described as instability has been resolved.

The original reports and logs are retained in
build-evidence/xband-engine-20261023/research2-results/. No new network copies
were launched during this engine work. Tests use an offline GSU executable.

## Implemented engine code

src/doom_xband_engine.c/.h provides two separate player contexts corresponding
to the retail layout and the original _XBGetPlayer/_XBSetPlayer approach:

| Retail RAM | Ownership |
|---|---|
| 001a..0021 | player message state |
| 002a..0067 | player input history, death/eye/face, powerups, inventory counters, weapon state/ammunition |
| 01d0..01eb | player HUD, keys/arms, weapon selection, map/exit/invisibility |
| 01f0..01f7 | player input and built-weapon acknowledgement |
| 018c | currently selected player-object pointer |

Object positions, sector links, global RNG, elapsed frame counters, sound lists
and the rest of the world stay shared. Context writes also update an in-flight
GSU RAM store when it overlaps the new context, preventing a delayed old write
from overwriting the newly selected player. ROM opcode signatures and RAM bank,
size and pointer checks reject unsupported layouts before changing memory.

The damage transaction selects a player victim before the native generic object
damage dispatch and restores the attacker's context afterward. It refuses nested
transactions, context changes, tick completion and serialization while damage is
unfinished. This addresses the original engine's active-player-specific damage
path without pretending that hit selection itself has been restored.

A fixed 240-byte little-endian extra state block stores both contexts, local
view, selected actor, tick count and frag counters, with a version header and
CRC32. Wrong lengths, corrupt bytes, invalid/duplicate object pointers and bad
actor indices are rejected without changing the destination. This is not a
complete CPU/GSU/world snapshot. It must be captured at a completed stage and
still needs integration into the host snapshot format.

The extra-state format is now version 2. Header byte 7 stores a two-bit death
latch. FinishTick follows original _XBRLMain24000 scoring: each new death
awards the opponent one point, including environment/suicide, once until
the victim is alive again. Scores use 15 bits as in the original patch.
Version 1 experimental snapshots are rejected rather than risking a second
credit after restore. Native tests cover a real lethal damage transition,
100 subsequent ticks, a snapshot roundtrip while dead, a new life/death and
simultaneous deaths. These pass along with all four existing XBAND CTests.

## Requested final build and remaining scope

The finished experimental executable belongs in
C:/Projects/DoomSNESRecomp/build-xband-experiment. The existing executable is
still Research2; building standalone tests there does not make it playable.
Keep Discord login functions available. Preserve current single-player
performance and geometry fixes. Finish and verify deathmatch before adding
two-player level co-op with normal enemies and multiplayer-only enemies.
Retain the offline bot and optional multiplayer sound-effects requirements.

Opponent marine presentation must support these combinations:

| Animated marine | Enemy/projectile rotations | Opponent presentation |
|---|---|---|
| Off | Off | Original frontal firing sprite |
| On | Off | Animated frontal sprites |
| Off | On | Firing sprites with directional rotations only |
| On | On | Animated sprites with directional rotations |

This table records requested behavior; live sprite support is not implemented.

## Native tests actually executed

The native test uses a gameplay-idle SRAM fixture captured from the stock
v0.04 runtime with the user's own ROM. The captured map data is necessary:
the initial synthetic context-only fixture did not contain a valid blockmap
and a full native player call consequently failed to return. The final native
test uses the real captured geometry, native object-sector insertion, and a
verified free fixture slot. It is not a production spawn/allocator policy.
No original ROM or captured game data is added to the source/package.

Passing tests cover:

- 1,000 context switches with distinct bytes throughout every context block;
  unrelated/shared world bytes remain unchanged.
- Pending RAM-store capture and preservation across context switching.
- Portable state roundtrip, all 1,920 individual bit corruptions, malformed
  state fields, unsupported code signatures and invalid object pointers.
- Both actors completing native _RLPlayer at 8184 with separate rotation.
- The second actor's native pistol state machine at 854f consuming its own
  ammo across twenty calls while the first actor's ammo remains separate.
- Generic native object damage at 91ef routed to the second actor's health
  and armor, restoring the first actor afterward.
- Per-player invulnerability and lethal damage/death state isolation.

CTest doom_xband_protocol, doom_xband_bot, doom_xband_engine_context and
doom_xband_engine_native all pass. The native fixture is optional/local:
DOOM_XBAND_TEST_SRAM selects it; without it, the separately named context test
does not claim to have executed native gameplay routines. Logs are under
build-evidence/xband-engine-20261023/.

## Still required before enabling match Start

### Native two-player task boundary adapter

DoomXbandTickBegin/Next now sequences player zero and player one in stable
order. Inputs include each actor's joystick, mouse deltas and CPU weapon-build
acknowledgement. The adapter hands off to the shared sector/world phase only
after both native player/weapon calls, then restores the selected local actor.
It rejects nested starts, out-of-order completion and snapshots/FinishTick
while a tick is open. The open task phase is deliberately not serializable.

The native fixture test now hooks the real sector entry at d61f and runs both
full player/weapon routines in one GSU invocation for twenty ticks. Both
actors turn by distinct input deltas and consume their own ammunition. Two
sector-entry callbacks occur per tick, with exactly one shared-world handoff.
The test stops at that handoff; it does not claim to run a full world frame.
Repeating the same inputs with opposite local-view choices produces identical
player contexts and all 65,536 RAM bytes after selecting the same actor.
This tests the native boundary adapter, not live launcher/netplay integration.
Task startup also checks the native player/weapon/sector dispatch pointers and
weapon/sector opcode signatures before changing RAM. A modified sector pointer
is rejected without changing the fixture. The adapter owns no rendering hooks.

The executable rebuilt successfully in build-xband-experiment with the native
component linked, while the existing match-not-ready guard remains. An LTO
warning exposed public C struct declarations included inside the launcher's
anonymous C++ namespace. Those includes were moved to global scope so the
launcher and C bot/protocol implementation agree on their public types.
The final build log has no cross-language type-mismatch warnings. Existing
third-party stb_image compiler warnings remain. This step did not launch a
network process or claim a live gameplay test. Build logs and the expanded
native/CTest results are in build-evidence/xband-engine-20261023/.

This code is compiled into the experimental target only when that executable
is next rebuilt; it does not install gameplay hooks or enable live sessions.
Neither the regular development executable nor the supplied Research2 binaries
were replaced in this step. The match guard remains intact.

Remaining work includes completing live level filtering (including skipped
multiplayer-only objects), marine imagery/options, both targeting lists,
camera/CPU weapon-build handoffs, live respawn integration, complete snapshots
and packet transport. The native allocation/respawn/task components below do
not by themselves prove a finished playable match.
Different local views must not be mistaken for a desynchronization of the shared
simulation. The current standard full-machine/controller netplay cannot simply
be enabled as a substitute for that engine adapter. Sound restoration also
remains unimplemented. These tests establish real native engine groundwork,
not a playable deathmatch or an in-game opponent.

## Level setup, spawning and respawn component

src/doom_xband_level.c/.h reads the active native ROM object list, including
the variable 6/8-byte record layout and original player/deathmatch starts.
All 22 retail maps parse successfully, exposing 143 deathmatch starts. Its
fixed-point BSP sector query agrees with native _RLGetXYSector at 8cc9 for
1,551 cross-campaign points plus 256 fixture points. This validates sector
lookup/metadata across maps, not live gameplay on every map.

The allocator validates sector links, ceiling clearance, nearby solid movable
actors and native allocation counts, then uses an actually free movable slot.
It creates a separate body with frontal firing image 15, links it into its
sector and increments the allocated count. It does not give players native
monster AI/animation processing entries. Inputs/messages are separate. The
native fixture successfully executes the new player's movement afterward.

The deathmatch setup filter validates all sector links and processing entries
before unlinking native monsters and freeing their processing slots. Fixture
verification removes six monsters, updates both counts, safely reuses a freed
slot for the second player and verifies every other RAM byte outside the
specified link/count/kill-total fields remains unchanged. An invalid AI entry
is rejected atomically. The reserved 101st processing-list word is preserved;
it is not a sentinel (the native initializer only initializes 100 entries).
Skipped multiplayer-only items still need to be loaded in the full adapter.

The respawn component restores a dead actor's body and fresh inventory at a
clear start, preserving scores and the selected actor. It requires the death
to have been scored first, so respawning cannot silently discard a frag.
Native lethal-damage tests cover occupied-start rejection, same/cross-sector
relinking, active/inactive victims, fresh ammunition, score preservation and
native movement after respawn. This does not yet include a live respawn UI,
corpse persistence or complete runtime restart handling.

## Opt-in offline running-engine probe

src/doom_xband_runtime.c is compiled into the experimental executable only.
DOOM_XBAND_ENGINE_PROBE=1 explicitly enables a development probe with a passive
second actor. DOOM_XBAND_PROBE_START optionally selects a preferred original
deathmatch start (zero based); blocked positions fall back in cyclic order.
No launcher button or lobby Start route enables this probe. It is not a bot or
a finished match. Ordinary launches do not arm these gameplay hooks.

The first running probe showed that waiting for a fully stopped GSU delayed
setup until pause. Setup now runs at the validated _RLPlayer entry after enemy
processing, with no pending RAM store. A separate native hook test exercises
monster removal/allocation at that running boundary. The corrected full
executable completed the presentation input route (movement, fire, turning,
pause/resume), 210 pair ticks, normal atexit and no engine fault, starting both
actors at 100 health/50 bullets. The first, delayed run is retained separately
as evidence, not counted as successful startup integration.

The probe also supplies the missing native player-draw continuation: retail
PTTRO2SPlayer is null because single-player never draws another marine.
The signature-checked d3da hook continues at d3de with FlipWidth already zero,
using the existing unflipped native object path for frontal image 15. No BSP,
geometry or enhanced renderer implementation is changed.

The final nearby-opponent probe selected original deathmatch start 1 in E1M1.
The supplied input route completed 2,102 fields and 207 native pair ticks,
returned process exit code 0, recorded normal atexit and no SEH/engine fault.
Captured native framebuffers visibly show the frontal marine. Three native
pistol shots consumed only player zero's ammo (50 to 47), damaged player one
from 100 to 58 and left player zero at 100 health/player one at 50 bullets.
This establishes the native local-view target path and damage-context hooks;
it does not prove target selection for the other player's independent view.
Evidence: runtime-target/, runtime-target-report.json and runtime-target.log.

The same executable with the probe explicitly disabled completed the route
with exit code 0, normal atexit and no SEH. At idle/fire checkpoints all four
player-context blocks and the entire movable/fixed object region match the
stock v0.04 fixture byte for byte. Whole SRAM is not identical: other scratch
regions differ, so this is deliberately not reported as a complete simulation
hash/performance regression proof. No network lobby process was launched.

All four XBAND CTests pass with the expanded native suite; the engine/level
test and runtime source also compile with -Wall -Wextra -Werror. The current
experimental executable SHA256 is
4F66817A7E262C05FFCA269BC0A42DE7F084B3FCEAC40F871F08E517AAF3CF87.
The regular development executable and supplied Research2 package were not
replaced. Final gameplay still requires both-view targeting, live respawn and
restart/save handling, HUD/match completion, input/weapon-build handoffs,
network synchronization, marine animation/rotation options, a real bot and
subsequent co-op. The match Start guard remains intact.

## Live respawn and private native second-view targeting, 2026-10-24

DoomXbandEngineScoreDeaths now captures/scores between ticks without advancing
the clock. This includes damage occurring in the preceding shared world pass,
before the retail dead-player action shortcut can request a whole-level restart.
The running adapter respawns scored actors at clear original deathmatch starts.
If all starts are blocked, it suppresses dead-player action input and retries.
The component now also accepts the validated _RLPlayer entry boundary; other
running-core locations and unfinished damage/tick transactions remain rejected.

tests/xband_respawn_route.txt fires long enough to kill the nearby opponent.
The executable completed the route with exit code 0, normal atexit and no fault:
at tick 151 player one respawned at 100 health, player zero retained 100 health
and received exactly one frag. Further shooting did not duplicate the score.
Evidence: runtime-respawn/, runtime-respawn.log and runtime-respawn-report.json.

src/doom_xband_sight.c/.h runs native _RLEnemiesTarget2 at 945c on a private
core/RAM snapshot, stopping before stage 3 at 96ec. It uses the actual BSP,
portal and current sector-height logic rather than rendering another frame.
Tests cover reciprocal nearby visibility, reciprocal obstruction across walls,
and preservation of the entire authoritative SuperFx struct and RAM.

The target helper then uses native sine/cosine tables and native visible-object
projection at c604 in another private core, restricted to the opponent's sector
and object. It stops before trace/raster at c5fc, marks the already sight-checked
object drawn, and runs native FireTarget at 8929 for angle/distance generation.
Thus aiming/spans/angles come from native code; no host floating-point geometry
or additional full BSP/raster pass is introduced. Tests confirm an opponent
behind the second player is culled, and becomes a candidate after turning.

The runtime publishes this opponent target for the non-viewed actor at the
native FireTarget/FireTarget2 boundaries. The viewed actor retains its normal
native target list. Important remaining limitation: the helper currently covers
the other player only, not shootable fixed props such as barrels. Independent
view selection/input routing and full target-list support are still required.

DOOM_XBAND_PROBE_RETURN_FIRE=1 turns the probe opponent toward the local player
and holds native fire input. This is a stationary integration probe, not bot AI.
The real executable completed 2,109 fields/175 pair ticks with exit code 0,
normal atexit, no SEH and no engine fault. Player one killed player zero and
received one frag; player zero respawned at 100 health at tick 53. Subsequent
fire at the now-obstructed opponent did not cause more damage. Both actors'
ammo counters changed independently. Evidence: runtime-return-fire/,
runtime-return-fire.log and runtime-return-fire-report.json.

The current experimental executable SHA256 is
60FFF96C1D4A1C6D445DBE5A10C490F85B8C122E3377E714F34B0FD90A664FA8.
Four expanded XBAND CTests pass. Target/runtime sources compile under
-Wall -Wextra -Werror. No network lobby/account operation was performed and
Discord functions remain. No BSP/geometry/enhanced renderer code was edited.
This remains an opt-in offline probe, not a finished public multiplayer build.

## Independent second-seat controls

src/doom_xband_controls.c/.h converts the runner's packed pad order to SNES
JOY bits and ports the joystick branch of the reference ConvertJOY routine.
It retains action/strafe bits, converts directional buttons into native mouse
velocities, and owns turn history through that actor's existing input context.
The source's two arithmetic shifts make running turn acceleration 1.25 times
normal despite an older nearby comment saying 1.125; the code follows the
instructions. Run-strafe uses its direct 1.5-times velocity without turn clamping.

The runtime reads g_snes->input2_currentState at the native task boundary.
This is the emulated frame input after keyboard/gamepad buttons/axes/script
sources are combined, rather than the earlier keyboard-only callback. The
viewed actor still uses its native CPU conversion; canonical two-peer input
routing and physical-controller testing remain outstanding. Off-screen weapon
type acknowledgement is derived from that actor's own context.

The new controls test checks pad order, forward/reverse speeds, run speeds,
turn acceleration/reversal/clamps, strafing transitions, opposing-button priority
and independent actor history. Five XBAND CTests pass. Controls/runtime sources
also compile with -Wall -Wextra -Werror.

An initial constant-pad probe verified movement. The stronger final test,
tests/xband_pad2_route.txt, uses ordinary `press p2:...` script input through
the host frame path, with no pad override. Player one moved from (1064,-3560)
to (1064,-3012), then turned from 4000 to f79a and fired seven shots (50 to 43
bullets). Player zero stayed at (1056,-3616), angle 4000, health 100 and 50
bullets. The 1,781-field/183-pair-tick run returned exit code 0, normal atexit,
no SEH and no engine fault. Evidence: runtime-seat2/, runtime-seat2.log and
runtime-seat2-report.json. This verifies the host second-seat path, not a
physical gamepad, separate view, or network connection.

DOOM_XBAND_PROBE_PAD2 is an optional developer-only constant runner-pad mask
for isolated tests; ordinary probe controls use the real second input seat.
No launcher/gameplay menu setting exposes this override. The final executable
SHA256 at this checkpoint is
933F635F9CF6229BA531033A987EB949B60F3E641A21471F73F149103417AD39.
The regular development build remains unchanged. The finished deathmatch,
sprite animation/rotation settings, full bot and later cooperative mode remain
the active objective; network match Start is still guarded.

## Marine animation preference and rotation assets

The XBAND launcher now offers `Animate opponent marines`. Shared settings
read/write code preserves both this preference and the existing sound-effects
preference, including older files containing only MultiplayerSoundEffects.
The sound preference is still labelled planned; this step does not claim to
have finished multiplayer audio scheduling. The animation setting is consumed
by the current offline engine probe; network gameplay remains unavailable.

Native pose selection uses PLAYA1/B1/C1/D1 for walking, PLAYE1/F1 for firing,
PLAYG1 for pain and PLAYN0 for the dead pose. Standing uses PLAYA1. With
animation disabled every actor keeps the original frontal firing image 15.
The engine now resets each actor's native per-update hurt latch as original
_XBPlayer does, allowing damage/pain handling for both contexts each update.
Pose phase comes from serialized engine tick count and existing player/object
state, with no additional unsaved animation timer.

Only experimental builds add PLAY frames to the existing PC rotation importer
and permit native player-type images 0..25 in its sprite capture path. The
regular rotation mapping/cache are unchanged. Experimental imports use a new
xband-v3 cache so an older enemy-only cache is not overwritten or mistaken for
a complete marine bank. Directional player assets come from the same user's
full Doom IWAD required by the existing rotation option; no IWAD/ROM assets
are added to a distributable package.

The requested combinations are implemented in the probe/capture path:

| Animation | Enemy/projectile rotations | Marine presentation |
|---|---|---|
| Off | Off | Native frontal firing image 15 |
| On | Off | Native animated frontal poses |
| Off | On | PC firing-frame directions only |
| On | On | PC animated-frame directions |

Eight XBAND CTests now pass. New checks cover preference compatibility and
roundtrip, pose selection, import of all marine frames in eight directions,
and 12 real retail pose headers x 8 camera directions through the existing
DoomResolutionRotateSprite selection function. The native-only fallback is
also tested after disabling imported rotations. This is renderer-path testing,
not a claim of completed visual QA for all network sessions/mod combinations.

Two real executable runs completed the second-seat route: both returned 0,
normal atexit, no SEH and no engine fault. Animated captures show frame 0 at
rest, frame 6 while moving and frame 12 while firing; the native standing
marine was visually inspected. The classic run holds both actors at image 15
through all four captures. Evidence: runtime-marine-animation/ and
runtime-marine-classic/, with their corresponding reports/logs. Sources compile
with -Wall -Wextra -Werror; the final game build has no LTO type mismatches.

The current experimental executable SHA256 is
1728DCD91C6C5E3E2DD6AC5060723E5B91B6F2D59028F9BD6CF592CA653ABAC1.
Network sessions must still canonicalize target geometry or require shared
animation settings: the retail viewed-player target path uses projected native
sprite spans. Do not assume mismatched animation preferences are already safe
for deterministic peers. Full prop targeting, synchronized sessions, restart and
snapshot handling, HUD/match completion, real bot, audio option and later co-op
remain required before calling the build finished. No BSP or geometry algorithm
was edited, the regular build executable is unchanged, and Discord is retained.
