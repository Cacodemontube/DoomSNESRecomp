"""Stage the isolated Windows research prototype; no original ROM/patch binaries."""
from pathlib import Path
import argparse, hashlib, json, shutil, struct, zipfile
p=argparse.ArgumentParser();p.add_argument('--refresh',action='store_true');args=p.parse_args()
root=Path(__file__).resolve().parent.parent
name='DoomSNESRecomp-XBAND-Research1-Windows-x64'
stage=root/'dist'/name
stage.mkdir(exist_ok=args.refresh)
base=root/'dist/DoomSNESRecomp-v0.04-Windows-x64.zip'
with zipfile.ZipFile(base) as z:
    for info in z.infolist():
        parts=Path(info.filename).parts[1:]
        assert '..' not in parts
        if not parts or info.is_dir():continue
        target=stage.joinpath(*parts);target.parent.mkdir(parents=True,exist_ok=True)
        target.write_bytes(z.read(info))
shutil.copy2(root/'build-xband-experiment/DoomSNESRecomp.exe',stage/'DoomSNESRecomp.exe')
image=(stage/'DoomSNESRecomp.exe').read_bytes()
assert len(image)>1000000
pe=struct.unpack_from('<I',image,0x3c)[0]
assert struct.unpack_from('<H',image,pe+4)[0]==0x8664
assert struct.unpack_from('<H',image,pe+24+68)[0]==2
(stage/'VERSION').write_text('0.04-xband-research1\n')
(stage/'START HERE.txt').write_text('''DoomSNESRecomp - XBAND research experiment 1 - Windows x64

THIS IS NOT PLAYABLE XBAND MULTIPLAYER YET.
Online/LAN setup, original packet handling and an input-only bot test are
available. Match launch is blocked until the game engine conversion is ready.
The sound-effects checkbox saves a planned preference; it has no effect yet.

Extract everything into a separate writable folder and run DoomSNESRecomp.exe.
Click XBAND in the launcher for Online, LAN and Offline bot tabs.
The normal single-player Play button remains available with your own verified
Doom (USA).sfc ROM. No ROM, WAD, original XBAND OS ROM or archived patch binary
is included. Your existing development build is unchanged.

Online: opens the existing lobby setup. A compatible reachable relay server
is needed for eventual internet play without player port forwarding; one has
not been deployed or tested by this experiment. No working internet match is
claimed. LAN: opens the local lobby setup for the same network.
Offline bot: validates 10,000 deterministic bot input packets. It does not
spawn a bot in Doom or provide a match.

See XBAND_EXPERIMENT.md for source findings, implemented pieces, verification
and remaining engine work. Do not send this as a playable multiplayer release.
''')
shutil.copy2(root/'tests/XBAND_EXPERIMENT.md',stage/'XBAND_EXPERIMENT.md')
(stage/'README.txt').write_text((stage/'START HERE.txt').read_text())
for filename in ('src/doom_xband_protocol.c','src/doom_xband_protocol.h','src/doom_xband_launcher.inc','tests/test_doom_xband_protocol.c'):
    dest=stage/'experiment-source'/filename;dest.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(root/filename,dest)
source_manifest={}
for path in ('CMakeLists.txt','src/main.c','src/doom_xband_protocol.c','src/doom_xband_protocol.h','src/doom_xband_launcher.inc','recomp-ui/src/common/backends/imgui/launcher_imgui.cpp'):
    source_manifest[path]=hashlib.sha256((root/path).read_bytes()).hexdigest()
(stage/'EXPERIMENT_SOURCE_SHA256.json').write_text(json.dumps(source_manifest,indent=2))
archive=stage.parent/(name+'.zip')
with zipfile.ZipFile(archive,'w',zipfile.ZIP_DEFLATED) as z:
    for p in sorted(stage.rglob('*')):
        if not p.is_file():continue
        assert p.suffix.lower() not in ('.sfc','.smc','.wad','.sav','.srm','.bin')
        assert p.name not in ('config.ini','state.toml','rom.cfg','xband-experiment.ini')
        z.write(p,p.relative_to(stage.parent))
with zipfile.ZipFile(archive) as z:assert z.testzip() is None
result=dict(archive=str(archive),bytes=archive.stat().st_size,sha256=hashlib.sha256(archive.read_bytes()).hexdigest(),exe_sha256=hashlib.sha256(image).hexdigest(),playable_multiplayer=False)
(root/'build-evidence/xband-experiment-20261023/package.json').write_text(json.dumps(result,indent=2))
print(json.dumps(result,indent=2))
