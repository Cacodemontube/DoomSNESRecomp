param(
    [string]$BuildDirectory = 'build',
    [string]$Name = 'DoomSNESRecomp-Tools-v0_19-Friends-Test-20261025-Windows-x64'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$build = [IO.Path]::GetFullPath((Join-Path $root $BuildDirectory))
$toolsBuild=[IO.Path]::GetFullPath((Join-Path $root '../DoomSNESTools/build'))
if($Name -notmatch '^[a-zA-Z0-9_-]+$'){throw 'Invalid package name.'}
$stage = Join-Path $root "dist/$Name"
if(Test-Path -LiteralPath $stage){throw "Package already exists: $stage"}
if((Get-Content "$build/CMakeCache.txt" -Raw) -notmatch 'DOOM_SNESED_TEST:BOOL=ON'){throw 'Configure this game build with DOOM_SNESED_TEST=ON first.'}
$binary=[IO.File]::ReadAllBytes("$build/DoomSNESRecomp.exe")
if([BitConverter]::ToUInt16($binary,([BitConverter]::ToInt32($binary,0x3c)+4)) -ne 0x8664){throw 'The native build must be Windows x64.'}
& powershell -NoProfile -ExecutionPolicy Bypass -File "$root/editor/build_editor.ps1" -OutputDirectory $toolsBuild -Platform x64
if($LASTEXITCODE){throw 'Editor build failed.'}
New-Item -ItemType Directory -Force $stage,"$stage/licenses","$stage/source/editor" | Out-Null
Copy-Item -LiteralPath "$build/DoomSNESRecomp.exe" -Destination $stage
foreach($folder in @('assets','mods')){Copy-Item -LiteralPath "$build/$folder" -Destination $stage -Recurse}
foreach($file in (Get-ChildItem -LiteralPath "$stage/mods" -File -Recurse | Where-Object Name -In @('state.toml','state.toml.tmp'))){Remove-Item -LiteralPath $file.FullName}
Copy-Item -LiteralPath "$toolsBuild/DoomSNESed.exe","$toolsBuild/DoomSNESconv.exe","$toolsBuild/DoomSNESAudio.dll" -Destination $stage
Copy-Item -LiteralPath "$toolsBuild/editor-data" -Destination $stage -Recurse
Copy-Item -LiteralPath "$build/licenses/Geometry-GPL-3.0.txt","$build/licenses/DoomFX-GPL-3.0.txt" -Destination "$stage/licenses"
Copy-Item -LiteralPath "$root/../DoomSNESTools/editor/DoomSNESed/NOTICE.txt" -Destination "$stage/DoomSNESed-NOTICE.txt"
Copy-Item -LiteralPath "$root/../DoomSNESTools/editor/README.md" -Destination "$stage/DOOMSNESed-README.md"
Copy-Item -LiteralPath "$toolsBuild/DOOMSNES-TOOLS.md" -Destination "$stage/DOOMSNES-TOOLS.md"
foreach($notes in Get-ChildItem -LiteralPath $toolsBuild -Filter 'DOOMSNES-TOOLS-*.md' -File){Copy-Item -LiteralPath $notes.FullName -Destination $stage}
foreach($file in (& git -C $root ls-files --recurse-submodules)) {
    if([IO.Path]::GetFileName($file) -notmatch '^(LICENSE|COPYING|NOTICE)([._-]|$)'){continue}
    $destination=Join-Path "$stage/licenses" $file
    New-Item -ItemType Directory -Force (Split-Path $destination) | Out-Null
    Copy-Item -LiteralPath (Join-Path $root $file) -Destination $destination
}
New-Item -ItemType Directory -Force "$stage/licenses/SDL3" | Out-Null
Copy-Item -LiteralPath "$build/_deps/sdl3-src/LICENSE.txt" -Destination "$stage/licenses/SDL3"
Copy-Item -LiteralPath "$root/LICENSE","$root/VERSION" -Destination $stage
# Snapshot current working-tree source, including local editor/native changes.
$files = @(& git -C $root ls-files --recurse-submodules)
$files += @(& git -C $root ls-files --others --exclude-standard -- src editor tests scripts mods)
$files += @('Logo2.png','Logo3.png')
foreach($file in ($files | Sort-Object -Unique)) {
    if($file -match '(^|/)(build[^/]*|dist|report[^/]*|\.git)(/|$)' -or
       $file -match '\.(sfc|smc|srm|sav|sned|dse|wad|spc|wav|mid|mus|mp4|exe|dll|pdb|ico\.tmp)$' -or
       $file -match '(^|/)(rom\.cfg|disc\.cfg|config\.ini|keybinds\.ini|state\.toml|state\.toml\.tmp)$'){continue}
    $from=Join-Path $root $file
    if(!(Test-Path -LiteralPath $from -PathType Leaf)){continue}
    $to=Join-Path "$stage/source" $file
    New-Item -ItemType Directory -Force (Split-Path $to) | Out-Null
    Copy-Item -LiteralPath $from -Destination $to
}
@'
DoomSNESRecomp + DoomSNESed + DoomSNESconv - Windows x64 test bundle

Extract the whole ZIP. Run DoomSNESRecomp.exe and select your own compatible
Doom SNES ROM. Launch the editor/converter from the launcher or their EXEs.
No ROM, PWAD, saved projects, or machine-specific settings are included.
Windows x64 and .NET Framework 4.x are required for the editor/converter.

Read DOOMSNES-TOOLS.md for version 0.19 tools and size/quality presets for graphics, MIDI/MUS
timing, native tom/timpani mapping, WAV replacement and graphics editing.
The Copyright tab previews the opening red text using the ROM's native font.
DoomSNESconv opens compatible modified retail USA ROMs (2 MiB / 4 MiB), plus
the supported source-linked RL5934 layout. RL5934 exports are for an emulator
or hardware; that relocated engine cannot run in DoomSNESRecomp.
Its icon and header logo are embedded. Play in DoomSNESRecomp handles
modified bases automatically; each .dse requires the exact base used to build it.
Converted music uses native instrument approximations. Physical SNES
validation is pending. Emulators can optionally play exported SFC files.

source/ contains the current working-tree source including local changes,
not just the committed revision. See source/README.md for the native build
and source/editor/TOOLS-0.19.md for tool usage. Build the editor/converter:
powershell -ExecutionPolicy Bypass -File source/editor/build_editor.ps1 -Platform x64
Native: configure CMake Release with -DDOOM_SNESED_TEST=ON for tool support.
Submodule source is included; CMake may download its declared dependencies.
Keep assets/, mods/ and editor-data/ beside the executables.
'@ | Set-Content -LiteralPath "$stage/START HERE.txt" -Encoding UTF8
$toolsSource=[IO.Path]::GetFullPath((Join-Path $root '../DoomSNESTools/editor'))
foreach($item in Get-ChildItem -LiteralPath $toolsSource -File -Recurse){
    $relative=$item.FullName.Substring($toolsSource.Length+1)
    if($relative -match '^build[\\/]' -or $item.Extension -in @('.exe','.dll','.pdb','.log')){continue}
    $target=Join-Path "$stage/source/editor" $relative
    New-Item -ItemType Directory -Force (Split-Path $target) | Out-Null
    Copy-Item -LiteralPath $item.FullName -Destination $target -Force
}
$revision=& git -C $root rev-parse HEAD
"game=$revision`nsource=working-tree snapshot including local modifications`nplatform=Windows-x64`ntools=0.19.0.0" | Set-Content -LiteralPath "$stage/BUILD-INFO.txt" -Encoding UTF8
$forbidden=Get-ChildItem -LiteralPath $stage -File -Recurse | Where-Object {
    $_.Extension -in @('.sfc','.smc','.srm','.sav','.sned','.dse','.wad','.spc','.wav','.mid','.mus') -or $_.Name -in @('rom.cfg','disc.cfg','config.ini','keybinds.ini','state.toml')
}
if($forbidden){throw 'Package contains ROMs, saved editor content or machine-specific state.'}
$manifest=Get-ChildItem -LiteralPath $stage -File -Recurse | Sort-Object FullName | ForEach-Object {
    $itemHash=Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256
    $itemHash.Hash.ToLowerInvariant()+'  '+$_.FullName.Substring($stage.Length+1).Replace('\','/')
}
$manifest | Set-Content -LiteralPath "$stage/SHA256SUMS.txt" -Encoding ascii
$zip="$stage.zip"
Compress-Archive -LiteralPath $stage -DestinationPath $zip -CompressionLevel Optimal
$hash=Get-FileHash -LiteralPath $zip -Algorithm SHA256
($hash.Hash.ToLowerInvariant()+'  '+[IO.Path]::GetFileName($zip)) | Set-Content -LiteralPath "$stage.sha256" -Encoding ascii
Write-Output $zip
Write-Output $hash.Hash




