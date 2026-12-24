XBAND ICE transport checks
==========================

This standalone CMake project tests the title's raw ICE `DoomXbandLinkIO`
adapter against recomp-net/libjuice. It does not open the public lobby, sign
into an account, or enable online launch in the playable checkpoint.

Configure with `RNET_ENABLE_ICE=ON`, `RNET_LIBJUICE_ROOT` pointing to the
repository-pinned libjuice source, and `DOOM_XBAND_TEST_SRAM` pointing to a
native gameplay SRAM fixture. `Doom (USA).sfc` is read locally from the project
root; neither that ROM nor the fixture is distributed by these tests.

Build `doom_xband_ice_test`, then run CTest in the configured directory.
`DOOM_XBAND_TEST_TURN=ON` enables a TURN server in this isolated test dependency
only. The server binds 127.0.0.1 on an ephemeral port, lives inside the test
process, and is destroyed at completion. The relay test requires both peers'
selected candidate paths to report `relay` before testing native gameplay.

Checks cover bidirectional opaque datagrams, packet-size bounds, dropping a
datagram that cannot fit the caller's buffer, close/reopen, wrong-key ballot
rejection, a valid in-game ballot, connection ownership transfer into the
native link, seed synchronization, and matching full world checksums after
120 native updates. A second build with ICE disabled checks refusal rather
than silently falling back to an unsupported transport.

Native match IDs/keys are derived from the negotiated host/guest ICE
username/password pairs, a domain string, and the lobby's launch session ID.
Tests require both roles to derive identical credentials and require a changed
lobby session ID to produce a different key and match ID. Both direct and
forced-relay native integration use these derived credentials. The public
match ID is derived separately from the key; no key prefix is exposed as an ID.
The signaling service must bind ICE offers/answers to the intended seated
peer. This adapter does not authenticate a Discord account, encrypt game
packets, or replace transport security for the signaling connection.

The integration test holds both simulations at tick 120 while the slower peer
catches up before comparing checksums. Advancing both without that barrier can
leave their current tick counts one apart indefinitely despite correct sync.

These are loopback transport tests. They do not prove public signaling,
Internet NAT traversal, deployment/availability of a TURN service, separate
household play, online session credential exchange, or launcher integration.

`doom_xband_online_handoff` separately exercises the title's lobby handoff for
both host and guest. It fakes the lobby service calls while using real ICE
agents and sockets. It checks addressed signal delivery, role mapping, derived
credentials, native IO, stale-room/spectator rejection, missing required TURN
credentials, and cleanup. It does not simulate a public WebSocket service.
The native-online build routes compatible two-player online launches into the
title-owned handoff. Builds without ICE refuse with a specific message. The
`DOOM_XBAND_ONLINE_TEST=1` switch only enables automatic loopback UI actions
used by the full-application fixture; normal online launch does not require it.

Full-application loopback check
-------------------------------

`scripts/test_xband_online_lobby.ps1` starts the Python WebSocket fixture in
`scripts/xband_lobby_fixture.py` and two isolated game profiles. The launcher
uses its real room/create/join/start callbacks; the real recomp-net client
carries addressed ICE signals through the fixture. Native intermission/voting
then transfers the same connection into gameplay. The verifier requires both
normal exits, equal lottery results, and equal world CRCs at ticks 120/240.
It checks the candidate executable hash and saves the server operation trace
without SDP/password payloads. It does not contact the public lobby service.

The loopback-only `RNET_TEST_NO_ACCOUNT=1` switch routes SDK account storage to
an empty file in each fresh profile, so a test cannot resume the installation's
saved account. Ordinary launcher use keeps its existing Discord login path.

Build `doom_xband_turn_fixture` in this isolated project with
`DOOM_XBAND_TEST_TURN=ON`, then pass `-ForceTurn` to the PowerShell check for a
full-application relay run. The local server mints fixture credentials and
marks the launch relay-only. The verifier requires `path=relay required_turn=1`
in BOTH game profiles, rather than treating a successful direct connection as
a relay test. All fixture processes are bounded and cleaned up by the script.

The 2026-10-27 `coop-online-relay1-20261027` full-application run caught a
delayed path change from relay to `prflx` and correctly failed this gate.
The SDK's forced-relay option filters signaled candidates; libjuice 1.7.2
still retains local host candidates and can discover a direct path during
checks. Short adapter tests do not establish that a long session remains
relayed. Keep this failed evidence when evaluating relay support.

Pass `-Cooperative` to test host-selected co-op with the guest's saved
preference deliberately left on deathmatch. Both peers must report the
requested native mode and matching multiplayer object allocation counts.
