# XBAND Research2: lobby stability, local testing and bot planner

This remains a lobby/bot-development prototype. It does not implement an
in-game two-player Doom match, an opponent in Doom, or multiplayer sound effects.

## Investigation

The supplied Research1 folder's last_run_report.json records a normal launcher
quit at 2026-10-23T18:26:53Z, frame 0, no SEH exception. It is the most recent
run only and cannot establish what happened during an earlier start or hang.
An evidence copy is preserved under build-evidence/xband-research2-20261023/original.

Code inspection reproduces the reported Start failure: request_start arms the
LAN session, np_try_launch commits a LAUNCH action, the launcher is destroyed,
then main's XbandNotReady guard refuses the unimplemented two-player engine.
The refusal only reached stderr in this Windows GUI build. No gameplay was
ever implemented in Research1; accepting lobby Start was misleading behavior.

Research2 blocks host Start BEFORE request_start changes the transport or sends
a launch to the guest. It keeps the lobby open and shows the reason in the room.
Incoming launch notifications are refused before closing the launcher as well.
The runtime guard remains as a backstop for direct/environment startup.

Launcher quit and rejected starts previously returned before gameplay cleanup.
The experimental main now explicitly shuts down the lobby on every normal
return, notifying peers/removing its registration. Backend shutdown is now
idempotent. This fixes the verified cleanup gap; it does not establish that
every symptom described as instability has been reproduced or fixed.

The original shared Research1 folder and the regular build executable are not
overwritten by this package.

## Two windows on one PC

Extract the complete package into a writable folder. Double-click
`Start two local windows.cmd`, or use XBAND > LAN > Open two local lobby windows.
It prepares two isolated profiles under local-test-research2/host and /guest,
then starts the bundled GUI in each profile. Host and guest have separate
config.ini, rom.cfg, mods state, reports and saves. Existing profile settings
are retained on later launches. No ROM data is copied. A selected ROM's path
may be passed to the profiles so it need not be selected twice.

The helper selects a free loopback UDP port. Host opens a two-seat local lobby;
guest waits for that host's ready marker, then joins 127.0.0.1. Names are Local
Host and Local Guest. Windows open side by side. No Discord login, internet
lobby server or router forwarding is used by this local setup. The actual lobby
transport is used, not a simulated member list. Close BOTH windows before
starting another pair. Each profile has a process lock so another instance
cannot race its configuration/report/save writes.

Use lobby Start to test the visible refusal; it should keep both windows open.
Use Leave Lobby or close a window to check peer cleanup. Each profile records
setup results and membership changes in xband-local-test.log. Send both logs
and both last_run_report.json files when reporting a problem. Do not send ROMs,
save states or account files. Two-PC LAN testing still uses the ordinary LAN
browser; both PCs need the same Research2 build version.

## Bot progress

doom_xband_bot.c adds a deterministic decision layer, replacing the old looping
movement sequence as the useful bot-development path. It has bounded BFS routes
on up to 32x32 walkability grids, conservative wall/corner line of sight,
aim-gated firing, last-seen target memory, patrol, obstacle avoidance, low-health
and empty-ammo retreat, confinement detection and a dead state. Hidden target
positions are not consulted until visible. Its private RNG and decision state
are explicit; no host clock, global rand or direct writes to Doom RAM are used.

XBAND > Offline bot shows a navigation preview. Green is the planner, red is
a test opponent, gray cells are walls. Run/reset it and toggle low health,
no ammo or hidden opponent. The planner's requested grid route is drawn;
this is not Doom collision/physics or a replacement game engine. The packet
codec test is still available. The sound checkbox remains a planned preference.

Integrating this planner with real Doom map observation, the restored second
player, native movement/weapons/damage and serialized multiplayer state remains
necessary. See XBAND_EXPERIMENT.md for the original patch findings.

## Validation

Build/test evidence lives in build-evidence/xband-research2-20261023/. Unit tests
cover original checksum packets plus maze routing through a gap, wall sight,
aimed fire, retreat, death, confinement, bad map dimensions and 1,000 deterministic
steps with different hidden-opponent coordinates. Real two-process lobby and
launcher checks, and single-player regression results, are recorded separately
there; unit tests alone do not establish playable multiplayer.

The packaged build passed real two-process loopback setup with both peers
reporting two members. A captured host Start attempt kept the launcher open
and displayed the engine-not-ready explanation. Three additional reopen/quit
cycles cleaned up their host registration. The final executable also passed
duplicate-profile and concurrent-pair rejection checks without changing the
active profile's configuration. No network-test processes remain running.

Native and widescreen single-player routes on the final executable both match
the v0.04 reference simulation trace:
4CB1E6B5449706861D305098220163CB1B40AEA4BF9270F1AF8040C1EB77A71F.
The bot's real launcher preview reached Attack after navigating the wall and
recorded a shot. The source still does not provide an in-game opponent.

Several separately extracted executable paths were used during validation.
Windows displayed firewall permission prompts for these network-test copies.
Testing was stopped; no firewall rules/settings were changed by the agent.
Normal repeated local tests reuse the two profile executable paths.
