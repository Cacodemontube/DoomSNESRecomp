param([ValidatePattern('^DoomSNESRecomp-[a-z0-9-]+-test\.exe$')][string]$Executable='DoomSNESRecomp-native-boot-test.exe',
      [ValidatePattern('^playable-[a-z0-9-]+$')][string]$Name='playable-native-vote',[switch]$IncludeLibjuiceSource)
$ErrorActionPreference='Stop'
if($Executable -like '*-fixture-*'){throw 'Fixture executables cannot be packaged as playable checkpoints'}
$root=Split-Path -Parent $PSScriptRoot
$build=Join-Path $root 'build-xband-experiment'
$source=Join-Path $build 'playable-ingame-vote'
$candidate=Join-Path $build $Executable
$destination=Join-Path $build $Name
if(-not (Test-Path -LiteralPath $candidate -PathType Leaf)){throw 'Build the candidate first'}
if(Test-Path -LiteralPath $destination) {
    if(@(Get-ChildItem -LiteralPath $destination -Force).Count){throw 'Checkpoint already exists; choose a new name to preserve it'}
} else {New-Item -ItemType Directory -Path $destination | Out-Null}
# Explicit allowlist: keep reports, saves and active child profiles in place.
foreach($entryName in 'assets','mods','config.ini','keybinds.ini','rom.cfg','xband-experiment.ini',
                 'xband-probe-config.ini','Play XBAND offline.cmd','Play XBAND two windows.cmd') {
    Copy-Item -LiteralPath (Join-Path $source $entryName) -Destination $destination -Recurse
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'start_xband_checkpoint.ps1') -Destination $destination
Copy-Item -LiteralPath $candidate -Destination (Join-Path $destination 'DoomSNESRecomp.exe')
if($IncludeLibjuiceSource) {
    $vendor=Join-Path $root 'snesrecomp/lib/recomp-net/third_party/libjuice'
    if(-not (Test-Path (Join-Path $vendor 'DOOMSNESRECOMP-CHANGES.md'))){throw 'Modified libjuice source is missing'}
    $notices=Join-Path $destination 'licenses';New-Item -ItemType Directory -Path $notices | Out-Null
    Copy-Item -LiteralPath (Join-Path $vendor 'LICENSE') -Destination (Join-Path $notices 'libjuice-LICENSE.txt')
    Copy-Item -LiteralPath (Join-Path $vendor 'DOOMSNESRECOMP-CHANGES.md') -Destination $notices
    Compress-Archive -Path (Join-Path $vendor '*') -DestinationPath (Join-Path $notices 'libjuice-source.zip')
}
$hash=(Get-FileHash -LiteralPath $candidate).Hash
if((Get-FileHash -LiteralPath (Join-Path $destination 'DoomSNESRecomp.exe')).Hash -ne $hash){throw 'Executable copy differs'}
@"
XBAND checkpoint: native voting music, transitions and direct level loading

Open DoomSNESRecomp.exe for the launcher. Before starting a multiplayer session,
choose Original shooting sprite or Animated player sprite in the XBAND panel.
The Rotations mod controls viewing angles in both modes. Multiplayer sound
effects are optional; these preferences apply to the next session.

Double-click Play XBAND two windows.cmd to test two players on this PC.
Click a window to control that player. Release held buttons when voting opens.
Use Up/Down to select a level and Enter or Fire to confirm. Matching choices
load that level; different choices run the slowing level lottery. The current
choices confirm automatically after15 seconds. Native music preparation occurs
before voting; it does not consume the voting timer. Level names zoom into
place, with pickup beeps while choosing/cycling and a switch sound on selection.
The selected map loads directly. Both marines use the map's deathmatch starts.

During play, classic keyboard controls use arrows and A to fire. With Modern
keyboard/mouse enabled in Mods, use WASD, mouse and left-click. Each window
uses its own Controller1. Close BOTH windows before launching another pair.
For separate PCs, host/join a LAN lobby; both players need the same build.
The native FRAG status bar shows your score. Select unlimited play or a5,10,
or20frag limit in the launcher. A level exit or the chosen limit fades to
black and returns both players to the in-game level vote. Multiplayer cheats
are disabled. Single-player uses its regular starting position.

Play XBAND offline.cmd starts the basic Hangar bot. Its navigation still needs
work. Other offline maps are available in the XBAND panel. Optional offline
voting lets the bot pick a map too; different votes run the XBAND lottery.
Discord login is retained. Online two-player deathmatch uses a compatible
lobby service and ICE, with TURN relay when the service supplies credentials.
Full-game loopback direct checks passed; separate internet connections still
need field testing. A longer forced-relay check caught a switch to a direct
path, so this build does not establish sustained relay-only behavior.
Co-op remains unfinished; consult this checkpoint's specific test evidence.

This is a separate local checkpoint. Previous builds and rollbacks are intact.
It uses your selected ROM path; no ROM is included. It has not been validated
on your friend's hardware. Existing geometry and performance fixes are retained.

Executable SHA256:
$hash
"@ | Set-Content -LiteralPath (Join-Path $destination 'START HERE.txt')
@{path=$destination;source=$candidate;sha256=$hash;createdUtc=[DateTime]::UtcNow.ToString('o')} |
    ConvertTo-Json | Tee-Object (Join-Path $destination 'checkpoint.json')
