param([ValidatePattern('^DoomSNESRecomp-[a-z0-9-]+-test\.exe$')][string]$Executable='DoomSNESRecomp-bot-weapons-test.exe',
      [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$EvidenceName='coop12-companion-maps',
      [ValidateRange(0,21)][int[]]$Levels=(0..21),
      [ValidateSet('','16:9')][string]$Aspect='')
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$destination=Join-Path $root "build-evidence/$EvidenceName"
if(Test-Path $destination){throw 'Choose fresh sweep evidence; do not overwrite earlier runs'}
if(@($Levels | Select-Object -Unique).Count -ne $Levels.Count){throw 'Duplicate map indices'}
New-Item -ItemType Directory -Path $destination | Out-Null
$hash=(Get-FileHash (Join-Path $root "build-xband-experiment/$Executable")).Hash
@{executable=$Executable;sha256=$hash;levels=$Levels;frames=2400;cooperative=$true;aspect=$Aspect;entry='native direct offline boot';leader='idle';startedUtc=[DateTime]::UtcNow.ToString('o')} |
 ConvertTo-Json | Set-Content (Join-Path $destination 'run.json')
$results=@()
foreach($level in $Levels) {
 $case='{0}-map{1:d2}' -f $EvidenceName,$level
 Write-Output ('Starting native companion map {0} ({1}/{2})' -f $level,($results.Count+1),$Levels.Count)
 try {
  & (Join-Path $PSScriptRoot 'test_xband_offline_bot.ps1') -Executable $Executable -EvidenceName $case -Level $level -Cooperative -AllowContinuousCombat -Frames 2400 -Aspect $Aspect *> (Join-Path $destination ('map{0:d2}.log' -f $level))
  $proof=Join-Path $root "build-evidence/xband-engine-20261023/$case-map-$level/verified.json"
  $verified=Get-Content $proof -Raw | ConvertFrom-Json
  if($verified.sha256 -ne $hash){throw 'Executable changed during sweep'}
  if($env:DOOM_RENDER_STATS) {
   $render=Get-Content (Join-Path (Split-Path $proof -Parent) 'stderr.log') -Raw
   $samples=[regex]::Matches($render,'\[doom-render\][^\r\n]*supported=1[^\r\n]*failures=(\d+) interval=(\d+)')
   if(-not $samples.Count -or $render -match '\[doom-replay-failed\]|failures=[1-9]'){throw 'Missing or failing renderer evidence'}
   if($samples[$samples.Count-1].Groups[2].Value -ne '3'){throw 'Multiplayer camera did not retain three-field cadence'}
  }
  $results+=@{level=$level;passed=$true;proof=$proof;botTicks=$verified.botTicks;followingTicks=$verified.followingTicks;visibleUpdates=$verified.visibleUpdates;firingInputs=$verified.firingInputs}
  $results | ConvertTo-Json -Depth 4 | Set-Content (Join-Path $destination 'results.json')
  Write-Output ('Passed native companion map {0}: ticks={1} following={2} visible={3} firing={4}' -f $level,$verified.botTicks,$verified.followingTicks,$verified.visibleUpdates,$verified.firingInputs)
 } catch {
  $results+=@{level=$level;passed=$false;error=$_.Exception.Message}
  $results | ConvertTo-Json -Depth 4 | Set-Content (Join-Path $destination 'results.json')
  throw
 }
}
@{passed=$results.Count;sha256=$hash;cooperative=$true;leader='idle';levels=$Levels;completedUtc=[DateTime]::UtcNow.ToString('o')} |
 ConvertTo-Json | Tee-Object (Join-Path $destination 'verified.json')
