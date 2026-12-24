param([ValidateRange(0,21)][int]$HostChoice=3,[ValidateRange(0,21)][int]$GuestChoice=9,
      [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$EvidenceName='ingame-vote-live',
      [string]$Executable='DoomSNESRecomp-ingame-vote-test.exe',[switch]$VerifyOnly,[switch]$NativeBoot,
      [ValidateSet('deathmatch','coop')][string]$Mode='deathmatch',[string]$RomPath='',[switch]$MutualView,[switch]$CoopTransition,[switch]$DistinctInventory,[switch]$PostTransitionActions,
      [ValidateSet('','normal','secret','secret-return','episode2-secret','episode3-secret')][string]$CoopPath='',[switch]$CoopFinale,
      [ValidateSet('','16:9')][string]$Aspect='',
      [ValidateRange(0,4)][int]$HostDifficulty=2,[ValidateRange(0,4)][int]$GuestDifficulty=2,
      [ValidateSet('animated','original')][string]$MarineSprites='animated',[switch]$Rotations,[ValidateSet('build','build-xband-experiment')][string]$BuildDirectory='build-xband-experiment')
$ErrorActionPreference='Stop'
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
$build=Join-Path $root $BuildDirectory
$exe=[IO.Path]::GetFullPath((Join-Path $build $Executable))
if((Split-Path -Parent $exe) -ne [IO.Path]::GetFullPath($build) -or -not (Test-Path -LiteralPath $exe)){throw 'Candidate must exist in the experiment build folder'}
$casePath=Join-Path $root "build-evidence/xband-ingame-vote-20261024/$EvidenceName"
$profiles=Join-Path $build "ingame-vote-test/$EvidenceName"
if(-not $VerifyOnly -and (Test-Path (Join-Path $casePath 'run.json'))){throw 'Choose fresh evidence; this run already exists'}
if(Get-Process -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $exe}){throw 'Close existing candidate windows before the developer test'}
New-Item -ItemType Directory -Force $casePath | Out-Null
$files=Get-ChildItem (Join-Path $build 'assets'),(Join-Path $build 'mods') -Recurse -File |
    Where-Object {-not $_.LinkType -and $_.Name -notlike 'state.toml*' -and $_.Extension -notin '.sav','.srm'}
