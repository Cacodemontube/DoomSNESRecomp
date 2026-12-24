param([Parameter(Mandatory=$true)][string]$EvidenceRoot,
      [string]$CasePrefix='runtime-view-',[switch]$Fixed)
$ErrorActionPreference='Stop'
function Assert-Condition([bool]$Condition,[string]$Message) {
    if(-not $Condition) { throw $Message }
}
$fixedTicks=@()
$results=foreach($view in 0,1) {
    $folder=Join-Path $EvidenceRoot "$CasePrefix$view"
    $captures=@{}
    foreach($name in 'view-before','view-local-move','view-remote-fire','view-local-fire') {
        $bytes=[IO.File]::ReadAllBytes((Join-Path $folder "$name.sram.bin"))
        Assert-Condition ($bytes.Length -eq 65536) "Invalid SRAM: $view/$name"
        $localBody=0x5a8e+38*$view
        $otherBody=0x5a8e+38*($view -bxor 1)
        $selected=[BitConverter]::ToUInt16($bytes,0x18c)
        Assert-Condition ($selected -eq $localBody) "Wrong view: $view/$name"
        $x=[BitConverter]::ToInt16($bytes,$localBody+8)
        $y=[BitConverter]::ToInt16($bytes,$localBody+12)
        Assert-Condition (([BitConverter]::ToInt16($bytes,0x22) -eq $x) -and
            ([BitConverter]::ToInt16($bytes,0x24) -eq $y)) "Wrong camera: $view/$name"
        Assert-Condition ([BitConverter]::ToUInt16($bytes,0x1d0) -eq
            [BitConverter]::ToUInt16($bytes,0x5e)) "Pistol ammo display disagrees: $view/$name"
        $captures[$name]=@{
            x=$x; y=$y
            otherX=[BitConverter]::ToInt16($bytes,$otherBody+8)
            otherY=[BitConverter]::ToInt16($bytes,$otherBody+12)
            ammo=[BitConverter]::ToUInt16($bytes,0x5e)
        }
    }
    $before=$captures['view-before']; $move=$captures['view-local-move']
    Assert-Condition (($before.x -ne $move.x) -or ($before.y -ne $move.y)) "Primary controller did not move view $view"
    Assert-Condition (($before.otherX -eq $move.otherX) -and ($before.otherY -eq $move.otherY)) "Primary controller moved opponent in view $view"
    Assert-Condition ($captures['view-remote-fire'].ammo -eq $before.ammo) "Opponent firing spent local ammo in view $view"
    Assert-Condition ($captures['view-local-fire'].ammo -lt $before.ammo) "Local firing did not spend ammo in view $view"
    $report=Get-Content (Join-Path $folder 'report.json') -Raw | ConvertFrom-Json
    Assert-Condition (($report.reason -eq 'atexit') -and ($null -eq $report.seh)) "Abnormal exit in view $view"
    $log=Get-Content (Join-Path $folder 'engine.log') -Raw
    # A copied tail can include one preceding run's shutdown; inspect this run.
    $start=$log.LastIndexOf('probe-armed')
    Assert-Condition ($start -ge 0) "Missing probe start for view $view"
    $log=$log.Substring($start)
    Assert-Condition (($log -notmatch 'fault=1') -and ($log -notmatch 'input-replaced')) "Runtime fault/input overwrite in view $view"
    Assert-Condition ($log -match "shutdown.*ammo=43,43.*view=$view") "Both controllers did not fire independently in view $view"
    $ticks=$null;$fields=$null
    if($Fixed) {
        Assert-Condition ($log -match 'fixed-world-shutdown[^\r\n]*tick=(\d+)[^\r\n]*fields=(\d+)') "Missing fixed-world shutdown: $view"
        $ticks=[uint64]$Matches[1];$fields=[uint64]$Matches[2]
        Assert-Condition (($ticks -gt 0) -and ($fields -eq 3*$ticks)) "Wrong fixed-world duration: $view"
        $fixedTicks+=$ticks
    }
    [pscustomobject]@{view=$view;camera=$true;localMovement=$true;independentAmmo=$true;normalExit=$true;ticks=$ticks;fields=$fields}
}
if($Fixed) { Assert-Condition ($fixedTicks[0] -eq $fixedTicks[1]) 'Selected view changes elapsed simulation ticks' }
$results | ConvertTo-Json
