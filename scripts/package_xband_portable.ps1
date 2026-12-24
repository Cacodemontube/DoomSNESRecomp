param([string]$Name='DoomSNESRecomp-XBAND-coop13-Windows-x64',
      [ValidatePattern('^playable-[a-z0-9-]+$')][string]$Checkpoint='playable-relay-policy',
      [ValidatePattern('^[a-zA-Z0-9.-]+$')][string]$Version='0.04-xband-coop13')
$ErrorActionPreference='Stop'
if($Name -notmatch '^DoomSNESRecomp-XBAND-[a-zA-Z0-9-]+$'){throw 'Invalid portable package name'}
$root=Split-Path -Parent $PSScriptRoot
$source=Join-Path $root "build-xband-experiment/$Checkpoint"
$destination=Join-Path $root "dist/$Name"
$archive="$destination.zip"
if((Test-Path $destination) -or (Test-Path $archive)){throw 'Preserve prior packages; choose a fresh name'}
New-Item -ItemType Directory -Path $destination | Out-Null
foreach($entry in 'mods','licenses','DoomSNESRecomp.exe','config.ini','keybinds.ini','xband-experiment.ini','xband-probe-config.ini',
 'Play offline co-op.cmd','Play XBAND offline.cmd','Play XBAND two windows.cmd','start_xband_checkpoint.ps1') {
 Copy-Item -LiteralPath (Join-Path $source $entry) -Destination $destination -Recurse
}
# Imported rotation patches are derived from the developer's own WAD.
# Copy only bundled UI assets; each recipient imports their own WAD.
New-Item -ItemType Directory -Path (Join-Path $destination 'assets') | Out-Null
foreach($asset in Get-ChildItem (Join-Path $source 'assets')) {
 if($asset.Name -ne 'pc-rotations'){Copy-Item -LiteralPath $asset.FullName -Destination (Join-Path $destination 'assets') -Recurse}
}
[IO.File]::WriteAllText((Join-Path $destination 'rom.cfg'),'')
$intro="Extract this ZIP fully before playing. Open DoomSNESRecomp.exe and select`r`nyour own Doom (USA).sfc ROM. After selecting it once, the offline shortcuts`r`ncan use that selection. Each PC needs its own extracted folder and ROM.`r`n`r`n"
$intro+(Get-Content (Join-Path $source 'START HERE.txt') -Raw) | Set-Content (Join-Path $destination 'START HERE.txt')
$hash=(Get-FileHash (Join-Path $destination 'DoomSNESRecomp.exe')).Hash
if($hash -ne (Get-FileHash (Join-Path $source 'DoomSNESRecomp.exe')).Hash){throw 'Executable differs'}
$files=Get-ChildItem $destination -Recurse -File
$bad=$files | Where-Object {$_.Extension -in '.sfc','.smc','.sav','.srm','.log','.wad','.lmp' -or $_.Name -match 'last_run_report|netplay_secret|xband-online-test-secret'}
if($bad){throw 'Portable package contains a ROM, save, report or account file'}
@{version=$Version;executableSha256=$hash;romIncluded=$false} | ConvertTo-Json | Set-Content (Join-Path $destination 'build-info.json')
Compress-Archive -LiteralPath $destination -DestinationPath $archive
$archiveHash=(Get-FileHash $archive).Hash
"$archiveHash  $Name.zip" | Set-Content "$archive.sha256.txt"
@{folder=$destination;archive=$archive;archiveSha256=$archiveHash;executableSha256=$hash;files=$files.Count+1} | ConvertTo-Json
