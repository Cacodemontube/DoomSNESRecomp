$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$build=Join-Path $root 'build-xband-experiment';$exe=Join-Path $build 'DoomSNESRecomp.exe'
$profile=Join-Path $build 'session-single-player-test'
$evidence=Join-Path $root 'build-evidence/xband-engine-20261023/session-single-player'
if(Get-Process DoomSNESRecomp -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $exe}){throw 'Close experiment windows before this developer test'}
New-Item -ItemType Directory -Force $profile,$evidence | Out-Null
$files=Get-ChildItem (Join-Path $build 'assets'),(Join-Path $build 'mods') -Recurse -File |
    Where-Object {-not $_.LinkType -and $_.Name -notlike 'state.toml*' -and $_.Extension -notin '.sav','.srm'}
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
foreach($relative in 'mods/preloaded/state.toml','keybinds.ini'){Copy-Item (Join-Path $build $relative) (Join-Path $profile $relative)}
"wait 400`npress start 1`nwait 150`npress start 1`nwait 150`npress a 1`nwait 150`npress a 1`nwait 900`nquit" | Set-Content (Join-Path $profile 'route.txt')
$names=@('SDL_VIDEODRIVER','SDL_AUDIODRIVER','DOOM_XBAND_NO_UI','SNESRECOMP_RUN_FRAMES','SNESRECOMP_OVERLAY_SELFTEST',
    'SNESRECOMP_OVERLAY_SELFTEST_SAVEONLY','SNESRECOMP_OVERLAY_SELFTEST_LOADAT','SNESRECOMP_SESSION_CONTROLS_SELFTEST')
$names+=@(Get-ChildItem Env: | Where-Object {$_.Name -like 'DOOM_XBAND_*'} | ForEach-Object {$_.Name})
$names=@($names | Sort-Object -Unique);$prior=@{}
foreach($name in $names){$prior[$name]=[Environment]::GetEnvironmentVariable($name,'Process')}
try {
    foreach($name in $names | Where-Object {$_ -like 'DOOM_XBAND_*'}){[Environment]::SetEnvironmentVariable($name,$null,'Process')}
    $env:SDL_VIDEODRIVER='dummy';$env:SDL_AUDIODRIVER='dummy';$env:DOOM_XBAND_NO_UI='1';$env:SNESRECOMP_RUN_FRAMES='2200'
    $env:SNESRECOMP_OVERLAY_SELFTEST='1050';$env:SNESRECOMP_OVERLAY_SELFTEST_SAVEONLY='1';$env:SNESRECOMP_OVERLAY_SELFTEST_LOADAT='1250';$env:SNESRECOMP_SESSION_CONTROLS_SELFTEST='1400'
    $arguments='--xband-profile "{0}" --no-launcher --config "{0}\config.ini" --script "{0}\route.txt" --rom "{1}"' -f $profile,(Join-Path $root 'Doom (USA).sfc')
    $peer=Start-Process $exe -ArgumentList $arguments -WorkingDirectory $profile -WindowStyle Hidden -PassThru
    if(-not $peer.WaitForExit(45000)){throw 'Single-player controls smoke test timed out'}
    $peer.Refresh();if($peer.ExitCode -ne 0){throw 'Single-player test process failed'}
    $report=Get-Content (Join-Path $profile 'last_run_report.json') -Raw | ConvertFrom-Json
    if($report.reason -ne 'atexit' -or $null -ne $report.seh){throw 'Single-player exit was abnormal'}
    $messages=@($report.breadcrumbs.events | ForEach-Object {$_.msg}) -join "`n"
    if($messages -notmatch 'session-controls-probe skipped: no external session'){throw 'Single-player guard was unexpectedly active'}
    # The overlay uses the file APIs directly. A successful load at frame 1250
    # restores the state saved at 1050, moving the guest counter back 200 while
    # the host script counter continues. This checks a real restore, not just
    # that the menu attempted to load a file.
    $exitFrame=[regex]::Match($messages,'exit: script quit after (\d+) frames')
    if(-not $exitFrame.Success -or [int]$report.status.frame -ne ([int]$exitFrame.Groups[1].Value-200)){throw 'Single-player state load did not restore the saved timeline'}
    $saves=@(Get-ChildItem (Join-Path $profile 'saves') -Filter '*.sav' -File | Where-Object {$_.Length -gt 1024})
    if(-not $saves.Count){throw 'Single-player did not create a real state file'}
    Copy-Item (Join-Path $profile 'last_run_report.json') $evidence
    @{normalSinglePlayer=$true;saveAndLoad=$true;externalGuardInactive=$true;normalExit=$true;stateFileBytes=$saves[0].Length;sha256=(Get-FileHash $exe).Hash} |
        ConvertTo-Json | Tee-Object (Join-Path $evidence 'verified.json')
} finally {
    if($peer -and -not $peer.HasExited){$peer.Kill();$peer.WaitForExit()}
    foreach($name in $names){[Environment]::SetEnvironmentVariable($name,$prior[$name],'Process')}
}
