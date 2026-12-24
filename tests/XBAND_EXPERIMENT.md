# XBAND research experiment 1

Historical Research1 notes. See [current build status](XBAND_CURRENT_STATUS.md)
for the playable multiplayer implementation and its validation evidence.

This is an isolated setup/protocol prototype, **not playable XBAND multiplayer**.
The existing development executable in build/ is not replaced. Configure with
DOOM_XBAND_EXPERIMENT=ON in build-xband-experiment; that option is OFF by default
and refuses mixing with the diagnostic/editor builds. Async presentation and
IPO remain enabled. The only launcher modification is guarded by this option.
The precompiled experiment uses dashboard ROM selection rather than the SDK
generation wizard; discovering the parent repository's absent src/gen directory
must not force this already-built binary to regenerate with different options.

## What works in this prototype

- XBAND dialog with separate Online, LAN and Offline bot tabs.
- Existing lobby/network framework linked for Online/LAN setup, with a distinct
  experimental build version to avoid mixing it with release rooms.
- Both title launch gates refuse multiplayer, including direct/environment
  launch. Controller sharing is not presented as two-player Doom.
- Original eight-byte packet encoding, decoding and checksum arithmetic.
- Deterministic input-only bot packet test (10,000 packets from the UI).
- Persistent requested sound-effects checkbox, explicitly marked planned.

The bot does not spawn into Doom. The sound preference has no effect on
gameplay in this prototype. No game-side XBAND patch is applied yet. Online
relay/server availability and real two-machine lobby interoperability are not
verified; no service was deployed or published.

## Original sources examined

ArchiveBKUP/HD/source/XBAND/PATCH/DMPATCH.S is Catapult's OS-facing wrapper.
It installs interrupt handlers, handles the modem OS and calls the game.
gamepatch.s and XBCOMM.S supply OS/common communications support.

doom-fx-reference/source/xbpatches.a contains the Doom-specific mechanics:

- xbpRAGE2P: CPU/GSU patch points, deathmatch objects and monster filtering.
- _XBRLInit: all keys, frag HUD, and `lda #$0000; sta _SoundsOn`.
- _XBGetPlayer/_XBSetPlayer: independent health, armor, inventory, weapon
  animation/state/ammo, player input history, powerups, messages and face state.
- _XBPlayer/_XBMisc2A/_XBMisc2B and _XBRLMisc2: run two players in a shared
  world and restore the local viewpoint before final rendering.
- _XBDamageObject: switch the victim's player context for native damage.
- _XBBuildTargetList: transmit the aimed target, not only controller buttons.
- _XBRLReSpawnPlayer: remove from the old sector list, select deathmatch spawn,
  reset player state and reinsert into the new sector.
- _XBRLMain20000: packet exchange, synchronization checks, negotiated field
  interval, player input conversion and frag counting.

xbram1.a declares two complete player context blocks; these must be mapped
to the verified retail layout rather than copied to the archive's addresses.
xbinit.a implements level selection and match end checking at five frags.
Its one-player practice path is not an AI opponent. A bot is new development.

## Packet contract implemented

From xband.i, Packet_Size=8. From xbpatches.a _XBRLMain20000:

| Byte | Meaning |
|---|---|
| 0..1 | controller bits (`JOY1 & $eff0`), controller/mouse flag at bit 12,
  and elapsed fields in low nibble (source clamps to 10) |
| 2..3 | target object from the local targeting list |
| 4 | built weapon type |
| 5 | synchronization value from both player objects and RNG index |
| 6..7 | checksum |

All words are little endian. xbcomm.a _XBSendPacket48 computes LSR, ADC #$524c,
EOR word1, ROR, SBC word2, retaining the 65816 carry between instructions.
The decoder rejects wrong size/checksum without changing its output argument.
The prototype bot emits valid packets with target-list sentinel 1. It does not
claim to make meaningful game decisions or validate a Doom world simulation.

## Why the archive binary is not applied directly

ArchiveBKUP/HD/compbi contains XB.bin, XB.BNK, XB.SEC and YTP.sfc. XB.BNK maps
the code to E00210; XB.SEC records its RAM layout. That layout was linked
against an archived engine revision. The archived YTP.sfc differs from the
user-supplied retail USA ROM at 637,519 bytes, including engine entry code.
The reference renderer already documents that later source function addresses
differ from retail. The compiled patch's absolute calls/GSU trampolines cannot
be treated as compatible with the retail ROM or its generated native code.
The archive's ROM and XBAND OS ROM are not packaged with this experiment.

## Work required for playable matches

1. Map all required native CPU/GSU routines, pointer tables and RAM fields to
   the USA ROM with opcode/signature checks. Reimplement or relocate the game
   patch; ordinary controller netplay cannot substitute for it.
2. Restore two player contexts, level filtering/starts, target lists, per-player
   movement/weapons/damage, sector-list membership, frag HUD and respawn.
3. Serialize the new state in snapshots, save states and state digests. Use a
   separate state format so experimental saves cannot corrupt release saves.
4. Connect actual game packets to transport. Keep simulation independent of
   local rendering and test both viewpoints. Current modern mouse hooks alter
   guest state locally: either serialize those inputs or disable them for
   network matches until a synchronized representation exists.
5. Implement the opponent's deterministic perception, navigation and decisions
   using the same input/target contract. A looping pad sequence is not a bot.
6. Restore effects by controlling _SoundsOn at the correct native point and
   verify both players' weapon/pain/item events, queue limits and sound ordering.
7. Test two independent processes on LAN and a reachable relay with both clients
   behind NAT, including disconnect/timeouts/desync. The framework's server
   relay path avoids requiring forwarded player router ports when reachable;
   no public relay service is created by merely compiling this option.

The first gameplay acceptance test must prove both players can move/shoot in
one world, see the correct opponent, take damage, die and respawn while the
two simulation digests agree. Single-player trace equivalence alone does not
prove multiplayer works.

Local build, test and source inventory evidence is in
build-evidence/xband-experiment-20261023/.

## Verification of the packaged prototype

- CTest doom_xband_protocol passes. A separate warning-clean C11 build passes
  65,536 packet roundtrips/checksum-oracle comparisons, single-bit corruption
  rejection samples, invalid-length/output preservation and deterministic bot
  packet checks.
- Hidden real-OpenGL launcher captures verify the new dialog and mode tabs.
  The Offline bot button displays 10,000 validated packets. Ticking sound
  writes MultiplayerSoundEffects=1 to the experiment's own settings file.
- Direct SNES_NETPLAY=1 startup returns exit 1 with the explicit engine-not-ready
  reason; it does not silently start ordinary controller sharing.
- Extracted package runs complete the native and widescreen gameplay routes.
  Both simulation trace SHA256 values match the v0.04 reference:
  4CB1E6B5449706861D305098220163CB1B40AEA4BF9270F1AF8040C1EB77A71F.
  No renderer/worker failures were observed. This does not measure a multiplayer
  framerate or prove networking/engine correctness in a real match.
- The existing build/DoomSNESRecomp.exe remains byte-identical (SHA256
  FDC18BEC2AF9625B1F56B4B87D4A60BF2D6EB8E1997FF322B9951CDE630753EB).
- The online browser reported it could not reach the lobby server here.
  Internet connectivity and two-device LAN sessions have not been verified.
