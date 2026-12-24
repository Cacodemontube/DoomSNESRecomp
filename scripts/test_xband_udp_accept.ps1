param([switch]$Lobby,[ValidateRange(0,21)][int]$HostVote=0,[ValidateRange(0,21)][int]$GuestVote=0,[switch]$Finished,[switch]$Rematch)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$exe=Join-Path $root 'build-xband-experiment/DoomSNESRecomp.exe'
$caseName=if($Lobby){'lan-handoff-native'}else{'udp-accept-native'}
if($Finished){if($Lobby){throw 'Finished fixture testing uses the direct transport path'};$caseName='round-finished-udp'}
if($Rematch){if($Lobby -or $Finished){throw 'Rematch diagnostic uses its own native exit scene'};$caseName='round-rematch-udp'}
if($Lobby -and ($HostVote -or $GuestVote)){$caseName+="-votes-$HostVote-$GuestVote"}
$evidence=Join-Path $root "build-evidence/xband-engine-20261023/$caseName"
New-Item -ItemType Directory -Force $evidence | Out-Null
$probe=Start-Process $exe -ArgumentList '--xband-udp-test' -WindowStyle Hidden -PassThru
if(-not $probe.WaitForExit(10000)){throw 'UDP transport acceptance test timed out'}
$probe.WaitForExit();$probe.Refresh()
if($probe.ExitCode -ne 0){throw "UDP transport acceptance test failed: $($probe.ExitCode)"}
$reservation=New-Object Net.Sockets.UdpClient([Net.IPEndPoint]::new([Net.IPAddress]::Loopback,0))
$port=$reservation.Client.LocalEndPoint.Port;$reservation.Close()
$id=[Guid]::NewGuid().ToString('N').Substring(0,16)
$rom=Join-Path $root 'Doom (USA).sfc'
$fixture=Join-Path $root 'build-evidence/xband-engine-20261023/native-fixture/gameplay-idle.sram.bin'
$ticks=120
if($Rematch){$ticks=40}
if($Finished) {
    # A terminal native-state fixture; this verifies transport/result handling,
    # not physically reaching and pressing the level's exit switch.
    $ram=[IO.File]::ReadAllBytes($fixture);$ram[0x1e8]=11;$ram[0x1e9]=0
    $fixture=Join-Path $evidence 'terminal-native.sram.bin';[IO.File]::WriteAllBytes($fixture,$ram);$ticks=0
}
$command=if($Lobby){'--xband-lobby-link-test'}else{'--xband-link-test'}
if($Rematch){$command='--xband-rematch-link-test'}
$hostArgs=($command+' host "{0}" "{1}" 127.0.0.1:{2} listen "{3}\host.json" {5} {4}') -f $rom,$fixture,$port,$evidence,$id,$ticks
$guestArgs=($command+' guest "{0}" "{1}" 127.0.0.1:0 127.0.0.1:{2} "{3}\guest.json" {5} {4}') -f $rom,$fixture,$port,$evidence,$id,$ticks
$priorVote=[Environment]::GetEnvironmentVariable('DOOM_XBAND_TEST_VOTE_LEVEL','Process')
try {
    $env:DOOM_XBAND_TEST_VOTE_LEVEL=[string]$HostVote
    $hostPeer=Start-Process $exe -ArgumentList $hostArgs -WindowStyle Hidden -PassThru
    $env:DOOM_XBAND_TEST_VOTE_LEVEL=[string]$GuestVote
    $guestPeer=Start-Process $exe -ArgumentList $guestArgs -WindowStyle Hidden -PassThru
} finally {[Environment]::SetEnvironmentVariable('DOOM_XBAND_TEST_VOTE_LEVEL',$priorVote,'Process')}
foreach($process in @($hostPeer,$guestPeer)) {
    if(-not $process.WaitForExit(30000)){throw 'Native listening-host/ephemeral-guest test timed out'}
    $process.Refresh();if($process.ExitCode -ne 0){throw 'Native listening-host/ephemeral-guest test failed'}
}
$a=Get-Content (Join-Path $evidence 'host.json') -Raw | ConvertFrom-Json
$b=Get-Content (Join-Path $evidence 'guest.json') -Raw | ConvertFrom-Json
if($a.ticks -ne $ticks -or $b.ticks -ne $ticks -or $a.error -or $b.error -or $a.crc32 -ne $b.crc32){throw 'Native worlds did not match'}
if($Finished -and (-not $a.roundEnded -or -not $b.roundEnded -or -not $a.roundConfirmed -or -not $b.roundConfirmed)){throw 'Final round was not agreed'}
if($Rematch -and ($a.round -ne 1 -or $b.round -ne 1 -or $a.roundEnded -or $b.roundEnded)){throw 'Peers did not complete a rematch'}
$hashA=(Get-FileHash (Join-Path $evidence 'host.json.world.bin')).Hash
$hashB=(Get-FileHash (Join-Path $evidence 'guest.json.world.bin')).Hash
if($hashA -ne $hashB){throw 'Full native snapshots differ'}
@{lanLobbyHandoff=[bool]$Lobby;hostVote=$HostVote;guestVote=$GuestVote;transportAuthentication=$true;listeningHost=$true;ephemeralGuest=$true;ticks=$ticks;roundFinished=[bool]$Finished;rematch=[bool]$Rematch;worldSHA256=$hashA;exeSHA256=(Get-FileHash $exe).Hash} |
    ConvertTo-Json | Tee-Object (Join-Path $evidence 'verified.json')