if(-not $VerifyOnly){foreach($role in 'host','guest') {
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
        $pattern='(?s)(\[\[feature\]\]\s*package_id = "doom.presentation"\s*id = "widescreen"\s*enabled = )(?:true|false)(?:\s*\[feature.values\][^\[]*)?(?=\s*\[\[|$)'
        if(-not [regex]::IsMatch($state,$pattern)){throw 'Expected widescreen feature in the private test profile'}
        [regex]::Replace($state,$pattern,('${1}true'+"`n`n[feature.values]`naspect = `"$Aspect`"`n`n")) | Set-Content $statePath
    }
    if($Rotations) {
        $statePath=Join-Path $directory 'mods/preloaded/state.toml'
        $state=Get-Content $statePath -Raw
        $pattern='(?s)(package_id = "doom.rotations"\s*id = "pc-rotations"\s*enabled = )(?:false|true)'
        if(-not [regex]::IsMatch($state,$pattern)){throw 'Expected rotation feature in the private test profile'}
        $state=[regex]::Replace($state,$pattern,'${1}true')
        $wadPath=(Join-Path $root 'DOOM.WAD').Replace('\','/')
        if(-not (Test-Path $wadPath)){throw 'Owned DOOM.WAD required for rotation test'}
        if($state -notmatch '(?s)\[\[resource\]\]\s*package_id = "doom.rotations"\s*feature_id = "pc-rotations"\s*id = "doom-wad"') {
            $state+="`n[[resource]]`npackage_id = `"doom.rotations`"`nfeature_id = `"pc-rotations`"`nid = `"doom-wad`"`npath = `"$wadPath`"`n"
        }
        $state | Set-Content $statePath
    }
    $difficulty=if($role -eq 'host'){$HostDifficulty}else{$GuestDifficulty}
    $animated=if($MarineSprites -eq 'animated'){1}else{0}
    "MultiplayerSoundEffects = 1`nAnimatedMarines = $animated`nCoopDifficulty = $difficulty" | Set-Content (Join-Path $directory 'xband-experiment.ini')
}}
$names=@('DOOM_RENDER_STATS','SDL_VIDEODRIVER','SDL_AUDIODRIVER','SNESRECOMP_RUN_FRAMES','SNESRECOMP_SCREENSHOT','SNESRECOMP_SCREENSHOT_FRAME',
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
    $env:SDL_VIDEODRIVER='dummy';$env:SDL_AUDIODRIVER='dummy';$env:SNESRECOMP_RUN_FRAMES=if($longRoute){'3300'}else{'2700'}
    $env:DOOM_XBAND_ENGINE_PROBE='1';$env:DOOM_XBAND_FIXED_PROBE='1';$env:DOOM_XBAND_PROBE_START='1'
    $env:DOOM_XBAND_MODE=$Mode
    $env:DOOM_XBAND_TEST_COOP_PATH=$CoopPath
    $env:DOOM_XBAND_TEST_COOP_HUMAN_EXIT=''
    $env:DOOM_XBAND_TEST_COOP_FINALE=if($CoopFinale){'1'}else{''}
    $env:DOOM_XBAND_TEST_MUTUAL_VIEW=if($MutualView){'1'}else{''}
    $env:DOOM_XBAND_NO_UI=if($MutualView -or $CoopTransition -or $CoopFinale){'1'}else{''}
    $env:DOOM_XBAND_TEST_EXIT_SCENE=if($CoopTransition){'1'}else{''}
    $env:DOOM_XBAND_TEST_COOP_TRANSITION=if($CoopTransition){'1'}else{''}
    $env:DOOM_XBAND_TEST_COOP_INVENTORY=if($DistinctInventory){'1'}else{''}
    $env:DOOM_XBAND_TEST_COOP_ACTIONS=if($PostTransitionActions){'1'}else{''}
    $env:DOOM_XBAND_PROBE_RETURN_FIRE='0';$env:DOOM_XBAND_INGAME_VOTE='1';$env:DOOM_XBAND_LAN_SESSION='1'
    $env:DOOM_XBAND_OFFLINE_BOT='0';$env:DOOM_XBAND_VOTED_LEVEL='0'
    $env:SNESRECOMP_SCREENSHOT_FRAME=if($MutualView -or $CoopFinale){[string]$captureFrame}else{'180'}
    $env:SNESRECOMP_FRAMEDUMP_START=[string]$captureFrame;$env:SNESRECOMP_FRAMEDUMP_END=[string]$captureFrame;$env:SNESRECOMP_FRAMEDUMP_PIXELS='1'
    $reservation=New-Object Net.Sockets.UdpClient([Net.IPEndPoint]::new([Net.IPAddress]::Loopback,0))
    $port=$reservation.Client.LocalEndPoint.Port;$reservation.Close()
    foreach($role in 'host','guest') {
        $directory=Join-Path $profiles $role;$capture=Join-Path $casePath $role
        $env:DOOM_XBAND_UDP_ROLE=$role;$env:DOOM_XBAND_PROBE_VIEW=if($role -eq 'host'){'0'}else{'1'}
        $env:DOOM_XBAND_UDP_BIND=if($role -eq 'host'){"127.0.0.1:$port"}else{'127.0.0.1:0'}
        $env:DOOM_XBAND_UDP_PEER=if($role -eq 'host'){''}else{"127.0.0.1:$port"}
        $env:DOOM_XBAND_TEST_VOTE_LEVEL=if($role -eq 'host'){[string]$HostChoice}else{[string]$GuestChoice}
        $env:SNESRECOMP_SCREENSHOT=Join-Path $capture 'vote-screen.ppm'
        $env:SNESRECOMP_AUDIO_OUTPUT_WAV=if($NativeBoot){Join-Path $capture 'native-audio.wav'}else{$null}
        $arguments='--xband-profile "{0}" --no-launcher --config "{0}\config.ini" --framedump "{1}" --rom "{2}"' -f $directory,$capture,$RomPath
        # No script: tests the actual title-owned voting and boot input filter.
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
    $selected=if($HostChoice -eq $GuestChoice){$HostChoice}else{([int][Math]::Floor(($HostChoice+$GuestChoice)/2)+21+48)%22}
    $native=@(0,1,2,3,4,6,7,8,9,11,12,14,16,17,18,19,20,21,23,24,25,26)[$selected]
    if($CoopTransition){$native=if($CoopPath -eq 'normal'){3}elseif($CoopPath -eq 'secret'){8}else{1}}
    if($CoopPath -eq 'secret-return'){$native=3}
    if($CoopPath -eq 'episode2-secret'){$native=12}
    if($CoopPath -eq 'episode3-secret'){$native=24}
    if($CoopFinale){$native=27}
    $checks=@{}
    $allocation=@{}
    foreach($role in 'host','guest') {
        $directory=Join-Path $profiles $role;$capture=Join-Path $casePath $role
        foreach($name in 'last_run_report.json','xband-vote.log','xband-engine-probe.log','xband-link.log'){Copy-Item (Join-Path $directory $name) (Join-Path $capture $name)}
        $report=Get-Content (Join-Path $capture 'last_run_report.json') -Raw | ConvertFrom-Json
        if($report.reason -ne 'atexit' -or $null -ne $report.seh){throw "Abnormal $role exit"}
        $vote=Get-Content (Join-Path $capture 'xband-vote.log') -Raw
        $vote=$vote.Substring($vote.LastIndexOf('ingame-start'))
        if($vote -match 'failed=1' -or $vote -notmatch "boot=1 selected=$selected(?:\r|\n|$)"){throw "In-game vote did not agree: $role"}
        if($NativeBoot) {
            foreach($event in 'skip-logos','intermission-ready','direct-level-entry') {
                if($vote -notmatch "native-boot $event(?:\s|$)"){throw "Missing native startup step ${event}: $role"}
            }
            if($vote -match 'native-boot .*failed'){throw "Native boot/sound command failed: $role"}
            if($vote.IndexOf('native-boot intermission-ready') -gt $vote.IndexOf('ingame-vote role=')) {
                throw "Ballot advanced before the native sound driver was ready: $role"
            }
            foreach($cue in '4 parameter=5','4 parameter=3','36 parameter=513') {
                if($cue -eq '4 parameter=5' -and $HostChoice -eq $GuestChoice){continue}
                if($vote -notmatch "native-cue command=$cue(?:\s|$)"){throw "Missing native cue ${cue}: $role"}
            }
            $audio=[IO.File]::ReadAllBytes((Join-Path $capture 'native-audio.wav'))
            if($audio.Length -lt 48000 -or [Text.Encoding]::ASCII.GetString($audio,0,4) -ne 'RIFF'){throw "Missing native PCM: $role"}
            # The retail SPC upload takes several seconds. Use its observed
            # completion and direct-level entry to check an interval entirely
            # inside voting, rather than assuming startup audio begins at0.
            $ready=[regex]::Match($vote,'native-boot intermission-ready elapsed_ms=(\d+)')
            $release=[regex]::Match($vote,'native-boot direct-level-entry elapsed_ms=(\d+)')
            if(-not $ready.Success -or -not $release.Success){throw 'Missing audio interval timestamps'}
            $from=[int64]$ready.Groups[1].Value+500
            $until=[Math]::Min([int64]$release.Groups[1].Value-500,$from+1000)
            if($until -le $from){throw 'No measurable vote-only audio interval'}
            $bytesPerSecond=[BitConverter]::ToUInt32($audio,28)
            $first=44+4*[int64][Math]::Floor($from*$bytesPerSecond/4000)
            $last=44+4*[int64][Math]::Floor($until*$bytesPerSecond/4000)
            $nonzero=0
            for($sample=$first;$sample -lt [Math]::Min($audio.Length,$last);$sample+=2) {
                if([BitConverter]::ToInt16($audio,$sample) -ne 0){$nonzero++}
            }
            if($nonzero -lt 100){throw "Silent startup/vote audio: $role"}
        }
        $ram=[IO.File]::ReadAllBytes((Join-Path $capture ('frame_{0:d6}_wram.bin' -f $captureFrame)))
        if($ram[0x6d1] -ne $native){throw "Wrong native map in ${role}: $($ram[0x6d1]) expected $native"}
        $log=Get-Content (Join-Path $capture 'xband-engine-probe.log') -Raw
        $log=$log.Substring($log.LastIndexOf('probe-armed'))
        if($log -match 'fault=1' -or $log -notmatch 'fixed-world-ready'){throw "Native world failed: $role"}
        if($Mode -eq 'coop' -and $log -match 'coop-difficulty level=\d+ difficulty=(\d+) spawn_mask=(\d+) monsters=(\d+)') {
            if([int]$Matches[1] -ne $HostDifficulty -or [int]$Matches[2] -ne @(1,1,2,4,4)[$HostDifficulty]){throw "Host difficulty not applied before native allocation: $role"}
        } elseif($Mode -eq 'coop' -and $HostDifficulty -ne 2){throw "Missing host difficulty evidence: $role"}
        if($CoopFinale) {
            foreach($event in 'coop-finale-test-ready','coop-campaign-complete','coop-native-ending-consumed','coop-native-ending-complete') {
                if($log -notmatch [regex]::Escape($event)){throw "Missing native finale event ${event}: $role"}
            }
        }
        if($CoopTransition) {
            foreach($stage in [regex]::Matches($log,'coop-level-staged level=(\d+) expected=(\d+) allocated=(\d+)')) {
                if($stage.Groups[2].Value -ne $stage.Groups[3].Value){throw "Campaign multiplayer allocation mismatch in ${role} at level $($stage.Groups[1].Value)"}
                if($DistinctInventory -and $log -notmatch "coop-level-staged level=$($stage.Groups[1].Value) .*health=73,142 bullets=31,63 armor=35,80 keys=0,0") {
                    throw "Campaign inventories changed across level $($stage.Groups[1].Value): $role"
                }
            }
            $firstStage=if($CoopPath -eq 'episode2-secret'){17}elseif($CoopPath -eq 'episode3-secret'){26}else{1}
            foreach($event in 'coop-level-loading',"coop-level-staged level=$firstStage",'coop-level-playing') {
                if($log -notmatch [regex]::Escape($event)){throw "Missing native cooperative transition step ${event}: $role"}
            }
            if($CoopPath) {
                $targets=if($CoopPath -in @('episode2-secret','episode3-secret')){@($firstStage,$native)}else{@(2,$native)}
                foreach($target in $targets) {
                    if($log -notmatch "coop-level-staged level=$target "){throw "Missing campaign route stage ${target}: $role"}
                }
                if($CoopPath -eq 'secret-return' -and $log -notmatch 'coop-level-staged level=8 '){throw "Missing secret map on return route: $role"}
                if($CoopPath -eq 'episode2-secret' -and ($log -notmatch 'coop-test-exit-key level=17 keys=4,4' -or
                    $log -notmatch 'coop-level-staged level=17 .*keys=4,4' -or $log -notmatch 'coop-level-staged level=12 .*keys=0,0')) {
                    throw "Prepared yellow key/reset missing on native route: $role"
                }
            }
            if($DistinctInventory -and $log -notmatch "coop-level-staged level=$firstStage .*health=73,142 bullets=31,63 armor=35,80 keys=0,0") {
                throw "Cooperative inventories did not survive the native level change: $role"
            }
            if($PostTransitionActions -and $log -notmatch 'coop-post-transition-actions moved=1,1 fired=1,1') {
                throw "Cooperative movement/shooting did not resume for both players: $role"
            }
        }
        if($log -match "$Mode-object-audit skill=[124] expected=(\d+) allocated=(\d+)") {
            if($Matches[1] -ne $Matches[2]){throw "Multiplayer-only allocation audit failed: $role"}
            $allocation[$role]=[int]$Matches[2]
        } elseif($Mode -eq 'coop' -or $MutualView) {
            throw "Missing multiplayer-only allocation audit: $role"
        }
        $checks[$role]=@{}
        foreach($m in [regex]::Matches($log,'fixed-world-tick[^\r\n]*tick=(\d+)[^\r\n]*world_crc=([0-9a-f]+)')){$checks[$role][$m.Groups[1].Value]=$m.Groups[2].Value}
        if($CoopFinale) {
            $terminal=[regex]::Match($log,'coop-campaign-complete[^\r\n]*tick=(\d+)[^\r\n]*world_crc=([0-9a-f]+)')
            if(!$terminal.Success -or [int]$terminal.Groups[1].Value -le 0 -or $terminal.Groups[2].Value -eq '00000000'){throw "Missing confirmed terminal world: $role"}
            $checks[$role]['terminal']=$terminal.Groups[1].Value+':'+$terminal.Groups[2].Value
        }
        $rendererLog=Get-Content (Join-Path $capture 'stderr.log') -Raw
        if($Rotations -and $rendererLog -notmatch 'rotations=1'){throw "Rotation assets did not load: $role"}
        if($rendererLog -match '\[doom-replay-failed\]|failures=[1-9]'){throw "Renderer failure: $role"}
        if(-not (Test-Path (Join-Path $capture 'vote-screen.ppm'))){throw "Missing live vote image: $role"}
    }
    $requiredTicks=if($CoopFinale){@('terminal')}else{@('120','240')}
    foreach($tick in $requiredTicks) {
        if(-not $checks.host.ContainsKey($tick) -or -not $checks.guest.ContainsKey($tick) -or $checks.host[$tick] -ne $checks.guest[$tick]){throw "World divergence/missing update$tick"}
    }
    $sha256=(Get-FileHash $exe).Hash
    if(Test-Path (Join-Path $casePath 'run.json')) {
        $run=Get-Content (Join-Path $casePath 'run.json') -Raw | ConvertFrom-Json
        if($run.hostChoice -ne $HostChoice -or $run.guestChoice -ne $GuestChoice){throw 'Recorded vote choices differ from requested verification'}
        if($run.mode -and $run.mode -ne $Mode){throw 'Recorded mode differs from requested verification'}
        if($null -ne $run.rotations -and $run.rotations -ne [bool]$Rotations){throw 'Recorded rotation setting differs from verification'}
        if($null -ne $run.marineSprites -and $run.marineSprites -ne $MarineSprites){throw 'Recorded marine sprite setting differs from verification'}
        if($null -ne $run.mutualView -and $run.mutualView -ne [bool]$MutualView){throw 'Recorded view scene differs from requested verification'}
        if($CoopPath -ne [string]$run.coopPath){throw 'Recorded campaign route differs from requested verification'}
        if([bool]$run.coopFinale -ne [bool]$CoopFinale){throw 'Recorded finale scene differs from requested verification'}
        if($null -ne $run.coopTransition -and $run.coopTransition -ne [bool]$CoopTransition){throw 'Recorded cooperative transition differs from requested verification'}
        if($null -ne $run.distinctInventory -and $run.distinctInventory -ne [bool]$DistinctInventory){throw 'Recorded inventory fixture differs from requested verification'}
        if($null -ne $run.postTransitionActions -and $run.postTransitionActions -ne [bool]$PostTransitionActions){throw 'Recorded post-transition actions differ from requested verification'}
        if($run.romSha256 -and $run.romSha256 -ne (Get-FileHash -LiteralPath $RomPath).Hash){throw 'Recorded ROM differs from requested verification'}
        $sha256=$run.sha256
    }
    @{ingameVote=$true;mode=$Mode;marineSprites=$MarineSprites;rotations=[bool]$Rotations;mutualView=[bool]$MutualView;coopTransition=[bool]$CoopTransition;coopPath=$CoopPath;coopFinale=[bool]$CoopFinale;distinctInventory=[bool]$DistinctInventory;postTransitionActions=[bool]$PostTransitionActions;multiplayerObjects=$allocation;nativeBoot=[bool]$NativeBoot;choices=@($HostChoice,$GuestChoice);selectedIndex=$selected;nativeLevel=$native;matchedTicks=$requiredTicks;normalExits=$true;rendererFailures=0;sha256=$sha256} |
        ConvertTo-Json | Tee-Object (Join-Path $casePath 'verified.json')
} finally {
    foreach($name in $names){[Environment]::SetEnvironmentVariable($name,$prior[$name],'Process')}
    foreach($process in $processes){if(-not $process.HasExited){Stop-Process -Id $process.Id -Force}}
}
