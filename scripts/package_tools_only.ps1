param([string]$Name='')
$ErrorActionPreference='Stop'
$script="$PSScriptRoot/../../DoomSNESTools/scripts/package_tools_only.ps1"
if([string]::IsNullOrWhiteSpace($Name)){& powershell -NoProfile -ExecutionPolicy Bypass -File $script}else{& powershell -NoProfile -ExecutionPolicy Bypass -File $script -Name $Name}
exit $LASTEXITCODE
