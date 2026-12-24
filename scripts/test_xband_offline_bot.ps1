param([ValidateRange(0,21)][int]$Level=0,
      [ValidatePattern('^DoomSNESRecomp(?:-[a-z0-9-]+-test)?\.exe$')][string]$Executable='DoomSNESRecomp.exe',
      [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$EvidenceName='offline-bot',
      [switch]$RequireRouting,[switch]$RequireCombat,[switch]$RequireFrag,[switch]$Voting,[switch]$Cooperative,[switch]$LeadRoute,[ValidateRange(2400,12000)][int]$Frames=2400,
      [ValidateSet('','normal','secret-return','episode2-secret','episode3-secret')][string]$CampaignRoute='',[switch]$CaptureAudio,[switch]$AllowContinuousCombat,
      [ValidateRange(1,4)][int]$RouteCycles=1,[switch]$MapRoute,
      [ValidateSet('','16:9')][string]$Aspect='',
      [ValidateRange(0,4)][int]$Difficulty=2,[ValidateRange(1,4)][int]$ResolutionScale=1,[switch]$OriginalAspect,[ValidateSet('build','build-xband-experiment')][string]$BuildDirectory='build-xband-experiment')
$ErrorActionPreference='Stop'
if($CampaignRoute -and (-not $Cooperative -or $Voting -or $LeadRoute -or $Frames -lt 3600)){throw 'Campaign route needs offline co-op, no voting/scripted route and at least3600 fields'}
if($MapRoute -and ($CampaignRoute -or $LeadRoute -or $Voting)){throw 'Automap route is a separate scripted gameplay case'}
if($CampaignRoute -eq 'episode2-secret'){$Level=9}
if($CampaignRoute -eq 'episode3-secret'){$Level=18}
$root=Split-Path -Parent $PSScriptRoot
$build=Join-Path $root $BuildDirectory
$exe=Join-Path $build $Executable
$profile=Join-Path $build "offline-bot-test/$EvidenceName-map-$Level"
$evidence=Join-Path $root "build-evidence/xband-engine-20261023/$EvidenceName-map-$Level"
if(Test-Path (Join-Path $evidence 'verified.json')){throw 'Choose fresh evidence; preserve the previous run'}
if($Cooperative -and $RequireFrag){throw 'Co-op does not award deathmatch frags'}
if($LeadRoute -and (-not $Cooperative -or $Voting)){throw 'Scripted leader route requires co-op without native voting'}
if($RouteCycles -gt 1 -and (-not $LeadRoute -or $Frames -lt 1300+1716*$RouteCycles)){throw 'Repeated route needs scripted co-op and enough fields for every cycle'}
if(Get-Process -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $exe}){throw 'Close experiment windows before this developer test'}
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
if($OriginalAspect -and $Aspect){throw 'Select original aspect or explicit widescreen, not both'}
if($Aspect) {
    $statePath=Join-Path $profile 'mods/preloaded/state.toml'
    $state=Get-Content $statePath -Raw
    $pattern='(?s)(\[\[feature\]\]\s*package_id = "doom.presentation"\s*id = "widescreen"\s*enabled = true)(?=\s*\[\[feature\]\])'
    if(-not [regex]::IsMatch($state,$pattern)){throw 'Expected enabled widescreen fixture without saved values'}
    [regex]::Replace($state,$pattern,('$1'+"`n`n[feature.values]`naspect = `"$Aspect`"`n")) | Set-Content $statePath
}
if($OriginalAspect -or $ResolutionScale -gt 1) {
    $statePath=Join-Path $profile 'mods/preloaded/state.toml'
    $state=Get-Content $statePath -Raw
    if($OriginalAspect) {
        $pattern='(?s)(package_id = "doom.presentation"\s*id = "widescreen"\s*enabled = )true'
        if(-not [regex]::IsMatch($state,$pattern)){throw 'Expected widescreen source fixture'}
        $state=[regex]::Replace($state,$pattern,'${1}false')
    }
    if($ResolutionScale -gt 1) {
        $pattern='(?s)(package_id = "doom.presentation"\s*id = "render-resolution"\s*enabled = )false'
        if(-not [regex]::IsMatch($state,$pattern)){throw 'Expected disabled resolution source fixture'}
        $state=[regex]::Replace($state,$pattern,('${1}true'+"`n`n[feature.values]`nscale = `"$ResolutionScale`""))
    }
    $state | Set-Content $statePath
}
"MultiplayerSoundEffects = 1`nAnimatedMarines = 1`nCoopDifficulty = $Difficulty" | Set-Content (Join-Path $profile 'xband-experiment.ini')
if($Voting) {
    Add-Content (Join-Path $profile 'xband-experiment.ini') 'OfflineLevelVoting = 1'
    $paced=(Get-Content (Join-Path $profile 'config.ini') -Raw).Replace('DisableFrameDelay = 1','DisableFrameDelay = 0')
    $paced | Set-Content (Join-Path $profile 'config.ini')
}
$names=@('SDL_VIDEODRIVER','SDL_AUDIODRIVER','SNESRECOMP_RUN_FRAMES','DOOM_XBAND_NO_UI','DOOM_XBAND_TEST_VOTE_LEVEL','SNESRECOMP_DUMP_DIR',
    'DOOM_XBAND_TEST_COOP_TRANSITION','DOOM_XBAND_TEST_EXIT_SCENE','DOOM_XBAND_TEST_COOP_HUMAN_EXIT','DOOM_XBAND_TEST_COOP_PATH','DOOM_XBAND_TEST_COOP_INVENTORY',
    'SNESRECOMP_FRAMEDUMP_START','SNESRECOMP_FRAMEDUMP_END','SNESRECOMP_FRAMEDUMP_PIXELS','SNESRECOMP_AUDIO_OUTPUT_WAV')
$prior=@{};foreach($name in $names){$prior[$name]=[Environment]::GetEnvironmentVariable($name,'Process')}
try {
    $env:SDL_VIDEODRIVER='dummy';$env:SDL_AUDIODRIVER='dummy';$env:SNESRECOMP_RUN_FRAMES=[string]$Frames;$env:DOOM_XBAND_NO_UI='1'
    $env:DOOM_XBAND_TEST_VOTE_LEVEL=if($Voting){[string]$Level}else{''}
    foreach($name in 'DOOM_XBAND_TEST_COOP_TRANSITION','DOOM_XBAND_TEST_EXIT_SCENE','DOOM_XBAND_TEST_COOP_HUMAN_EXIT','DOOM_XBAND_TEST_COOP_INVENTORY') {
        [Environment]::SetEnvironmentVariable($name,$(if($CampaignRoute){'1'}else{''}),'Process')
    }
    $env:DOOM_XBAND_TEST_COOP_PATH=$CampaignRoute
    $env:SNESRECOMP_AUDIO_OUTPUT_WAV=if($CaptureAudio){Join-Path $evidence 'native-audio.wav'}else{''}
    $flag=if($Cooperative){'--xband-offline-coop'}else{'--xband-offline-bot'}
    $arguments='--xband-profile "{0}" --no-launcher --config "{0}\config.ini" {1} {2} --rom "{3}"' -f $profile,$flag,$Level,(Join-Path $root 'Doom (USA).sfc')
    if($CampaignRoute -or -not ($LeadRoute -or $MapRoute)) {
        $captureFrame=$Frames-300
        $env:SNESRECOMP_FRAMEDUMP_START=[string]$captureFrame;$env:SNESRECOMP_FRAMEDUMP_END=[string]$captureFrame;$env:SNESRECOMP_FRAMEDUMP_PIXELS='0'
        $arguments+=' --framedump "'+$evidence+'"'
    }
    if($LeadRoute) {
        $route=Join-Path $evidence 'leader-route.txt'
        # Explicit scripted integration case; not evidence of native voting.
        $motion="wait 400`npress start 1`nwait 150`npress start 1`nwait 150`npress a 1`nwait 150`npress a 1`nwait 250`ndump leader-before`n"
        if($RouteCycles -eq 1){$motion+="press up 240`nwait 30`npress right 48`npress up 240`nwait 300`n"}
        else {foreach($cycle in 1..$RouteCycles) {
            $motion+="press up 240`nwait 30`npress right 48`npress up 240`nwait 300`ndump leader-away-$cycle`n"
            $motion+="press down 240`nwait 30`npress left 48`npress down 240`nwait 300`ndump leader-return-$cycle`n"
        }}
        $motion+="dump leader-after`n";$motion | Set-Content $route
        $env:SNESRECOMP_DUMP_DIR=$evidence;$arguments+=' --script "'+$route+'"'
    }
    if($MapRoute) {
        $route=Join-Path $evidence 'automap-route.txt'
        # Explicit startup inputs, then actual Select toggles and RAM captures.
        # This is gameplay/map integration, not native direct-boot evidence.
        "wait 400`npress start 1`nwait 150`npress start 1`nwait 150`npress a 1`nwait 150`npress a 1`nwait 250`ndump map-before`npress select 12`nwait 60`ndump map-open`nwait 60`ndump map-held`npress select 12`nwait 60`ndump map-closed`nwait 60`ndump map-resumed`npress right 60`ndump map-turned`n" | Set-Content $route
        $env:SNESRECOMP_DUMP_DIR=$evidence;$arguments+=' --script "'+$route+'"'
    }
    # Unscripted cases let offline initialization own boot.
    $peer=Start-Process $exe -ArgumentList $arguments -WorkingDirectory $profile -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $evidence 'stdout.log') -RedirectStandardError (Join-Path $evidence 'stderr.log')
    $null=$peer.Handle
    $deadline=[DateTime]::UtcNow.AddSeconds([Math]::Max(60,$Frames/30+30))
    while(-not $peer.WaitForExit(500)) {
        if([DateTime]::UtcNow -gt $deadline){throw 'Bounded offline bot game did not finish'}
    }
    $peer.Refresh();if($peer.ExitCode -ne 0){throw 'Offline bot process failed'}
    $report=Get-Content (Join-Path $profile 'last_run_report.json') -Raw | ConvertFrom-Json
    if($report.reason -ne 'atexit' -or $null -ne $report.seh){throw 'Abnormal offline game exit'}
    if($report.status.frame -ne $Frames){throw 'Offline run ended before its requested field count'}
    $peer.Refresh();if($null -eq $peer.ExitCode -or $peer.ExitCode -ne 0){throw 'Offline process failed'}
    $log=Get-Content (Join-Path $profile 'xband-engine-probe.log') -Raw
    $log=$log.Substring($log.LastIndexOf('probe-armed'))
    if($log -match 'fault=1' -or $log -notmatch 'fixed-world-tick.*tick=240'){throw 'Offline game did not advance normally'}
    if($Cooperative -and $log -notmatch 'coop-object-audit skill=[124] expected=(\d+) allocated=(\d+)'){throw 'Offline game did not enter co-op'}
    if($Cooperative -and $Matches[1] -ne $Matches[2]){throw 'Co-op multiplayer allocation mismatch'}
    if($Cooperative -and $log -match 'coop-difficulty level=\d+ difficulty=(\d+) spawn_mask=(\d+) monsters=(\d+)') {
        if([int]$Matches[1] -ne $Difficulty -or [int]$Matches[2] -ne @(1,1,2,4,4)[$Difficulty]){throw 'Native co-op difficulty differs from selection'}
    } elseif($Cooperative -and $Difficulty -ne 2){throw 'Missing native difficulty evidence'}
    if($log -notmatch 'bot-summary ticks=(\d+) visible=(\d+) firing_inputs=(\d+)'){throw 'Bot was not active'}
    $ticks=[int]$Matches[1];$visible=[int]$Matches[2];$fire=[int]$Matches[3]
    if($RequireCombat -and (!$visible -or !$fire)){throw 'Bot did not find and fire at the opponent'}
    $scores=[regex]::Matches($log,'frags=(\d+),(\d+)')
    $botFrags=if($scores.Count){[int]$scores[$scores.Count-1].Groups[2].Value}else{0}
    if($RequireFrag -and $botFrags -lt 1){throw 'Bot did not earn a frag'}
    $routed=0
    if($log -match 'routed_ticks=(\d+)'){$routed=[int]$Matches[1]}
    if($RequireRouting -and $routed -lt 1){throw 'Native bot never used a map route'}
    if($ticks -lt 240){throw 'Bot did not run for enough updates'}
    $following=0;if($log -match 'following_ticks=(\d+)'){$following=[int]$Matches[1]}
    if($Cooperative -and !$following -and !($AllowContinuousCombat -and $visible)){throw 'Companion never followed its leader or entered the permitted continuous combat case'}
    if($CampaignRoute) {
        $expectedStages=switch($CampaignRoute){'normal'{@(1,2,3)}'secret-return'{@(1,2,8,3)}'episode2-secret'{@(17,12)}'episode3-secret'{@(26,24)}}
        $departures=[regex]::Matches($log,'coop-inventory-departure level=(\d+) health=(\d+,\d+) bullets=(\d+,\d+) armor=(\d+,\d+)')
        $stages=[regex]::Matches($log,'coop-level-staged level=(\d+) expected=(\d+) allocated=(\d+) health=(\d+,\d+) bullets=(\d+,\d+) armor=(\d+,\d+) keys=(\d+,\d+)')
        if($stages.Count -ne $expectedStages.Count -or $departures.Count -ne $stages.Count){throw 'Missing or extra native campaign transition'}
        for($i=0;$i -lt $stages.Count;$i++) {
            $stage=$stages[$i];$departure=$departures[$i]
            if([int]$stage.Groups[1].Value -ne $expectedStages[$i] -or $stage.Groups[2].Value -ne $stage.Groups[3].Value){throw 'Wrong campaign target or multiplayer object allocation'}
            foreach($field in 0,1,2){if($stage.Groups[4+$field].Value -ne $departure.Groups[2+$field].Value){throw 'Native inventory changed during level load'}}
            $preparedKey=$CampaignRoute -eq 'episode2-secret' -and $expectedStages[$i] -eq 17
            $expectedKeys=if($preparedKey){'4,4'}else{'0,0'}
            if($stage.Groups[7].Value -ne $expectedKeys){throw 'Campaign keys did not match fresh/prepared state'}
            if($preparedKey -and $log -notmatch 'coop-test-exit-key level=17 keys=4,4'){throw 'Missing explicit yellow-key fixture preparation'}
        }
        $wram=[IO.File]::ReadAllBytes((Join-Path $evidence ('frame_{0:d6}_wram.bin' -f $captureFrame)))
        if($wram[0x6d1] -ne $expectedStages[-1]){throw 'CPU did not reach the final campaign map'}
    }
    $routeDistances=@();$routeFinalSpacing=0
    if($LeadRoute) {
        $nativeLevel=@(0,1,2,3,4,6,7,8,9,11,12,14,16,17,18,19,20,21,23,24,25,26)[$Level]
        foreach($stage in 'before','after') {
            $cpu=[IO.File]::ReadAllBytes((Join-Path $evidence "leader-$stage.wram.bin"))
            if($cpu[0x6d1] -ne $nativeLevel){throw 'Scripted leader route ran on a different native map'}
        }
        $first=[IO.File]::ReadAllBytes((Join-Path $evidence 'leader-before.sram.bin'))
        $last=[IO.File]::ReadAllBytes((Join-Path $evidence 'leader-after.sram.bin'))
        if($log -notmatch 'native-pair-ready[^\r\n]*p0=([0-9a-f]+) p1=([0-9a-f]+)'){throw 'Missing native player identities'}
        $bodies=@([Convert]::ToInt32($Matches[1],16),[Convert]::ToInt32($Matches[2],16))
        foreach($body in $bodies) {
            $distance=[Math]::Abs([BitConverter]::ToInt16($last,$body+8)-[BitConverter]::ToInt16($first,$body+8))+[Math]::Abs([BitConverter]::ToInt16($last,$body+12)-[BitConverter]::ToInt16($first,$body+12))
            if($RouteCycles -gt 1) {
                $previous=$first;$distance=0
                foreach($cycle in 1..$RouteCycles){foreach($stage in 'away','return') {
                    $next=[IO.File]::ReadAllBytes((Join-Path $evidence "leader-$stage-$cycle.sram.bin"))
                    $distance+=[Math]::Abs([BitConverter]::ToInt16($next,$body+8)-[BitConverter]::ToInt16($previous,$body+8))+[Math]::Abs([BitConverter]::ToInt16($next,$body+12)-[BitConverter]::ToInt16($previous,$body+12))
                    $previous=$next
                }}
            }
            if($distance -lt 64*$RouteCycles){throw "Scripted co-op actor $body did not move with the route"}
            $routeDistances+=$distance
        }
        $routeFinalSpacing=[Math]::Abs([BitConverter]::ToInt16($last,$bodies[0]+8)-[BitConverter]::ToInt16($last,$bodies[1]+8))+[Math]::Abs([BitConverter]::ToInt16($last,$bodies[0]+12)-[BitConverter]::ToInt16($last,$bodies[1]+12))
        if($RouteCycles -gt 1 -and $routeFinalSpacing -gt 192){throw 'Companion did not return near the leader after repeated movement'}
    }
    $filesToKeep=@('last_run_report.json','xband-engine-probe.log')
    if($Voting) {
        $voteLog=Get-Content (Join-Path $profile 'xband-vote.log') -Raw
        $voteLog=$voteLog.Substring($voteLog.LastIndexOf('ingame-start'))
        if($voteLog -notmatch 'choices=(\d+),(\d+) confirmed=3.*boot=1 selected=(\d+)' -or $voteLog -notmatch 'direct-level-entry'){throw 'Offline ballot did not complete and load its selected level'}
        $filesToKeep+='xband-vote.log'
    } elseif(-not ($LeadRoute -or $MapRoute)) {
        $voteLog=Get-Content (Join-Path $profile 'xband-vote.log') -Raw
        $voteLog=$voteLog.Substring($voteLog.LastIndexOf('ingame-start'))
        $nativeLevel=@(0,1,2,3,4,6,7,8,9,11,12,14,16,17,18,19,20,21,23,24,25,26)[$Level]
        if(-not $CampaignRoute) {
            $wram=[IO.File]::ReadAllBytes((Join-Path $evidence ('frame_{0:d6}_wram.bin' -f $captureFrame)))
            if($wram[0x6d1] -ne $nativeLevel){throw 'Native CPU loaded a different offline starting map'}
        }
        if($voteLog -notmatch "direct=1 level=$nativeLevel(?:\r|\n|$)"){throw 'Wrong direct offline starting map'}
        foreach($event in 'skip-logos','offline-driver-ready','direct-level-entry') {
            if($voteLog -notmatch "native-boot $event(?:\s|$)"){throw "Missing direct boot step: $event"}
        }
        if($voteLog -match 'intermission-ready|ingame-vote ' -or $log -match 'voted-level-requested'){throw 'Direct offline launch took a ballot or initial-map detour'}
        $filesToKeep+='xband-vote.log'
    }
    if($MapRoute) {
        $snapshots=@{}
        foreach($stage in 'before','open','held','closed','resumed','turned') {
            $ram=[IO.File]::ReadAllBytes((Join-Path $evidence "map-$stage.sram.bin"))
            $snapshots[$stage]=$ram
            $expected=if($stage -in 'open','held'){1}else{0}
            if([BitConverter]::ToUInt16($ram,0x1e6) -ne $expected){throw "Automap state incorrect at $stage"}
        }
        $body=[BitConverter]::ToUInt16($snapshots['resumed'],0x18c)
        if([BitConverter]::ToUInt16($snapshots['resumed'],$body+20) -eq [BitConverter]::ToUInt16($snapshots['turned'],$body+20)){throw 'Turning did not resume after closing automap'}
    }
    $renderLog=Get-Content (Join-Path $evidence 'stderr.log') -Raw
    if($renderLog -match '\[doom-replay-failed\]|failures=[1-9]'){throw 'Offline gameplay produced renderer failures'}
    if($ResolutionScale -gt 1 -and $renderLog -notmatch "resolution=$ResolutionScale(?: |$)"){throw 'Missing requested high-resolution telemetry'}
    if($CaptureAudio) {
        $audio=[IO.File]::ReadAllBytes((Join-Path $evidence 'native-audio.wav'))
        if($audio.Length -lt 48000 -or [Text.Encoding]::ASCII.GetString($audio,0,4) -ne 'RIFF'){throw 'Native audio capture missing'}
        $nonzero=0;for($i=44;$i+1 -lt $audio.Length;$i+=2){if([BitConverter]::ToInt16($audio,$i) -ne 0){$nonzero++;if($nonzero -ge 100){break}}}
        if($nonzero -lt 100){throw 'Native level audio is silent after direct boot'}
    }
    foreach($file in $filesToKeep){Copy-Item (Join-Path $profile $file) $evidence}
    @{level=$Level;cooperative=[bool]$Cooperative;campaignRoute=$CampaignRoute;scriptedLeaderRoute=[bool]$LeadRoute;automapRoute=[bool]$MapRoute;routeCycles=$RouteCycles;routeDistances=$routeDistances;routeFinalSpacing=$routeFinalSpacing;requestedFrames=$Frames;resolutionScale=$ResolutionScale;originalAspect=[bool]$OriginalAspect;botTicks=$ticks;followingTicks=$following;visibleUpdates=$visible;firingInputs=$fire;routedTicks=$routed;botFrags=$botFrags;normalExit=$true;engineFaults=0;rendererFailures=0;sha256=(Get-FileHash $exe).Hash} |
        ConvertTo-Json | Tee-Object (Join-Path $evidence 'verified.json')
} finally {
    if($peer -and -not $peer.HasExited){$peer.Kill();$peer.WaitForExit()}
    foreach($name in $names){[Environment]::SetEnvironmentVariable($name,$prior[$name],'Process')}
}
