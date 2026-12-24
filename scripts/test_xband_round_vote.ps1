param([ValidateRange(0,21)][int]$HostChoice=3,[ValidateRange(0,21)][int]$GuestChoice=9,
      [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$EvidenceName='ingame-vote-live',
      [string]$Executable='DoomSNESRecomp-ingame-vote-test.exe',[switch]$VerifyOnly,[switch]$NativeBoot,
      [ValidateSet('deathmatch','coop')][string]$Mode='deathmatch',[string]$RomPath='',[switch]$MutualView,[switch]$CoopTransition,[switch]$DistinctInventory,[switch]$PostTransitionActions,
      [ValidateSet('','normal','secret','secret-return','episode2-secret','episode3-secret')][string]$CoopPath='',[switch]$CoopFinale,
      [ValidateSet('','16:9')][string]$Aspect='',
      [ValidateRange(0,4)][int]$HostDifficulty=2,[ValidateRange(0,4)][int]$GuestDifficulty=2,
      [ValidateSet('animated','original')][string]$MarineSprites='animated',[switch]$Rotations,[ValidateSet(0,5,10,20)][int]$FragLimit=0,[ValidateRange(0,21)][int]$NextHostChoice=0,[ValidateRange(0,21)][int]$NextGuestChoice=0,[switch]$Offline)
$ErrorActionPreference='Stop'
$roles=if($Offline){@('host')}else{@('host','guest')}
if($CoopFinale -and ($Mode -ne 'coop' -or -not $NativeBoot -or $HostChoice -ne 20 -or $GuestChoice -ne 20 -or $CoopTransition -or $MutualView)){throw 'Finale requires native cooperative boot, both votes for Dis and no other scene'}
if($DistinctInventory -and -not $CoopTransition){throw 'Distinct inventories require the cooperative transition test'}
if($PostTransitionActions -and -not $DistinctInventory){throw 'Post-transition actions require the distinct-inventory cooperative transition test'}
if($CoopPath -and (-not $CoopTransition -or $PostTransitionActions)){throw 'Campaign route requires a transition test without post-transition action fixtures'}
$initialChoice=if($CoopPath -eq 'episode2-secret'){9}elseif($CoopPath -eq 'episode3-secret'){18}else{0}
if($CoopTransition -and ($Mode -ne 'coop' -or $HostChoice -ne $initialChoice -or $GuestChoice -ne $initialChoice -or $MutualView -or -not $NativeBoot)) {
    throw 'Cooperative transition test requires native boot, cooperative mode and matching votes for its initial map'
}
$root=Split-Path -Parent $PSScriptRoot
$longRoute=$CoopPath -in @('secret-return','episode2-secret','episode3-secret')
$captureFrame=if($longRoute){2600}else{2000}
if(-not $RomPath){$RomPath=Join-Path $root 'Doom (USA).sfc'}
$RomPath=[IO.Path]::GetFullPath($RomPath)
if(-not (Test-Path -LiteralPath $RomPath -PathType Leaf)){throw 'Test ROM does not exist'}
$build=Join-Path $root 'build-xband-experiment'
$exe=[IO.Path]::GetFullPath((Join-Path $build $Executable))
if((Split-Path -Parent $exe) -ne [IO.Path]::GetFullPath($build) -or -not (Test-Path -LiteralPath $exe)){throw 'Candidate must exist in the experiment build folder'}
$casePath=Join-Path $root "build-evidence/xband-ingame-vote-20261024/$EvidenceName"
$profiles=Join-Path $build "ingame-vote-test/$EvidenceName"
if(-not $VerifyOnly -and (Test-Path (Join-Path $casePath 'run.json'))){throw 'Choose fresh evidence; this run already exists'}
if(Get-Process -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $exe}){throw 'Close existing candidate windows before the developer test'}
New-Item -ItemType Directory -Force $casePath | Out-Null
$files=Get-ChildItem (Join-Path $build 'assets'),(Join-Path $build 'mods') -Recurse -File |
    Where-Object {-not $_.LinkType -and $_.Name -notlike 'state.toml*' -and $_.Extension -notin '.sav','.srm'}
