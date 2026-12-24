param([ValidateSet('offline','offline-coop','pair')][string]$Mode='offline', [switch]$SmokeTest)
$ErrorActionPreference='Stop'
# This file is also copied beside the experiment executable.
$build=$PSScriptRoot
if(-not (Test-Path (Join-Path $build 'DoomSNESRecomp.exe'))) {
    $build=Join-Path (Split-Path $PSScriptRoot -Parent) 'build-xband-experiment'
}
try {
    $exe=Join-Path $build 'DoomSNESRecomp.exe'
    $rom=(Get-Content (Join-Path $build 'rom.cfg') -Raw).Trim()
    if(-not (Test-Path -LiteralPath $rom -PathType Leaf)){throw 'Select your Doom (USA).sfc ROM in the normal launcher first, then retry.'}
    # Settings apply only to this helper and its children.
    Get-ChildItem Env: | Where-Object { $_.Name -like 'DOOM_XBAND_*' -or $_.Name -in @('SDL_VIDEODRIVER','SDL_AUDIODRIVER','SNESRECOMP_RUN_FRAMES','SNESRECOMP_DUMP_DIR') } |
        ForEach-Object { [Environment]::SetEnvironmentVariable($_.Name,$null,'Process') }
    $env:DOOM_XBAND_ENGINE_PROBE='1'
    $env:DOOM_XBAND_FIXED_PROBE='1'
    $env:DOOM_XBAND_PROBE_START='1'
    $env:DOOM_XBAND_PROBE_RETURN_FIRE='0'
    $cooperative=$false
    $preferences=Join-Path $build 'xband-experiment.ini'
    if(Test-Path -LiteralPath $preferences) {
        foreach($line in Get-Content -LiteralPath $preferences) {
            if($line -match '^\s*Cooperative\s*=\s*(-?\d+)'){$cooperative=$Matches[1] -eq '1'}
        }
    }
    $env:DOOM_XBAND_MODE=if($Mode -eq 'offline-coop' -or ($Mode -eq 'pair' -and $cooperative)){'coop'}else{'deathmatch'}
    if($Mode -ne 'pair'){$env:DOOM_XBAND_OFFLINE_BOT='1'}
    if($SmokeTest){$env:SDL_VIDEODRIVER='dummy';$env:SDL_AUDIODRIVER='dummy';$env:SNESRECOMP_RUN_FRAMES='2500'}
    $roles=if($Mode -eq 'pair'){@('host','guest')}else{@('offline')}
    $profiles=Join-Path $build 'play-checkpoint'
    $files=Get-ChildItem (Join-Path $build 'assets'),(Join-Path $build 'mods') -Recurse -File |
        Where-Object { -not $_.LinkType -and $_.Name -notlike 'state.toml*' -and $_.Extension -notin '.sav','.srm' }
    foreach($role in $roles) {
        $directory=Join-Path $profiles $role
        New-Item -ItemType Directory -Force $directory | Out-Null
        foreach($file in $files) {
            $relative=$file.FullName.Substring($build.Length).TrimStart([char[]]'\/')
            $destination=Join-Path $directory $relative
            New-Item -ItemType Directory -Force (Split-Path $destination) | Out-Null
            Copy-Item -LiteralPath $file.FullName -Destination $destination
        }
        if(-not (Test-Path (Join-Path $directory 'config.ini'))) {
            $initial=Get-Content (Join-Path $build 'xband-probe-config.ini') -Raw
            # Probe configurations intentionally run uncapped; playable
            # shortcuts must retain the emulated audio/simulation clock.
            $initial=[regex]::Replace($initial,'(?m)^DisableFrameDelay\s*=.*$','DisableFrameDelay = 0')
            $initial | Set-Content (Join-Path $directory 'config.ini')
        }
        # Older shortcut profiles can retain the uncapped probe setting even
        # after the helper is updated. Migrate that key on reused profiles
        # too; leave the user's other graphics/audio/control choices intact.
        $configPath=Join-Path $directory 'config.ini'
        $existingConfig=[IO.File]::ReadAllText($configPath)
        $pacedConfig=[regex]::Replace($existingConfig,'(?im)^[ \t]*DisableFrameDelay[ \t]*=[^\r\n]*','DisableFrameDelay = 0')
        if($pacedConfig -ne $existingConfig){[IO.File]::WriteAllText($configPath,$pacedConfig)}
        foreach($relative in @('mods/preloaded/state.toml','keybinds.ini')) {
            $destination=Join-Path $directory $relative
            if(-not (Test-Path $destination)){Copy-Item (Join-Path $build $relative) $destination}
        }
        if(Test-Path (Join-Path $build 'xband-experiment.ini')) {
            Copy-Item (Join-Path $build 'xband-experiment.ini') (Join-Path $directory 'xband-experiment.ini')
        } elseif(-not (Test-Path (Join-Path $directory 'xband-experiment.ini'))) {
            "MultiplayerSoundEffects = 0`nAnimatedMarines = 1" | Set-Content (Join-Path $directory 'xband-experiment.ini')
        }
    }
    if($Mode -eq 'pair') {
        $env:DOOM_XBAND_INGAME_VOTE='1'
        if($SmokeTest){$env:DOOM_XBAND_TEST_VOTE_LEVEL='0'}
        $a=New-Object Net.Sockets.UdpClient([Net.IPEndPoint]::new([Net.IPAddress]::Loopback,0))
        $b=New-Object Net.Sockets.UdpClient([Net.IPEndPoint]::new([Net.IPAddress]::Loopback,0))
        $portA=$a.Client.LocalEndPoint.Port;$portB=$b.Client.LocalEndPoint.Port;$a.Close();$b.Close()
        $key=New-Object byte[] 32;$random=[Security.Cryptography.RandomNumberGenerator]::Create()
        $random.GetBytes($key);$random.Dispose()
        $env:DOOM_XBAND_UDP_KEY=[BitConverter]::ToString($key).Replace('-','')
        $env:DOOM_XBAND_UDP_ID=[Guid]::NewGuid().ToString('N').Substring(0,16)
    }
    $processes=@()
    foreach($role in $roles) {
        $directory=Join-Path $profiles $role
        if($Mode -eq 'pair') {
            $env:DOOM_XBAND_UDP_ROLE=$role
            $env:DOOM_XBAND_PROBE_VIEW=if($role -eq 'host'){'0'}else{'1'}
            $env:DOOM_XBAND_UDP_BIND=if($role -eq 'host'){"127.0.0.1:$portA"}else{"127.0.0.1:$portB"}
            $env:DOOM_XBAND_UDP_PEER=if($role -eq 'host'){"127.0.0.1:$portB"}else{"127.0.0.1:$portA"}
        }
        # The native ballot owns startup and direct level loading. A menu
        # input script would interfere with voting and the player's controls.
        $arguments='--xband-profile "{0}" --no-launcher --config "{0}\config.ini" --rom "{1}"' -f $directory,$rom
        if($Mode -ne 'pair') {
            # Use the same title-owned boot path as the launcher, including
            # its optional offline ballot and native direct level loading.
            $flag=if($Mode -eq 'offline-coop'){'--xband-offline-coop'}else{'--xband-offline-bot'}
            $arguments='--xband-profile "{0}" --no-launcher --config "{0}\config.ini" {1} 0 --rom "{2}"' -f $directory,$flag,$rom
            if($SmokeTest){$env:DOOM_XBAND_TEST_VOTE_LEVEL='0'}
        }
        $style=if($SmokeTest){'Hidden'}else{'Normal'}
        $child=Start-Process -FilePath $exe -ArgumentList $arguments -WorkingDirectory $directory -WindowStyle $style -PassThru
        $null=$child.Handle;$processes+=$child
    }
    foreach($process in $processes){$process.WaitForExit();$process.Refresh();if($null -eq $process.ExitCode -or $process.ExitCode -ne 0){throw 'A test window did not exit normally. See its last_run_report.json.'}}
} catch {
    $_ | Out-String | Set-Content (Join-Path $build 'checkpoint-launch-error.txt')
    if($SmokeTest){Write-Error $_;exit 1}
    Add-Type -AssemblyName System.Windows.Forms
    [Windows.Forms.MessageBox]::Show($_.Exception.Message,'XBAND checkpoint') | Out-Null
    exit 1
}
