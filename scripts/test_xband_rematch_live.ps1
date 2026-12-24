param([switch]$Offline,[ValidateRange(1,12)][int]$FireFrames=12,[switch]$TimelineControls,
      [ValidatePattern('^DoomSNESRecomp(?:-[a-z0-9-]+-test)?\.exe$')][string]$Executable='DoomSNESRecomp.exe',
      [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$EvidenceName='rematch-live')
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$build=Join-Path $root 'build-xband-experiment'
$exe=Join-Path $build $Executable
$profiles=Join-Path $build "$EvidenceName-test"
$evidence=Join-Path $root "build-evidence/xband-engine-20261023/$EvidenceName"
if($Offline){$profiles+='-offline';$evidence+='-offline'}
if($TimelineControls){$profiles+='-controls';$evidence+='-controls'}
if(Test-Path (Join-Path $evidence 'run.json')){throw 'Choose fresh evidence; this rematch run already exists'}
$roles=if($Offline){@('solo')}else{@('host','guest')}
if(Get-Process -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $exe}){throw 'Close experiment windows before this developer test'}
New-Item -ItemType Directory -Force $evidence | Out-Null
@{sha256=(Get-FileHash $exe).Hash;entry='explicit developer startup script; not a native ballot test';startedUtc=[DateTime]::UtcNow.ToString('o')} | ConvertTo-Json | Set-Content (Join-Path $evidence 'run.json')
$files=Get-ChildItem (Join-Path $build 'assets'),(Join-Path $build 'mods') -Recurse -File |
    Where-Object {-not $_.LinkType -and $_.Name -notlike 'state.toml*' -and $_.Extension -notin '.sav','.srm'}
foreach($role in $roles) {
    $profile=Join-Path $profiles $role;New-Item -ItemType Directory -Force $profile,(Join-Path $evidence $role) | Out-Null
    foreach($file in $files) {
        $relative=$file.FullName.Substring($build.Length).TrimStart([char[]]'\/');$destination=Join-Path $profile $relative
        New-Item -ItemType Directory -Force (Split-Path $destination) | Out-Null
        Copy-Item -LiteralPath $file.FullName -Destination $destination
    }
@'
[General]
Autosave = 0
DisableFrameDelay = 1
RunAhead = 0
[Graphics]
Renderer = auto
WindowScale = 2
NewRenderer = 1
VSync = 0
[Sound]
EnableAudio = 1
'@ | Set-Content (Join-Path $profile 'config.ini')
    if($TimelineControls) {
        $config=(Get-Content (Join-Path $profile 'config.ini') -Raw).Replace('RunAhead = 0','RunAhead = 2').Replace('Autosave = 0','Autosave = 1')
        $config | Set-Content (Join-Path $profile 'config.ini')
    }
    foreach($relative in 'mods/preloaded/state.toml','keybinds.ini'){Copy-Item (Join-Path $build $relative) (Join-Path $profile $relative)}
    "MultiplayerSoundEffects = 1`nAnimatedMarines = 1" | Set-Content (Join-Path $profile 'xband-experiment.ini')
    $route="wait 400`npress start 1`nwait 150`npress start 1`nwait 150`npress a 1`nwait 150`npress a 1`nwait 900`n"
    if($TimelineControls){$route=$route.Replace("wait 900`n","wait 450`npress start+p2:start 12`nreset`nloadstate 0`nturbo on`nwait 12`nturbo off`nwait 450`n")}
    $route+=if($Offline){"press p2:a 12`n"}elseif($role -eq 'guest'){"press a 12`n"}else{"wait 13`n"}
    $route+="wait 120`ndump round-over`n"
    if($role -eq 'host'){$route+="wait 30`n"}
    $route+="press y $FireFrames`nwait "+$(if($role -eq 'guest'){1530}else{1500})+"`ndump rematch-playing`nwait 120`nquit`n"
    $route | Set-Content (Join-Path $profile 'route.txt')
}
$names=@('SDL_VIDEODRIVER','SDL_AUDIODRIVER','DOOM_XBAND_NO_UI','DOOM_XBAND_ENGINE_PROBE','DOOM_XBAND_FIXED_PROBE',
    'DOOM_XBAND_PROBE_START','DOOM_XBAND_PROBE_RETURN_FIRE','DOOM_XBAND_PROBE_VIEW','DOOM_XBAND_PROBE_PAD2',
    'DOOM_XBAND_UDP_ROLE','DOOM_XBAND_UDP_BIND','DOOM_XBAND_UDP_PEER','DOOM_XBAND_UDP_ID','DOOM_XBAND_UDP_KEY',
    'DOOM_XBAND_OFFLINE_BOT','DOOM_XBAND_TEST_EXIT_SCENE','DOOM_XBAND_MODE','DOOM_XBAND_INGAME_VOTE','SNESRECOMP_RUN_FRAMES','SNESRECOMP_DUMP_DIR',
    'SNESRECOMP_SESSION_CONTROLS_SELFTEST','SNESRECOMP_RUNAHEAD','SNESRECOMP_REWIND')
