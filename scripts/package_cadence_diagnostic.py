"""Package friend diagnostics without ROMs, WADs, saves or personal settings."""
import hashlib
import json
import pathlib
import shutil
import struct
import zipfile

root=pathlib.Path(__file__).resolve().parent.parent
evidence=root/'build-evidence/cadence-diagnostic-20261023'
evidence.mkdir(exist_ok=True)
results=[]
for platform in ('Windows-x64','Linux-x64'):
    name=f'DoomSNESRecomp-v0.04-Performance-Report-20261023-{platform}'
    stage=root/'dist'/name
    stage.mkdir(exist_ok=False)
    source=(root/'dist/DoomSNESRecomp-v0.04-Windows-x64.zip' if platform.startswith('Windows') else
        root/'build-evidence/release-v004/github-artifacts/Linux-x64/DoomSNESRecomp-v0.04-Linux-x64.zip')
    with zipfile.ZipFile(source) as z:
        for info in z.infolist():
            parts=pathlib.PurePosixPath(info.filename).parts[1:]
            assert '..' not in parts
            if not parts or info.is_dir(): continue
            target=stage.joinpath(*parts)
            target.parent.mkdir(parents=True,exist_ok=True)
            target.write_bytes(z.read(info))
    if platform.startswith('Windows'):
        shutil.copy2(root/'build-diagnostic-special/DoomSNESRecomp.exe',stage/'DoomSNESRecomp.exe')
        binary=(stage/'DoomSNESRecomp.exe').read_bytes()
        pe=struct.unpack_from('<I',binary,0x3c)[0]
        assert struct.unpack_from('<H',binary,pe+4)[0]==0x8664
        assert struct.unpack_from('<H',binary,pe+24+68)[0]==2
        launch='Run DoomSNESRecomp.exe. No PowerShell or commands are needed.'
        details='Includes cadence.csv: sampled world-picture changes, simulation fields, worker progress and composition gaps.'
        location=r'%LOCALAPPDATA%\DoomSNESRecomp\Diagnostics'
    else:
        shutil.copy2(root/'scripts/linux_diagnostic.sh',stage/'Start diagnostic.sh')
        launch='Run "Start diagnostic.sh" using Run as Program in your file manager.\nAlternatively open a terminal here and run: bash "Start diagnostic.sh"\nAlways use that launcher to collect a report.'
        details='Uses the existing v0.04 Linux x64 binary with automatic host timing and renderer logs.\nThe additional Windows sampled-picture timeline is unavailable in this Linux package.\nThis package has been audited but has not been run on Linux on this PC.'
        location='reports/ beside the executable'
    # Known clean test defaults; no path or state from the development install.
    template=root/'dist/DoomSNESRecomp-Performance-Test-20261022-Windows-x64'
    for path in ('config.ini','mods/preloaded/state.toml'):
        shutil.copy2(template/path,stage/path)
    (stage/'START HERE.txt').write_text(f'''DoomSNESRecomp v0.04 - performance diagnostic - {platform}

Extract ALL files into a NEW writable folder. Keep your existing installation.
{launch}
Select your own Doom (USA).sfc ROM. No ROM or WAD is included.

TEST 1: Set the same mods/settings that felt slow in v0.04. Play for two minutes
in an affected area: walk, turn slowly, then stand still and turn again.
If the picture freezes but sound/controls continue, note roughly when it
happened and whether opening the launcher with Ctrl+L recovers it.
Close normally (do not End Task). The report folder will open automatically.

TEST 2: Repeat the same area with the expensive enhancements disabled, keeping
the same renderer and FPS cap. Close normally to create a separate report.
Tell us which report used which settings and what the FPS counter showed.
Also mention AC/battery power and Windows/Linux power mode. A short video
showing the FPS counter and the problem is helpful if convenient.

For faster repeat testing: after reaching gameplay, Shift+F1 saves slot 1.
On later runs F1 loads it. This does not add automatic credits skipping.

Defaults: 4:3, native resolution, 120 FPS interpolation, modern controls,
vertical look, infighting and crosshair. Rotations need your own full Doom WAD.
The performance optimizations and geometry fixes from v0.04 are retained.
This is a diagnostic package, not a confirmed fix for this laptop.

{details}
Reports: {location}
Reports contain timings, hardware/driver information, options and game logs.
No ROMs, WADs or saves are collected. Send the report ZIP(s) back.
On Linux, if ZIP tools are unavailable, send the generated .tar.gz instead.
''')
    (stage/'DIAGNOSTIC_SOURCE.txt').write_text('Base runtime source revisions are in SOURCE_REVISIONS.\nWindows diagnostics additionally use local changes to src/doom_diagnostic.c/.h,\nsrc/doom_presentation.c and CMakeLists.txt (see diagnostic evidence in repository).\nLinux uses the base runtime unchanged plus scripts/linux_diagnostic.sh.\n')
    out=stage.parent/(stage.name+'.zip')
    with zipfile.ZipFile(out,'w',zipfile.ZIP_DEFLATED) as z:
        for p in sorted(stage.rglob('*')):
            if not p.is_file(): continue
            assert p.suffix.lower() not in ('.sfc','.smc','.wad','.sav','.srm')
            assert not p.name.startswith(('DoomSNESconv','DoomSNESed','DoomSNESAudio'))
            info=zipfile.ZipInfo(p.relative_to(stage.parent).as_posix())
            info.create_system=3
            info.external_attr=(0o100755 if p.name in ('DoomSNESRecomp','Start diagnostic.sh') else 0o100644)<<16
            z.writestr(info,p.read_bytes(),compress_type=zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(out) as z: assert z.testzip() is None
    results.append(dict(platform=platform,archive=str(out),sha256=hashlib.sha256(out.read_bytes()).hexdigest(),bytes=out.stat().st_size))
(evidence/'packages.json').write_text(json.dumps(results,indent=2))
print(json.dumps(results,indent=2))
