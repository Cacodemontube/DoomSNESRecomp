param([switch]$LauncherVoting,[switch]$IngameVoting,[switch]$HeadlessLauncher,
      [string]$Executable='DoomSNESRecomp.exe',
      [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$EvidenceName='native-launcher')
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$build=Join-Path $root 'build-xband-experiment'
$exe=Join-Path $build $Executable
$evidence=Join-Path $root "build-evidence/xband-engine-20261023/$EvidenceName"
if($LauncherVoting){$evidence+='-voting'}
if($IngameVoting){$evidence+='-ingame'}
$existing=Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe }
if($existing){throw 'Close running experiment game windows before verifying native launcher startup'}
New-Item -ItemType Directory -Force $evidence | Out-Null
$names=@('SDL_VIDEODRIVER','SDL_AUDIODRIVER','DOOM_XBAND_NO_UI','SNESRECOMP_RUN_FRAMES','DOOM_XBAND_UDP_ROLE','DOOM_XBAND_LOCAL_ROLE','DOOM_XBAND_TEST_VOTE_LEVEL','DOOM_XBAND_LEGACY_LAUNCHER_VOTE','LNG_SCRIPT','LNG_TEST_HIDDEN')
$prior=@{};foreach($name in $names){$prior[$name]=[Environment]::GetEnvironmentVariable($name,'Process')}
try {
    $env:SDL_VIDEODRIVER='dummy';$env:SDL_AUDIODRIVER='dummy';$env:DOOM_XBAND_NO_UI='1';$env:SNESRECOMP_RUN_FRAMES='2300'
    if($LauncherVoting -or $IngameVoting) {
        if($LauncherVoting){$env:DOOM_XBAND_LEGACY_LAUNCHER_VOTE='1'}else{[Environment]::SetEnvironmentVariable('DOOM_XBAND_LEGACY_LAUNCHER_VOTE',$null,'Process')}
        [Environment]::SetEnvironmentVariable('SDL_VIDEODRIVER',$null,'Process')
        if($HeadlessLauncher){$env:LNG_SCRIPT='wait:100000';$env:LNG_TEST_HIDDEN='1'}
        [Environment]::SetEnvironmentVariable('DOOM_XBAND_NO_UI',$null,'Process')
        $env:DOOM_XBAND_TEST_VOTE_LEVEL='9'
    }
    [Environment]::SetEnvironmentVariable('DOOM_XBAND_UDP_ROLE',$null,'Process')
    [Environment]::SetEnvironmentVariable('DOOM_XBAND_LOCAL_ROLE',$null,'Process')
    $rom=Join-Path $root 'Doom (USA).sfc'
    $launcher=Start-Process $exe -ArgumentList ('--xband-two-windows --rom "'+$rom+'"') -WorkingDirectory $build -WindowStyle Hidden -PassThru
    if(-not $launcher.WaitForExit(10000)){throw 'Native launcher helper did not return'}
    if($launcher.ExitCode -ne 0){throw 'Native launcher helper failed'}
    $peers=@(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe })
    if($peers.Count -ne 2){throw "Expected two children using the same executable; found $($peers.Count)"}
    $processes=@($peers)
    $deadline=[DateTime]::UtcNow.AddSeconds(5)
    do {
        $locked=0
        foreach($role in 'host','guest') {
            $directory=[IO.Path]::GetFullPath((Join-Path $build "local-native-test/$role")).ToLowerInvariant().Replace('\','_').Replace('/','_')
            try {$mutex=[Threading.Mutex]::OpenExisting('Local\DoomXbandProfile-'+$directory);$mutex.Dispose();$locked++}catch{}
        }
        if($locked -lt 2){Start-Sleep -Milliseconds 50}
    } while($locked -lt 2 -and [DateTime]::UtcNow -lt $deadline)
    if($locked -ne 2){throw 'Native child profile locks did not become ready'}
    # The production helper must reject a second pair while either profile is in use.
    # Suppress only the rejected helper's modal error box so the test can wait
    # for its exit; the two already-running children keep their GUI environment.
    $env:DOOM_XBAND_NO_UI='1'
    $duplicate=Start-Process $exe -ArgumentList ('--xband-two-windows --rom "'+$rom+'"') -WorkingDirectory $build -WindowStyle Hidden -PassThru
    if(-not $duplicate.WaitForExit(10000)){throw 'Duplicate launch did not return'}
    if($duplicate.ExitCode -eq 0){throw 'Duplicate pair unexpectedly launched'}
    $deadline=[DateTime]::UtcNow.AddSeconds(90)
    do {
        $live=@($processes | Where-Object {-not $_.HasExited})
        foreach($process in $live){[void]$process.WaitForExit(500)}
        if([DateTime]::UtcNow -gt $deadline){throw 'Native peers did not finish their bounded run'}
    } while($live.Count)
    $checks=@{}
    foreach($role in 'host','guest') {
        $profile=Join-Path $build "local-native-test/$role"
        if(Test-Path (Join-Path $profile 'DoomSNESRecomp.exe')){throw 'Native helper copied the executable into a profile'}
        $report=Get-Content (Join-Path $profile 'last_run_report.json') -Raw | ConvertFrom-Json
        if($report.reason -ne 'atexit' -or $null -ne $report.seh){throw "Abnormal $role shutdown"}
        $log=Get-Content (Join-Path $profile 'xband-engine-probe.log') -Raw
        $log=$log.Substring($log.LastIndexOf('probe-armed'))
        if($log -match 'fault=1'){throw "Native $role fault"}
        $checks[$role]=@{}
        foreach($match in [regex]::Matches($log,'fixed-world-tick[^\r\n]*tick=(\d+)[^\r\n]*world_crc=([0-9a-f]+)')) {
            $checks[$role][$match.Groups[1].Value]=$match.Groups[2].Value
        }
        foreach($name in 'last_run_report.json','xband-engine-probe.log','xband-link.log') {
            Copy-Item (Join-Path $profile $name) (Join-Path $evidence "$role-$name")
        }
        if($LauncherVoting) {
            $vote=Get-Content (Join-Path $profile 'xband-vote.log') -Tail 1
            if($vote -notmatch 'animating=1 local_done=1 .*selected=9$'){throw "Voting did not complete on E2M3 for $role"}
            Copy-Item (Join-Path $profile 'xband-vote.log') (Join-Path $evidence "$role-xband-vote.log")
            if(-not (Test-Path (Join-Path $profile 'xband-lan-boot.txt'))){throw "Launcher startup hook did not run for $role"}
        }
        if($IngameVoting) {
            $vote=Get-Content (Join-Path $profile 'xband-vote.log') -Raw
            $vote=$vote.Substring($vote.LastIndexOf('ingame-start'))
            if($vote -match 'failed=1' -or $vote -notmatch 'boot=1 selected=9'){throw "In-game lobby vote failed for $role"}
            Copy-Item (Join-Path $profile 'xband-vote.log') (Join-Path $evidence "$role-xband-vote.log")
        }
    }
    foreach($tick in '120','240') {
        if(-not $checks.host.ContainsKey($tick) -or -not $checks.guest.ContainsKey($tick) -or $checks.host[$tick] -ne $checks.guest[$tick]){throw "World checksums did not match at $tick"}
    }
    $result=@{launcherVoting=[bool]$LauncherVoting;ingameVoting=[bool]$IngameVoting;sameExecutable=$true;duplicateRejected=$true;normalExits=$true;engineFaults=0;matchedTicks=@(120,240);sha256=(Get-FileHash $exe).Hash}
    $result | ConvertTo-Json | Tee-Object (Join-Path $evidence 'verified.json')
} finally {
    foreach($owned in @($processes)+@($launcher,$duplicate)) {
        if($owned -is [Diagnostics.Process] -and -not $owned.HasExited){$owned.Kill();$owned.WaitForExit()}
    }
    foreach($name in $names){[Environment]::SetEnvironmentVariable($name,$prior[$name],'Process')}
}