$prior=@{};foreach($name in $names){$prior[$name]=[Environment]::GetEnvironmentVariable($name,'Process')}
$peers=@()
try {
    $port=0
    if(-not $Offline) {
        $socket=New-Object Net.Sockets.UdpClient([Net.IPEndPoint]::new([Net.IPAddress]::Loopback,0))
        $port=$socket.Client.LocalEndPoint.Port;$socket.Close()
    }
    $bytes=New-Object byte[] 32;$random=[Security.Cryptography.RandomNumberGenerator]::Create();$random.GetBytes($bytes);$random.Dispose()
    $env:DOOM_XBAND_UDP_KEY=[BitConverter]::ToString($bytes).Replace('-','');$env:DOOM_XBAND_UDP_ID=[Guid]::NewGuid().ToString('N').Substring(0,16)
    $env:SDL_VIDEODRIVER='dummy';$env:SDL_AUDIODRIVER='dummy';$env:DOOM_XBAND_NO_UI='1'
    $env:DOOM_XBAND_ENGINE_PROBE='1';$env:DOOM_XBAND_FIXED_PROBE='1';$env:DOOM_XBAND_TEST_EXIT_SCENE='1'
    $env:DOOM_XBAND_PROBE_START='1';$env:DOOM_XBAND_PROBE_RETURN_FIRE='0';$env:DOOM_XBAND_OFFLINE_BOT='0';$env:SNESRECOMP_RUN_FRAMES='5000'
    $env:DOOM_XBAND_MODE='deathmatch';$env:DOOM_XBAND_INGAME_VOTE='0'
    if($TimelineControls){$env:SNESRECOMP_SESSION_CONTROLS_SELFTEST='1400';$env:SNESRECOMP_RUNAHEAD='2';$env:SNESRECOMP_REWIND='1'}
    [Environment]::SetEnvironmentVariable('DOOM_XBAND_PROBE_PAD2',$null,'Process')
    foreach($role in $roles) {
        $env:DOOM_XBAND_UDP_ROLE=if($Offline){''}else{$role};$env:DOOM_XBAND_PROBE_VIEW=if($role -eq 'guest'){'1'}else{'0'}
        $env:DOOM_XBAND_UDP_BIND=if($Offline){''}elseif($role -eq 'host'){"127.0.0.1:$port"}else{'127.0.0.1:0'}
        $env:DOOM_XBAND_UDP_PEER=if($role -eq 'guest'){"127.0.0.1:$port"}else{''}
        $env:SNESRECOMP_DUMP_DIR=Join-Path $evidence $role
        $profile=Join-Path $profiles $role
        $arguments='--xband-profile "{0}" --no-launcher --config "{0}\config.ini" --script "{0}\route.txt" --rom "{1}"' -f $profile,(Join-Path $root 'Doom (USA).sfc')
        $child=Start-Process $exe -ArgumentList $arguments -WorkingDirectory $profile -WindowStyle Hidden -PassThru
        $null=$child.Handle;$peers+=$child
    }
    $deadline=[DateTime]::UtcNow.AddSeconds(90)
    do {
        $live=@($peers | Where-Object {-not $_.HasExited});foreach($p in $live){[void]$p.WaitForExit(1000)}
        if([DateTime]::UtcNow -gt $deadline){throw 'Live rematch test timed out'}
    }while($live.Count)
    foreach($peer in $peers){$peer.WaitForExit();$peer.Refresh();if($null -eq $peer.ExitCode -or $peer.ExitCode -ne 0){throw 'Rematch process did not exit normally'}}
    $checks=@{}
    foreach($role in $roles) {
        $profile=Join-Path $profiles $role;$case=Join-Path $evidence $role
        foreach($file in 'last_run_report.json','xband-engine-probe.log'){Copy-Item (Join-Path $profile $file) $case}
        if(-not $Offline){Copy-Item (Join-Path $profile 'xband-link.log') $case}
        $report=Get-Content (Join-Path $case 'last_run_report.json') -Raw | ConvertFrom-Json
        if($report.reason -ne 'atexit' -or $null -ne $report.seh){throw "Abnormal $role exit"}
        if($TimelineControls) {
            $messages=@($report.breadcrumbs.events | ForEach-Object {$_.msg}) -join "`n"
            if($messages -notmatch 'session-controls-probe runahead=0 rewind=0 menu=0 pause=0 turbo=0 save=0 load=0 sram=0 launcher=0' -or
                $messages -notmatch 'console reset refused' -or $messages -notmatch 'script load refused'){throw "Session controls were not refused: $role"}
            if(Test-Path (Join-Path $profile 'session-controls-refused.sav')){throw "Private session wrote a save file: $role"}
        }
        $log=Get-Content (Join-Path $case 'xband-engine-probe.log') -Raw;$log=$log.Substring($log.LastIndexOf('probe-armed'))
        if($log -match 'fault=1' -or $log -notmatch 'round-ended' -or (-not $Offline -and $log -notmatch 'round-confirmed') -or $log -notmatch 'round-restarted'){throw "Missing clean round lifecycle for $role"}
        if($log -notmatch 'hud-score[^\r\n]*round_ended=1'){throw "Result HUD never reached the draw callback: $role"}
        $after=$log.Substring($log.LastIndexOf('round-restarted'))
        if($after -notmatch 'fixed-world-tick[^\r\n]*tick=120[^\r\n]*world_crc=([0-9a-f]+)'){throw "Rematch did not advance for $role"}
        $checks[$role]=$Matches[1]
        if($after -notmatch 'hud-score[^\r\n]*round_ended=0'){throw "Result HUD did not clear: $role"}
        $ram=[IO.File]::ReadAllBytes((Join-Path $case 'round-over.sram.bin'))
        if([BitConverter]::ToUInt16($ram,0x1e8)){throw "Native CPU saw a map exit: $role"}
        $log | Set-Content (Join-Path $case 'current-engine.log')
    }
    if(-not $Offline -and $checks.host -ne $checks.guest){throw 'Worlds diverged after rematch'}
    $crc=if($Offline){$checks.solo}else{$checks.host}
    @{normalExits=$true;nativeExit=$true;resultHud=$true;timelineControlsBlocked=[bool]$TimelineControls;offline=[bool]$Offline;fireFrames=$FireFrames;twoPlayerFireConsent=(-not $Offline);rematchTick=120;worldCRC=$crc;engineFaults=0;sha256=(Get-FileHash $exe).Hash} |
        ConvertTo-Json | Tee-Object (Join-Path $evidence 'verified.json')
} finally {
    foreach($p in $peers){if(-not $p.HasExited){$p.Kill();$p.WaitForExit()}}
    foreach($name in $names){[Environment]::SetEnvironmentVariable($name,$prior[$name],'Process')}
}
