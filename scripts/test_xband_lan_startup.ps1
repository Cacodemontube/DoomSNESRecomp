param([ValidateRange(0,21)][int]$VoteLevel=0)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$build=Join-Path $root 'build-xband-experiment'
$exe=Join-Path $build 'DoomSNESRecomp.exe'
$evidence=Join-Path $root 'build-evidence/xband-engine-20261023/lan-startup-live'
if($VoteLevel){$evidence+="-map-$VoteLevel"}
$profiles=Join-Path $build 'lan-startup-test'
if(Get-Process DoomSNESRecomp -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $exe}){throw 'Close experiment windows before this developer test'}
New-Item -ItemType Directory -Force $evidence | Out-Null
$files=Get-ChildItem (Join-Path $build 'assets'),(Join-Path $build 'mods') -Recurse -File |
    Where-Object {-not $_.LinkType -and $_.Name -notlike 'state.toml*' -and $_.Extension -notin '.sav','.srm'}
foreach($role in 'host','guest') {
    $directory=Join-Path $profiles $role;New-Item -ItemType Directory -Force $directory | Out-Null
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
WindowScale = 2
Fullscreen = 0
NewRenderer = 1
NoSpriteLimits = 1
VSync = 0
[Sound]
EnableAudio = 1
'@ | Set-Content (Join-Path $directory 'config.ini')
    foreach($relative in @('mods/preloaded/state.toml','keybinds.ini')) {
        Copy-Item (Join-Path $build $relative) (Join-Path $directory $relative)
    }
}
$names=@('SDL_VIDEODRIVER','SDL_AUDIODRIVER','SNESRECOMP_RUN_FRAMES','DOOM_XBAND_NO_UI','DOOM_XBAND_TEST_GUEST_DELAY_MS','DOOM_XBAND_TEST_VOTE_LEVEL')
$prior=@{};foreach($name in $names){$prior[$name]=[Environment]::GetEnvironmentVariable($name,'Process')}
try {
    $env:SDL_VIDEODRIVER='dummy';$env:SDL_AUDIODRIVER='dummy';$env:SNESRECOMP_RUN_FRAMES='3500';$env:DOOM_XBAND_NO_UI='1'
    $env:DOOM_XBAND_TEST_VOTE_LEVEL=[string]$VoteLevel
    [Environment]::SetEnvironmentVariable('DOOM_XBAND_TEST_GUEST_DELAY_MS',$null,'Process')
    $reservation=New-Object Net.Sockets.UdpClient([Net.IPEndPoint]::new([Net.IPAddress]::Loopback,0))
    $port=$reservation.Client.LocalEndPoint.Port;$reservation.Close()
    $peers=@()
    foreach($role in 'host','guest') {
        if($role -eq 'guest'){$env:DOOM_XBAND_TEST_GUEST_DELAY_MS='25000'}
        $directory=Join-Path $profiles $role
        $arguments='--xband-profile "{0}" --no-launcher --config "{0}\config.ini" --xband-lan-play-test {1} 127.0.0.1:{2} --rom "{3}"' -f $directory,$role,$port,(Join-Path $root 'Doom (USA).sfc')
        # Deliberately NO --script: this exercises the title-owned startup hook.
        $peers+=Start-Process $exe -ArgumentList $arguments -WorkingDirectory $directory -WindowStyle Hidden -PassThru
    }
    $deadline=[DateTime]::UtcNow.AddSeconds(115)
    do {
        $live=@($peers | Where-Object {-not $_.HasExited})
        foreach($peer in $live){[void]$peer.WaitForExit(1000)}
        if([DateTime]::UtcNow -gt $deadline){throw 'Bounded live startup test did not finish'}
    } while($live.Count)
    $checks=@{};$waiting=0
    foreach($role in 'host','guest') {
        $directory=Join-Path $profiles $role
        $report=Get-Content (Join-Path $directory 'last_run_report.json') -Raw | ConvertFrom-Json
        if($report.reason -ne 'atexit' -or $null -ne $report.seh){throw "Abnormal $role exit"}
        if(-not (Test-Path (Join-Path $directory 'xband-lan-boot.txt'))){throw 'Title-owned automatic boot did not run'}
        $log=Get-Content (Join-Path $directory 'xband-engine-probe.log') -Raw
        $log=$log.Substring($log.LastIndexOf('probe-armed'))
        if($log -match 'fault=1'){throw "Engine fault in $role"}
        $checks[$role]=@{}
        foreach($match in [regex]::Matches($log,'fixed-world-tick[^\r\n]*tick=(\d+)[^\r\n]*world_crc=([0-9a-f]+)')){$checks[$role][$match.Groups[1].Value]=$match.Groups[2].Value}
        $link=Get-Content (Join-Path $directory 'xband-link.log') -Raw
        if($role -eq 'host') {
            $matches=[regex]::Matches($link,'state=2 error=0 elapsed_ms=(\d+)')
            if(-not $matches.Count){throw 'Host never connected'}
            $waiting=[long]$matches[$matches.Count-1].Groups[1].Value
        }
        foreach($name in 'last_run_report.json','xband-engine-probe.log','xband-link.log','xband-lan-boot.txt') {
            Copy-Item (Join-Path $directory $name) (Join-Path $evidence "$role-$name")
        }
    }
    if($waiting -lt 15000){throw 'Run did not exercise the previously failing startup interval'}
    foreach($tick in '120','240') {
        if(-not $checks.host.ContainsKey($tick) -or -not $checks.guest.ContainsKey($tick) -or $checks.host[$tick] -ne $checks.guest[$tick]){throw "Worlds did not agree at update $tick"}
    }
    @{automaticTitleBoot=$true;lanLobbyHandoff=$true;voteLevel=$VoteLevel;hostStartupWaitMs=$waiting;matchedTicks=@(120,240);engineFaults=0;normalExits=$true;sha256=(Get-FileHash $exe).Hash} |
        ConvertTo-Json | Tee-Object (Join-Path $evidence 'verified.json')
} finally {foreach($name in $names){[Environment]::SetEnvironmentVariable($name,$prior[$name],'Process')}}
