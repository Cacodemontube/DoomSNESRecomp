param([ValidatePattern('^DoomSNESRecomp-[a-z0-9-]+-test\.exe$')][string]$Executable='DoomSNESRecomp-online-ws-test.exe',
      [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$EvidenceName='online-ws-app-20261026',[switch]$ForceTurn,[switch]$Cooperative,[string]$ExpectedVersion='',
      [string]$TurnFixture='',[ValidateSet('','secret-return','episode2-secret','episode3-secret')][string]$CoopPath='',
      [ValidateRange(0,4)][int]$HostDifficulty=2,[ValidateRange(0,4)][int]$GuestDifficulty=2)
$ErrorActionPreference='Stop'
if($CoopPath -and -not $Cooperative){throw 'Campaign route requires cooperative mode'}
$runFields=if($CoopPath -eq 'secret-return'){6000}elseif($CoopPath){4800}else{3600}
switch($CoopPath) {
    'secret-return' {$routeChoice=0;$targets=@(1,2,8,3);$departing=@(0,1,2,8)}
    'episode2-secret' {$routeChoice=9;$targets=@(17,12);$departing=@(11,17)}
    'episode3-secret' {$routeChoice=18;$targets=@(26,24);$departing=@(23,26)}
}
$root=Split-Path -Parent $PSScriptRoot
$build=Join-Path $root 'build-xband-experiment'
$exe=Join-Path $build $Executable
$python='C:\Projects\.codex-tools\python312\python.exe'
$evidence=Join-Path $root "build-evidence/xband-online-20261026/$EvidenceName"
$profiles=Join-Path $build "online-lobby-test/$EvidenceName"
if(Test-Path (Join-Path $evidence 'run.json')){throw 'Choose a fresh evidence name; preserve the earlier run'}
if(Get-Process -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $exe}){throw 'Close the candidate before its bounded developer test'}
if(-not (Test-Path $exe) -or -not (Test-Path $python)){throw 'Build the candidate and provide the verified local Python runtime first'}
New-Item -ItemType Directory -Force $evidence,$profiles | Out-Null
$files=Get-ChildItem (Join-Path $build 'assets'),(Join-Path $build 'mods') -Recurse -File |
    Where-Object {-not $_.LinkType -and $_.Name -notlike 'state.toml*' -and $_.Extension -notin '.sav','.srm'}
foreach($role in 'host','guest') {
    $directory=Join-Path $profiles $role
    New-Item -ItemType Directory -Force $directory | Out-Null
    foreach($file in $files) {
        $relative=$file.FullName.Substring($build.Length).TrimStart([char[]]'\/');$destination=Join-Path $directory $relative
        New-Item -ItemType Directory -Force (Split-Path $destination) | Out-Null
        Copy-Item -LiteralPath $file.FullName -Destination $destination
    }
    @'
[General]
Autosave = 0
DisableFrameDelay = 0
RunAhead = 0
[Graphics]
Renderer = auto
OutputMethod = SDL
WindowScale = 2
Fullscreen = 0
NewRenderer = 1
NoSpriteLimits = 1
VSync = 0
[Sound]
EnableAudio = 1
'@ | Set-Content (Join-Path $directory 'config.ini')
    foreach($name in 'keybinds.ini','mods/preloaded/state.toml'){Copy-Item (Join-Path $build $name) (Join-Path $directory $name)}
    # Keep the guest preference on deathmatch: the joined room must supply its mode.
    $coopPreference=if($Cooperative -and $role -eq 'host'){1}else{0}
    $difficulty=if($role -eq 'host'){$HostDifficulty}else{$GuestDifficulty}
    "MultiplayerSoundEffects = 1`nAnimatedMarines = 1`nOfflineLevelVoting = 0`nCooperative = $coopPreference`nCoopDifficulty = $difficulty" | Set-Content (Join-Path $directory 'xband-experiment.ini')
    # The loopback test must never resume the install's real account.
    [IO.File]::WriteAllBytes((Join-Path $directory 'xband-online-test-secret'),[byte[]]@())
    [IO.File]::WriteAllBytes((Join-Path $directory 'netplay_secret'),[byte[]]@())
}
$names=@('SDL_VIDEODRIVER','SDL_AUDIODRIVER','SNESRECOMP_RUN_FRAMES','DOOM_XBAND_NO_UI','LNG_SCRIPT','LNG_TEST_HIDDEN',
    'RNET_LOBBY_URL','RNET_TEST_NO_ACCOUNT','DOOM_XBAND_ONLINE_TEST','DOOM_XBAND_ONLINE_TEST_ROLE','DOOM_XBAND_TEST_VOTE_LEVEL',
    'DOOM_XBAND_LOCAL_ROLE','DOOM_XBAND_UDP_ROLE','DOOM_XBAND_INGAME_VOTE','DOOM_XBAND_OFFLINE_BOT',
    'DOOM_XBAND_TEST_COOP_TRANSITION','DOOM_XBAND_TEST_EXIT_SCENE','DOOM_XBAND_TEST_COOP_PATH','DOOM_XBAND_TEST_COOP_HUMAN_EXIT')
