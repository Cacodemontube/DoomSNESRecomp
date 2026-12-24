param([ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$EvidenceName='rotation-import-concurrent',
      [ValidateRange(2,8)][int]$Peers=4,[ValidateRange(1,10)][int]$Trials=4)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$evidence=Join-Path $root "build-evidence/$EvidenceName"
if(Test-Path $evidence){throw 'Choose fresh evidence to preserve previous results'}
New-Item -ItemType Directory $evidence | Out-Null
$exe=Join-Path $root 'build-xband-experiment/doom_xband_marine_capture_test.exe'
$rom=Join-Path $root 'Doom (USA).sfc';$wad=Join-Path $root 'DOOM.WAD'
$results=@()
foreach($trial in 1..$Trials) {
    $cache=Join-Path $evidence "cache-$trial";$processes=@()
    try {
        foreach($peer in 1..$Peers) {
            $p=Start-Process $exe -ArgumentList ('"{0}" "{1}" "{2}"' -f $rom,$wad,$cache) -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $evidence "$trial-$peer.stdout") -RedirectStandardError (Join-Path $evidence "$trial-$peer.stderr")
            $null=$p.Handle;$processes+=$p
        }
        $deadline=[DateTime]::UtcNow.AddSeconds(30)
        foreach($p in $processes) {
            while(-not $p.WaitForExit(500)){if([DateTime]::UtcNow -gt $deadline){throw 'Concurrent import test timed out'}}
            $p.Refresh();$results+=@{trial=$trial;pid=$p.Id;exit=$p.ExitCode}
            if($null -eq $p.ExitCode -or $p.ExitCode -ne 0){throw 'Concurrent import/pose test failed'}
        }
        if(@(Get-ChildItem $cache -Directory | Where-Object {$_.Name -like '*.importing-*'}).Count){throw 'Owned staging directories remain'}
    } finally {
        foreach($p in $processes){if(-not $p.HasExited){$p.Kill();$p.WaitForExit()}}
        $results | ConvertTo-Json | Set-Content (Join-Path $evidence 'results.json')
    }
}
@{passed=$Peers*$Trials;peers=$Peers;trials=$Trials;exeSha256=(Get-FileHash $exe).Hash} | ConvertTo-Json | Tee-Object (Join-Path $evidence 'verified.json')