if(-not $VerifyOnly){foreach($role in $roles) {
    $directory=Join-Path $profiles $role;New-Item -ItemType Directory -Force $directory,(Join-Path $casePath $role) | Out-Null
    foreach($file in $files) {
        $relative=$file.FullName.Substring($build.Length).TrimStart([char[]]'\/');$dest=Join-Path $directory $relative
        New-Item -ItemType Directory -Force (Split-Path $dest) | Out-Null;Copy-Item -LiteralPath $file.FullName -Destination $dest
    }
    if($Executable -like '*-fixture-*') {
        # Fixture binaries verify a different exact ROM hash. Retarget only
        # these disposable profile manifests; installed packages stay intact.
        $fixtureHash=(Get-FileHash -LiteralPath $RomPath).Hash.ToLowerInvariant()
        foreach($manifest in Get-ChildItem (Join-Path $directory 'mods') -Filter manifest.toml -Recurse -File) {
            $content=[IO.File]::ReadAllText($manifest.FullName)
            $content=$content.Replace('d45e26eb10c323ecd480e5f2326b223e29264c3adde67f48f0d2791128e519e8',$fixtureHash)
            [IO.File]::WriteAllText($manifest.FullName,$content)
        }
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
[Controller]
SourceP1 = 1
SourceP2 = 0
[GamepadMap]
EnableGamepad1 = false
EnableGamepad2 = false
[Sound]
EnableAudio = 1
'@ | Set-Content (Join-Path $directory 'config.ini')
    foreach($relative in 'mods/preloaded/state.toml','keybinds.ini'){Copy-Item (Join-Path $build $relative) (Join-Path $directory $relative)}
    if($Aspect) {
        $statePath=Join-Path $directory 'mods/preloaded/state.toml'
        $state=Get-Content $statePath -Raw
        $pattern='(?s)(\[\[feature\]\]\s*package_id = "doom.presentation"\s*id = "widescreen"\s*enabled = true)(?=\s*\[\[feature\]\])'
        if(-not [regex]::IsMatch($state,$pattern)){throw 'Expected enabled widescreen fixture without saved values'}
        [regex]::Replace($state,$pattern,('$1'+"`n`n[feature.values]`naspect = `"$Aspect`"`n")) | Set-Content $statePath
    }
    if($Rotations) {
        $statePath=Join-Path $directory 'mods/preloaded/state.toml'
        $state=Get-Content $statePath -Raw
        $pattern='(?s)(package_id = "doom.rotations"\s*id = "pc-rotations"\s*enabled = )false'
        if(-not [regex]::IsMatch($state,$pattern)){throw 'Expected disabled rotation fixture'}
        $state=[regex]::Replace($state,$pattern,'${1}true')
        $wadPath=(Join-Path $root 'DOOM.WAD').Replace('\','/')
        if(-not (Test-Path $wadPath)){throw 'Owned DOOM.WAD required for rotation test'}
        $state+="`n[[resource]]`npackage_id = `"doom.rotations`"`nfeature_id = `"pc-rotations`"`nid = `"doom-wad`"`npath = `"$wadPath`"`n"
        $state | Set-Content $statePath
    }
    $difficulty=if($role -eq 'host'){$HostDifficulty}else{$GuestDifficulty}
    $animated=if($MarineSprites -eq 'animated'){1}else{0}
    "MultiplayerSoundEffects = 1`nAnimatedMarines = $animated`nCoopDifficulty = $difficulty`nDeathmatchFragLimit = $(if($role -eq 'host'){$FragLimit}else{0})" | Set-Content (Join-Path $directory 'xband-experiment.ini')
}}
$names=@('DOOM_RENDER_STATS','DOOM_XBAND_TEST_DM_FRAG','DOOM_XBAND_TEST_ROUND_VOTE_LEVEL','DOOM_XBAND_TEST_DM_ROUND','SDL_VIDEODRIVER','SDL_AUDIODRIVER','SNESRECOMP_RUN_FRAMES','SNESRECOMP_SCREENSHOT','SNESRECOMP_SCREENSHOT_FRAME',
    'SNESRECOMP_FRAMEDUMP_START','SNESRECOMP_FRAMEDUMP_END','SNESRECOMP_FRAMEDUMP_PIXELS',
    'DOOM_XBAND_ENGINE_PROBE','DOOM_XBAND_FIXED_PROBE','DOOM_XBAND_PROBE_START','DOOM_XBAND_PROBE_RETURN_FIRE',
    'DOOM_XBAND_UDP_ROLE','DOOM_XBAND_UDP_BIND','DOOM_XBAND_UDP_PEER','DOOM_XBAND_UDP_ID','DOOM_XBAND_UDP_KEY',
    'DOOM_XBAND_INGAME_VOTE','DOOM_XBAND_TEST_VOTE_LEVEL','DOOM_XBAND_VOTED_LEVEL','DOOM_XBAND_LAN_SESSION',
    'DOOM_XBAND_PROBE_VIEW','DOOM_XBAND_OFFLINE_BOT','SNESRECOMP_AUDIO_OUTPUT_WAV','DOOM_XBAND_MODE','DOOM_XBAND_TEST_MUTUAL_VIEW','DOOM_XBAND_NO_UI',
    'DOOM_XBAND_TEST_EXIT_SCENE','DOOM_XBAND_TEST_COOP_TRANSITION','DOOM_XBAND_TEST_COOP_INVENTORY','DOOM_XBAND_TEST_COOP_ACTIONS','DOOM_XBAND_TEST_COOP_PATH','DOOM_XBAND_TEST_COOP_FINALE','DOOM_XBAND_TEST_COOP_HUMAN_EXIT','SNESRECOMP_DUMP_DIR')
$prior=@{};foreach($name in $names){$prior[$name]=[Environment]::GetEnvironmentVariable($name,'Process')}
$processes=@()
try {
    if(-not $VerifyOnly) {
    @{sha256=(Get-FileHash $exe).Hash;romSha256=(Get-FileHash -LiteralPath $RomPath).Hash;mode=$Mode;marineSprites=$MarineSprites;rotations=[bool]$Rotations;mutualView=[bool]$MutualView;coopTransition=[bool]$CoopTransition;coopPath=$CoopPath;coopFinale=[bool]$CoopFinale;distinctInventory=[bool]$DistinctInventory;postTransitionActions=[bool]$PostTransitionActions;hostChoice=$HostChoice;guestChoice=$GuestChoice;startedUtc=[DateTime]::UtcNow.ToString('o')} |
        ConvertTo-Json | Set-Content (Join-Path $casePath 'run.json')
    $key=New-Object byte[] 32;$rng=[Security.Cryptography.RandomNumberGenerator]::Create();$rng.GetBytes($key);$rng.Dispose()
    # Low nibble4 makes choices3/9 resolve to index9 with the original lottery.
    $key[0]=($key[0] -band 240) -bor 4
    $env:DOOM_XBAND_UDP_KEY=[BitConverter]::ToString($key).Replace('-','')
    $env:DOOM_XBAND_UDP_ID=[Guid]::NewGuid().ToString('N').Substring(0,16)
    $env:DOOM_RENDER_STATS='1'
    $env:SDL_VIDEODRIVER='dummy';$env:SDL_AUDIODRIVER='dummy';$env:SNESRECOMP_RUN_FRAMES='3600'
    $env:DOOM_XBAND_ENGINE_PROBE='1';$env:DOOM_XBAND_FIXED_PROBE='1';$env:DOOM_XBAND_PROBE_START='1'
    $env:DOOM_XBAND_TEST_DM_ROUND=if($FragLimit){''}else{'1'}
    $env:DOOM_XBAND_TEST_DM_FRAG=if($FragLimit){'1'}else{''}
    $env:DOOM_XBAND_MODE=$Mode
    $env:DOOM_XBAND_TEST_COOP_PATH=$CoopPath
    $env:DOOM_XBAND_TEST_COOP_HUMAN_EXIT=''
    $env:DOOM_XBAND_TEST_COOP_FINALE=if($CoopFinale){'1'}else{''}
    $env:DOOM_XBAND_TEST_MUTUAL_VIEW=if($FragLimit){'1'}else{''}
    $env:DOOM_XBAND_NO_UI='1'
    $env:DOOM_XBAND_TEST_EXIT_SCENE=if($FragLimit){''}else{'1'}
    $env:DOOM_XBAND_TEST_COOP_TRANSITION=if($CoopTransition){'1'}else{''}
    $env:DOOM_XBAND_TEST_COOP_INVENTORY=if($DistinctInventory){'1'}else{''}
    $env:DOOM_XBAND_TEST_COOP_ACTIONS=if($PostTransitionActions){'1'}else{''}
    $env:DOOM_XBAND_PROBE_RETURN_FIRE='0';$env:DOOM_XBAND_INGAME_VOTE='1';$env:DOOM_XBAND_LAN_SESSION='1'
    $env:DOOM_XBAND_OFFLINE_BOT='0';$env:DOOM_XBAND_VOTED_LEVEL='0'
    $env:SNESRECOMP_SCREENSHOT_FRAME=if($MutualView -or $CoopFinale){[string]$captureFrame}else{'180'}
    $env:SNESRECOMP_FRAMEDUMP_START=[string]$captureFrame;$env:SNESRECOMP_FRAMEDUMP_END=[string]$captureFrame;$env:SNESRECOMP_FRAMEDUMP_PIXELS='1'
    $reservation=New-Object Net.Sockets.UdpClient([Net.IPEndPoint]::new([Net.IPAddress]::Loopback,0))
    $port=$reservation.Client.LocalEndPoint.Port;$reservation.Close()
    foreach($role in $roles) {
        $directory=Join-Path $profiles $role;$capture=Join-Path $casePath $role
        $env:DOOM_XBAND_UDP_ROLE=if($Offline){''}else{$role};$env:DOOM_XBAND_PROBE_VIEW=if($role -eq 'host'){'0'}else{'1'}
        $env:DOOM_XBAND_UDP_BIND=if($role -eq 'host'){"127.0.0.1:$port"}else{'127.0.0.1:0'}
        $env:DOOM_XBAND_UDP_PEER=if($role -eq 'host'){''}else{"127.0.0.1:$port"}
        $env:DOOM_XBAND_TEST_VOTE_LEVEL=if($role -eq 'host'){[string]$HostChoice}else{[string]$GuestChoice}
        $env:DOOM_XBAND_TEST_ROUND_VOTE_LEVEL=if($role -eq 'host'){[string]$NextHostChoice}else{[string]$NextGuestChoice}
        $env:SNESRECOMP_SCREENSHOT=Join-Path $capture 'vote-screen.ppm'
        $env:SNESRECOMP_AUDIO_OUTPUT_WAV=if($NativeBoot){Join-Path $capture 'native-audio.wav'}else{$null}
        $arguments='--xband-profile "{0}" --no-launcher --config "{0}\config.ini" --framedump "{1}" --rom "{2}"' -f $directory,$capture,$RomPath
        if($Offline){$arguments+=' --xband-offline-bot 0'}
        $child=Start-Process $exe -ArgumentList $arguments -WorkingDirectory $directory -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $capture 'stdout.log') -RedirectStandardError (Join-Path $capture 'stderr.log')
        # Retain the native handle so redirected Windows processes preserve
        # their exit code even when HasExited observes termination first.
        $null=$child.Handle;$processes+=$child
    }
    $deadline=[DateTime]::UtcNow.AddSeconds(90)
    do {
        $live=@($processes | Where-Object {-not $_.HasExited})
        foreach($process in $live){[void]$process.WaitForExit(500)}
        if([DateTime]::UtcNow -gt $deadline){throw 'In-game vote test exceeded 90 seconds'}
    } while($live.Count)
    foreach($process in $processes) {
        $process.WaitForExit();$process.Refresh()
        if($null -eq $process.ExitCode){throw 'Candidate exit code was unavailable'}
        if($process.ExitCode -ne 0){throw "Candidate process failed with exit code $($process.ExitCode)"}
    }
    }
    $checks=@{}
    foreach($role in $roles) {
        $profile=Join-Path $profiles $role;$capture=Join-Path $casePath $role
        foreach($file in @('xband-engine-probe.log','xband-vote.log','last_run_report.json')+$(if($Offline){@()}else{@('xband-link.log')})) {Copy-Item (Join-Path $profile $file) $capture}
        $report=Get-Content (Join-Path $capture 'last_run_report.json') -Raw | ConvertFrom-Json
        $log=Get-Content (Join-Path $capture 'xband-engine-probe.log') -Raw
        $vote=Get-Content (Join-Path $capture 'xband-vote.log') -Raw
        if($report.reason -ne 'atexit' -or $null -ne $report.seh){throw "Abnormal exit: $role"}
        if($log -match 'fault=1'){throw "Engine fault: $role"}
        $rendererLog=Get-Content (Join-Path $capture 'stderr.log') -Raw
        if($rendererLog -match '\[doom-replay-failed\]|failures=[1-9]'){throw "Renderer failure: $role"}
        foreach($event in 'deathmatch-native-fade-start','deathmatch-native-fade-complete','deathmatch-level-loading','deathmatch-level-staged','deathmatch-level-playing') {
            if($log -notmatch $event){throw "Missing $event : $role"}
        }
        if($vote -notmatch 'round-vote-reentry'){throw "No second ballot: $role"}
        if($FragLimit -and $log -notmatch "deathmatch-native-fade-start[^\r\n]*frags=$FragLimit,0 "){throw "Native last frag did not end the round at $FragLimit : $role"}
        $newVote=$vote.Substring($vote.IndexOf('round-vote-reentry'))
        if(-not $Offline -and $newVote -notmatch "choices=$NextHostChoice,$NextGuestChoice confirmed=3"){throw "Next-round votes did not agree: $role"}

        $after=$log.Substring($log.LastIndexOf('deathmatch-level-playing'))
        if($after -notmatch 'fixed-world-tick[^\r\n]*tick=120[^\r\n]*world_crc=([0-9a-f]+)'){throw "No120 updates after voting: $role"}
        $checks[$role]=$Matches[1]
    }
    if(-not $Offline -and $checks.host -ne $checks.guest){throw 'Post-vote worlds diverged'}
    @{normalExits=$true;offline=[bool]$Offline;fragLimit=$FragLimit;nextChoices=@($NextHostChoice,$NextGuestChoice);nativeFade=$true;votingReentry=$true;nextRoundTick=120;worldCRC=$checks.host;sha256=(Get-FileHash $exe).Hash} | ConvertTo-Json | Tee-Object (Join-Path $casePath 'verified.json')
} finally {
    foreach($process in $processes){if(-not $process.HasExited){$process.Kill();$process.WaitForExit()}}
    foreach($name in $names){[Environment]::SetEnvironmentVariable($name,$prior[$name],'Process')}
}