$prior=@{};foreach($name in $names){$prior[$name]=[Environment]::GetEnvironmentVariable($name,'Process')}
$children=@();$server=$null;$turnServer=$null
try {
    $turnArguments=''
    if($ForceTurn) {
        $turnExe=Join-Path $root 'build-evidence/xband-online-20261026/adapter-build/doom_xband_turn_fixture.exe'
        if($TurnFixture){$turnExe=[IO.Path]::GetFullPath($TurnFixture)}
        if(-not (Test-Path $turnExe)){throw 'Build the local TURN fixture first'}
        $turnFile=Join-Path $evidence 'turn-port.txt'
        $turnServer=Start-Process $turnExe -ArgumentList ('"'+$turnFile+'"') -WorkingDirectory $root -WindowStyle Hidden -PassThru
        $deadline=[DateTime]::UtcNow.AddSeconds(10)
        while(-not (Test-Path $turnFile)) {
            if($turnServer.HasExited -or [DateTime]::UtcNow -gt $deadline){throw 'Local TURN fixture did not start'}
            Start-Sleep -Milliseconds 100
        }
        $turnPort=(Get-Content $turnFile -Raw).Trim();if($turnPort -notmatch '^\d+$'){throw 'Invalid TURN port'}
        $turnArguments=" --turn-port $turnPort"
    }
    $server=Start-Process $python -ArgumentList ('"'+(Join-Path $PSScriptRoot 'xband_lobby_fixture.py')+'" --evidence "'+$evidence+'"'+$turnArguments) -WorkingDirectory $root -WindowStyle Hidden -PassThru
    $deadline=[DateTime]::UtcNow.AddSeconds(10)
    while(-not (Test-Path (Join-Path $evidence 'server-port.txt'))) {
        if($server.HasExited -or [DateTime]::UtcNow -gt $deadline){throw 'Loopback WebSocket fixture did not start'}
        Start-Sleep -Milliseconds 100
    }
    $port=(Get-Content (Join-Path $evidence 'server-port.txt') -Raw).Trim()
    if($port -notmatch '^\d+$'){throw 'Invalid loopback fixture port'}
    $env:RNET_LOBBY_URL="ws://127.0.0.1:$port";$env:RNET_TEST_NO_ACCOUNT='1'
    $env:DOOM_XBAND_ONLINE_TEST='1';$env:SNESRECOMP_RUN_FRAMES=[string]$runFields;$env:SDL_AUDIODRIVER='dummy'
    $env:LNG_SCRIPT='wait:100000';$env:LNG_TEST_HIDDEN='1'
    foreach($name in 'SDL_VIDEODRIVER','DOOM_XBAND_NO_UI','DOOM_XBAND_LOCAL_ROLE','DOOM_XBAND_UDP_ROLE','DOOM_XBAND_INGAME_VOTE','DOOM_XBAND_OFFLINE_BOT') {
        [Environment]::SetEnvironmentVariable($name,$null,'Process')
    }
    foreach($name in 'DOOM_XBAND_TEST_COOP_TRANSITION','DOOM_XBAND_TEST_EXIT_SCENE') {
        [Environment]::SetEnvironmentVariable($name,$(if($CoopPath){'1'}else{''}),'Process')
    }
    $env:DOOM_XBAND_TEST_COOP_PATH=$CoopPath;$env:DOOM_XBAND_TEST_COOP_HUMAN_EXIT=''
    if($CoopPath) {
        $env:DOOM_XBAND_NO_UI='1'
    }
    $hostChoice=if($CoopPath){$routeChoice}else{3};$guestChoice=if($CoopPath){$routeChoice}else{9}
    @{sha256=(Get-FileHash $exe).Hash;coopPath=$CoopPath;forceTurn=[bool]$ForceTurn;startedUtc=[DateTime]::UtcNow.ToString('o')} | ConvertTo-Json | Set-Content (Join-Path $evidence 'run.json')
    foreach($role in 'host','guest') {
        $directory=Join-Path $profiles $role;$env:DOOM_XBAND_ONLINE_TEST_ROLE=$role
        $env:DOOM_XBAND_TEST_VOTE_LEVEL=if($role -eq 'host'){[string]$hostChoice}else{[string]$guestChoice}
        $arguments='--xband-profile "{0}" --launcher --config "{0}\config.ini" --rom "{1}"' -f $directory,(Join-Path $root 'Doom (USA).sfc')
        # --framedump implies a headless launch even with --launcher. Use the
        # CPU-validated native staging events here; raw-UDP tests capture WRAM.
        $child=Start-Process $exe -ArgumentList $arguments -WorkingDirectory $directory -WindowStyle Hidden -PassThru
        $null=$child.Handle
        $children+=$child
    }
    $deadline=[DateTime]::UtcNow.AddSeconds($(if($runFields -eq 6000){170}elseif($CoopPath){150}else{110}))
    while(@($children | Where-Object {-not $_.HasExited}).Count) {
        foreach($child in $children){if(-not $child.HasExited){[void]$child.WaitForExit(500)}}
        $eventsPath=Join-Path $evidence 'server-events.jsonl'
        if((Test-Path $eventsPath) -and (Get-Content $eventsPath -Raw) -match '"stage": "error"'){throw 'Loopback fixture rejected a protocol operation; inspect server-events.jsonl'}
        if([DateTime]::UtcNow -gt $deadline){throw 'Online game peers did not complete the bounded run'}
    }
    foreach($child in $children) {
        $child.WaitForExit();$child.Refresh()
        if($null -eq $child.ExitCode -or $child.ExitCode -ne 0){throw 'Online peer process did not exit successfully'}
    }
    $checks=@{};$selected=@{}
    foreach($role in 'host','guest') {
        $directory=Join-Path $profiles $role
        $report=Get-Content (Join-Path $directory 'last_run_report.json') -Raw | ConvertFrom-Json
        if($report.reason -ne 'atexit' -or $null -ne $report.seh){throw "Abnormal $role shutdown"}
        if($report.status.frame -ne $runFields){throw "Online $role ended before the requested field count"}
        if($ExpectedVersion -and $report.build.version -ne $ExpectedVersion){throw "Wrong $role version: $($report.build.version)"}
        $log=Get-Content (Join-Path $directory 'xband-engine-probe.log') -Raw
        if($log -match 'fault=1'){throw "Native $role engine fault"}
        if($Cooperative -and $log -match 'coop-difficulty level=\d+ difficulty=(\d+) spawn_mask=(\d+) monsters=(\d+)') {
            if([int]$Matches[1] -ne $HostDifficulty -or [int]$Matches[2] -ne @(1,1,2,4,4)[$HostDifficulty]){throw "Online host difficulty not applied before allocation: $role"}
        } elseif($Cooperative -and $HostDifficulty -ne 2){throw "Missing online difficulty evidence: $role"}
        $mode=if($Cooperative){'coop'}else{'deathmatch'}
        if($log -notmatch "$mode-object-audit skill=[124] expected=(\d+) allocated=(\d+)") {
            throw "Online $role did not enter the requested mode with an allocation audit"
        }
        if($Matches[1] -ne $Matches[2]){throw "Online $role multiplayer allocation mismatch"}
        if($CoopPath) {
            $departures=[regex]::Matches($log,'coop-inventory-departure level=(\d+) health=(\d+,\d+) bullets=(\d+,\d+) armor=(\d+,\d+)')
            $stages=[regex]::Matches($log,'coop-level-staged level=(\d+) expected=(\d+) allocated=(\d+) health=(\d+,\d+) bullets=(\d+,\d+) armor=(\d+,\d+) keys=(\d+,\d+)')
            if($stages.Count -ne $targets.Count -or $departures.Count -ne $targets.Count){throw "Missing/extra online native map transition: $role"}
            for($n=0;$n -lt $targets.Count;$n++) {
                $stage=$stages[$n];$departure=$departures[$n]
                if([int]$stage.Groups[1].Value -ne $targets[$n] -or [int]$departure.Groups[1].Value -ne $departing[$n] -or $stage.Groups[2].Value -ne $stage.Groups[3].Value){throw "Wrong online campaign target/allocation: $role"}
                foreach($field in 0,1,2){if($stage.Groups[4+$field].Value -ne $departure.Groups[2+$field].Value){throw "Online campaign inventory changed: $role"}}
                $keys=if($targets[$n] -eq 17){'4,4'}else{'0,0'}
                if($stage.Groups[7].Value -ne $keys){throw "Online campaign key preparation/reset mismatch: $role"}
            }
            if($CoopPath -eq 'episode2-secret' -and $log -notmatch 'coop-test-exit-key level=17 keys=4,4'){throw 'Missing explicit yellow-key fixture preparation'}
            if($log -notmatch 'coop-level-playing'){throw "Online final map did not resume: $role"}
            $log=$log.Substring($log.LastIndexOf('coop-level-playing'))
        }
        $checks[$role]=@{}
        foreach($match in [regex]::Matches($log,'fixed-world-tick[^\r\n]*tick=(\d+)[^\r\n]*world_crc=([0-9a-f]+)')) {$checks[$role][$match.Groups[1].Value]=$match.Groups[2].Value}
        $vote=Get-Content (Join-Path $directory 'xband-vote.log') -Raw
        if($vote -notmatch "choices=$hostChoice,$guestChoice confirmed=3.*boot=1 selected=(\d+)" -or $vote -notmatch 'direct-level-entry'){throw "Online $role ballot did not complete"}
        $match=[regex]::Match($vote,'boot=1 selected=(\d+)');$selected[$role]=$match.Groups[1].Value
        foreach($name in 'last_run_report.json','xband-engine-probe.log','xband-vote.log','xband-link.log') {Copy-Item (Join-Path $directory $name) (Join-Path $evidence "$role-$name")}
        if($ForceTurn) {
            $onlineLog=Get-Content (Join-Path $directory 'xband-online.log') -Raw
            $paths=[regex]::Matches($onlineLog,'path=(\w+) required_turn=(\d+)[^\r\n]*final=1')
            if(!$paths.Count -or $paths[$paths.Count-1].Groups[1].Value -ne 'relay' -or $paths[$paths.Count-1].Groups[2].Value -ne '1'){throw "Online $role did not finish on the required TURN relay"}
            Copy-Item (Join-Path $directory 'xband-online.log') (Join-Path $evidence "$role-xband-online.log")
        }
    }
    foreach($tick in '120','240','720') {if(-not $checks.host.ContainsKey($tick) -or $checks.host[$tick] -ne $checks.guest[$tick]){throw "Online worlds disagree at tick $tick"}}
    if($selected.host -ne $selected.guest){throw 'Online ballots selected different maps'}
    $events=Get-Content (Join-Path $evidence 'server-events.jsonl') -Raw
    if($events -match '"stage": "error"' -or $events -notmatch '"stage": "signal"'){throw 'Loopback WebSocket fixture did not relay signaling cleanly'}
    @{sha256=(Get-FileHash $exe).Hash;normalExits=$true;coopPath=$CoopPath;selectedIndex=$selected.host;matchedTicks=@(120,240,720);realWebSocket=$true;loopbackOnly=$true;forceTurn=[bool]$ForceTurn;cooperative=[bool]$Cooperative;guestPreference='deathmatch'} |
        ConvertTo-Json | Tee-Object (Join-Path $evidence 'verified.json')
} finally {
    foreach($child in $children){if(-not $child.HasExited){$child.Kill();$child.WaitForExit()}}
    if($server -and -not $server.HasExited){$server.Kill();$server.WaitForExit()}
    if($turnServer -and -not $turnServer.HasExited){$turnServer.Kill();$turnServer.WaitForExit()}
    foreach($name in $names){[Environment]::SetEnvironmentVariable($name,$prior[$name],'Process')}
}
