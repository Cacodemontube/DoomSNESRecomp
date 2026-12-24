param([ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$EvidenceName='udp-live-final',
    [ValidateRange(0,1)][int]$HostSound=0,[ValidateRange(0,1)][int]$GuestSound=0,[switch]$CaptureAudio,
    [string]$Executable='DoomSNESRecomp.exe',[switch]$CaptureHud,[switch]$Paced)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$build=Join-Path $root 'build-xband-experiment'
$casePath=Join-Path $root "build-evidence/xband-engine-20261023/$EvidenceName"
$profiles=Join-Path $build 'local-world-test'
$exe=[IO.Path]::GetFullPath((Join-Path $build $Executable))
if((Split-Path -Parent $exe) -ne [IO.Path]::GetFullPath($build) -or -not (Test-Path -LiteralPath $exe -PathType Leaf)){throw 'Select an existing executable in the experiment build folder'}
# Task-owned profiles share the executable, not mutable config/report/save files.
$files=Get-ChildItem (Join-Path $build 'assets'),(Join-Path $build 'mods') -Recurse -File |
    Where-Object { -not $_.LinkType -and $_.Name -notlike 'state.toml*' -and $_.Extension -notin '.sav','.srm' }
foreach($role in 'host','guest') {
    $directory=Join-Path $profiles $role
    New-Item -ItemType Directory -Force $directory | Out-Null
    foreach($file in $files) {
        $relative=$file.FullName.Substring($build.Length).TrimStart([char[]]'\/')
        $destination=Join-Path $directory $relative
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
OutputMethod = SDL
WindowScale = 2
Fullscreen = 0
NewRenderer = 1
NoSpriteLimits = 1
VSync = 0
[Sound]
EnableAudio = 1
'@ | Set-Content (Join-Path $directory 'config.ini')
    if($Paced) {
        $configPath=Join-Path $directory 'config.ini'
        (Get-Content $configPath -Raw).Replace('DisableFrameDelay = 1','DisableFrameDelay = 0') | Set-Content $configPath
    }
    $animated=if($role -eq 'host'){1}else{0}
    $sound=if($role -eq 'host'){$HostSound}else{$GuestSound}
    "MultiplayerSoundEffects = $sound`nAnimatedMarines = $animated" | Set-Content (Join-Path $directory 'xband-experiment.ini')
}
$names=@('SDL_VIDEODRIVER','SDL_AUDIODRIVER','DOOM_XBAND_NO_UI','DOOM_XBAND_ENGINE_PROBE',
    'DOOM_XBAND_FIXED_PROBE','DOOM_XBAND_PROBE_START','DOOM_XBAND_PROBE_RETURN_FIRE',
    'DOOM_XBAND_PROBE_VIEW','DOOM_XBAND_PROBE_PAD2','DOOM_XBAND_UDP_ROLE','DOOM_XBAND_UDP_BIND',
    'DOOM_XBAND_UDP_PEER','DOOM_XBAND_UDP_ID','DOOM_XBAND_UDP_KEY','SNESRECOMP_RUN_FRAMES','SNESRECOMP_DUMP_DIR','SNESRECOMP_AUDIO_OUTPUT_WAV','DOOM_XBAND_OFFLINE_BOT',
    'SNESRECOMP_SCREENSHOT','SNESRECOMP_SCREENSHOT_FRAME')
$prior=@{};foreach($name in $names){$prior[$name]=[Environment]::GetEnvironmentVariable($name,'Process')}
try {
    New-Item -ItemType Directory -Force "$casePath/host","$casePath/guest" | Out-Null
    $a=New-Object Net.Sockets.UdpClient([Net.IPEndPoint]::new([Net.IPAddress]::Loopback,0))
    $b=New-Object Net.Sockets.UdpClient([Net.IPEndPoint]::new([Net.IPAddress]::Loopback,0))
    $portA=$a.Client.LocalEndPoint.Port;$portB=$b.Client.LocalEndPoint.Port;$a.Close();$b.Close()
    $key=New-Object byte[] 32;$random=[Security.Cryptography.RandomNumberGenerator]::Create()
    $random.GetBytes($key);$random.Dispose()
    $env:DOOM_XBAND_UDP_KEY=[BitConverter]::ToString($key).Replace('-','')
    $env:DOOM_XBAND_UDP_ID=[Guid]::NewGuid().ToString('N').Substring(0,16)
    $env:SDL_VIDEODRIVER='dummy';$env:SDL_AUDIODRIVER='dummy';$env:DOOM_XBAND_NO_UI='1'
    $env:DOOM_XBAND_ENGINE_PROBE='1';$env:DOOM_XBAND_FIXED_PROBE='1';$env:DOOM_XBAND_PROBE_START='1'
    # A stale offline preference must never replace a real network player's input.
    $env:DOOM_XBAND_OFFLINE_BOT='1'
    $env:SNESRECOMP_RUN_FRAMES='4000'
    [Environment]::SetEnvironmentVariable('DOOM_XBAND_PROBE_PAD2',$null,'Process')
    $rom='"'+(Join-Path $root 'Doom (USA).sfc')+'"'
    $route=Join-Path $root 'tests/xband_udp_route.txt'
    $env:DOOM_XBAND_UDP_ROLE='host';$env:DOOM_XBAND_PROBE_VIEW='0';$env:DOOM_XBAND_PROBE_RETURN_FIRE='1'
    $env:DOOM_XBAND_UDP_BIND="127.0.0.1:$portA";$env:DOOM_XBAND_UDP_PEER="127.0.0.1:$portB"
    $env:SNESRECOMP_DUMP_DIR="$casePath/host"
    if($CaptureHud){$env:SNESRECOMP_SCREENSHOT="$casePath/host/presented-hud.ppm";$env:SNESRECOMP_SCREENSHOT_FRAME='2400'}
    if($CaptureAudio){$env:SNESRECOMP_AUDIO_OUTPUT_WAV="$casePath/host/output.wav"}
    $hostProcess=Start-Process -FilePath $exe -ArgumentList @('--xband-profile',"$profiles/host",'--no-launcher',
        '--config',"$profiles/host/config.ini",'--script',$route,'--rom',$rom) -WorkingDirectory "$profiles/host" -WindowStyle Hidden -PassThru
    $env:DOOM_XBAND_UDP_ROLE='guest';$env:DOOM_XBAND_PROBE_VIEW='1';$env:DOOM_XBAND_PROBE_RETURN_FIRE='0'
    $env:DOOM_XBAND_UDP_BIND="127.0.0.1:$portB";$env:DOOM_XBAND_UDP_PEER="127.0.0.1:$portA"
    $env:SNESRECOMP_DUMP_DIR="$casePath/guest"
    if($CaptureHud){$env:SNESRECOMP_SCREENSHOT="$casePath/guest/presented-hud.ppm"}
    if($CaptureAudio){$env:SNESRECOMP_AUDIO_OUTPUT_WAV="$casePath/guest/output.wav"}
    $guestProcess=Start-Process -FilePath $exe -ArgumentList @('--xband-profile',"$profiles/guest",'--no-launcher',
        '--config',"$profiles/guest/config.ini",'--script',$route,'--rom',$rom) -WorkingDirectory "$profiles/guest" -WindowStyle Hidden -PassThru
    $hostProcess.WaitForExit();$guestProcess.WaitForExit()
    if($hostProcess.ExitCode -ne 0 -or $guestProcess.ExitCode -ne 0){throw 'Live peer process failed'}
    $states=@{}
    foreach($role in 'host','guest') {
        Copy-Item "$profiles/$role/last_run_report.json","$profiles/$role/xband-engine-probe.log","$profiles/$role/xband-link.log" -Destination "$casePath/$role"
        $report=Get-Content "$casePath/$role/last_run_report.json" -Raw | ConvertFrom-Json
        if($report.reason -ne 'atexit' -or $null -ne $report.seh){throw "Abnormal exit: $role"}
        $log=Get-Content "$casePath/$role/xband-engine-probe.log" -Raw
        $log=$log.Substring($log.LastIndexOf('probe-armed'))
        $log | Set-Content "$casePath/$role/current-engine.log"
        if($CaptureHud -and -not (Test-Path "$casePath/$role/presented-hud.ppm")){throw "Missing presented HUD capture: $role"}
        if($CaptureAudio) {
            $wav=[IO.File]::ReadAllBytes("$casePath/$role/output.wav")
            if($wav.Length -le 44 -or [Text.Encoding]::ASCII.GetString($wav,0,4) -ne 'RIFF'){throw "Invalid audio capture: $role"}
        }
        if($log -match 'fault=1'){throw "Engine/link fault: $role"}
        if($log -match 'bot-summary'){throw "Offline bot ran in a network match: $role"}
        $enabled=if($role -eq 'host'){$HostSound}else{$GuestSound}
        if($log -notmatch 'sound-transfer enabled=(\d+) forwarded=(\d+) muted=(\d+)'){throw "Missing sound transfer counters: $role"}
        if([int]$Matches[1] -ne $enabled){throw "Sound preference ignored: $role"}
        if($enabled -and ([long]$Matches[2] -lt 1 -or [long]$Matches[3] -ne 0)){throw "Sound forwarding failed: $role"}
        if(-not $enabled -and ([long]$Matches[2] -ne 0 -or [long]$Matches[3] -lt 1)){throw "Sound muting failed: $role"}
        # Native dcom.i defines START_EFFECT=4. Check the actual CPU -> SPC
        # command port, not just the presentation-side forwarding counters.
        $apu=Get-Content "$casePath/$role/network-after.apu.tsv" -Raw
        $writes=[regex]::Matches($apu,'\tcpu_wr\t3\t04\t').Count
        $reads=[regex]::Matches($apu,'\tspc_rd\t3\t04\t').Count
        if($enabled -and (-not $writes -or -not $reads)){throw "Effects did not reach the SPC driver: $role"}
        if(-not $enabled -and $writes){throw "Muted effects reached the SPC driver: $role"}
        @{enabled=$enabled;effectCommandWrites=$writes;effectCommandReads=$reads} | ConvertTo-Json |
            Set-Content "$casePath/$role/audio-verified.json"
        $checks=@{}
        foreach($line in ($log -split "`n")) {
            if($line -match 'fixed-world-tick.*tick=(\d+).*world_crc=([0-9a-f]{8})'){$checks[$Matches[1]]=$Matches[2]}
        }
        $states[$role]=$checks
        if($log -notmatch 'fixed-world-shutdown.*frags=(\d+),(\d+)' -or
            ([int]$Matches[1]+[int]$Matches[2]) -lt 1){throw "Missing frag/death/respawn: $role"}
        $view=if($role -eq 'host'){0}else{1};$object=0x5a8e+38*$view
        $score=[regex]::Matches($log,'fixed-world-shutdown[^\r\n]*frags=(\d+),(\d+)')
        $score=$score[$score.Count-1];$frags=@([int]$score.Groups[1].Value,[int]$score.Groups[2].Value)
        $hud=[regex]::Matches($log,'hud-score view=(\d+) you=(\d+) foe=(\d+) tick=(\d+)')
        if(-not $hud.Count){throw "Score HUD never reached the real draw callback: $role"}
        $hud=$hud[$hud.Count-1]
        if([int]$hud.Groups[1].Value -ne $view -or [int]$hud.Groups[2].Value -ne $frags[$view] -or
           [int]$hud.Groups[3].Value -ne $frags[$view -bxor 1]){throw "Score HUD uses the wrong player perspective: $role"}
        foreach($capture in 'network-ready','network-after') {
            $ram=[IO.File]::ReadAllBytes("$casePath/$role/$capture.sram.bin")
            if([BitConverter]::ToUInt16($ram,0x18c) -ne $object -or
               [BitConverter]::ToInt16($ram,0x22) -ne [BitConverter]::ToInt16($ram,$object+8) -or
               [BitConverter]::ToInt16($ram,0x24) -ne [BitConverter]::ToInt16($ram,$object+12)) {throw "Wrong camera: $role/$capture"}
            if([BitConverter]::ToUInt16($ram,0x1d0) -ne [BitConverter]::ToUInt16($ram,0x5e)){throw "Wrong pistol display: $role/$capture"}
            if($role -eq 'guest' -and ($ram[0x5a8e+23] -ne 15 -or $ram[0x5ab4+23] -ne 15)){throw 'Classic marine pose changed'}
        }
    }
    $matched=@()
    foreach($tick in $states.host.Keys) {
        if($states.guest.ContainsKey($tick)) {
            if($states.host[$tick] -ne $states.guest[$tick]){throw "World divergence at $tick"}
            $matched+=[int]$tick
        }
    }
    if(-not $matched.Count){throw 'No common logged world update'}
    [pscustomobject]@{hostExit=0;guestExit=0;worldChecksumsMatch=$true;matchedTicks=@($matched | Sort-Object);
        cameras=$true;pistolDisplays=$true;scoreHudPerspectives=$true;fragAndRespawn=$true;engineFaults=0;
        hostSound=$HostSound;guestSound=$GuestSound;soundTransferVerified=$true;sha256=(Get-FileHash $exe).Hash} |
        ConvertTo-Json | Tee-Object -FilePath "$casePath/verified.json"
} finally {
    foreach($name in $names){[Environment]::SetEnvironmentVariable($name,$prior[$name],'Process')}
}
