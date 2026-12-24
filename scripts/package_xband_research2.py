from pathlib import Path
import argparse, hashlib, json, shutil, struct, zipfile
p=argparse.ArgumentParser();p.add_argument('--refresh',action='store_true');args=p.parse_args()
root=Path(__file__).resolve().parent.parent
name='DoomSNESRecomp-XBAND-Research2-Windows-x64'
stage=root/'dist'/name;stage.mkdir(exist_ok=args.refresh)
with zipfile.ZipFile(root/'dist/DoomSNESRecomp-v0.04-Windows-x64.zip') as z:
    for info in z.infolist():
        parts=Path(info.filename).parts[1:]
        assert '..' not in parts
        if not parts or info.is_dir():continue
        dest=stage.joinpath(*parts);dest.parent.mkdir(parents=True,exist_ok=True);dest.write_bytes(z.read(info))
shutil.copy2(root/'build-xband-experiment/DoomSNESRecomp.exe',stage/'DoomSNESRecomp.exe')
image=(stage/'DoomSNESRecomp.exe').read_bytes();assert len(image)>1000000
pe=struct.unpack_from('<I',image,0x3c)[0]
assert struct.unpack_from('<H',image,pe+4)[0]==0x8664
assert struct.unpack_from('<H',image,pe+24+68)[0]==2
assert b'0.04-xband-research2' in image
(stage/'VERSION').write_text('0.04-xband-research2\n')
instructions='''DoomSNESRecomp XBAND Research2 - Windows x64

LOBBY AND BOT-DEVELOPMENT TEST. MULTIPLAYER DOOM GAMEPLAY IS NOT READY.

Extract EVERYTHING into a NEW writable folder. Run DoomSNESRecomp.exe.
Select your own Doom (USA).sfc for normal single-player. No ROM is included.
Open XBAND for Online, LAN and Offline bot sections.

ONE-PC TEST: double-click Start two local windows.cmd, or choose XBAND > LAN >
Open two local lobby windows. This opens isolated host/guest profiles, creates
a loopback LAN lobby and joins them. No Discord login or port forwarding.
Close BOTH test windows before opening another pair.
The profiles are in local-test-research2/host and /guest beside this program.
Their settings, reports and saves are separate. Existing profile settings stay.

TWO-PC TEST: use the LAN browser on both PCs with this same Research2 package.
Research1 and Research2 have different build pins and should not be mixed.

START: the lobby now shows why a match is unavailable and stays open. This
fixes Research1 closing its launcher before refusing the unfinished engine.
Lobby quit also now cleans up its seat/registration.

BOT: XBAND > Offline bot > Run navigation preview. Test wall routing, low
health, no ammo and hidden opponent. This is a bot-planner preview, not a
spawned opponent in Doom. The sound-effects checkbox is still a planned option.

For local-test problems send BOTH profiles' xband-local-test.log and
last_run_report.json files, and describe the action that failed. For ordinary
LAN send each PC's last_run_report.json. Close normally to finish reports.
No account login is needed for LAN or this local test.
See XBAND_RESEARCH2.md for investigation details, limits and remaining work.
'''
(stage/'START HERE.txt').write_text(instructions);(stage/'README.txt').write_text(instructions)
(stage/'Start two local windows.cmd').write_bytes(b'@echo off\r\n"%~dp0DoomSNESRecomp.exe" --xband-two-windows\r\n')
for doc in ('XBAND_EXPERIMENT.md','XBAND_RESEARCH2.md'):shutil.copy2(root/'tests'/doc,stage/doc)
sources=['src/main.c','src/doom_xband_protocol.c','src/doom_xband_protocol.h','src/doom_xband_bot.c','src/doom_xband_bot.h','src/doom_xband_local.cpp','src/doom_xband_local.h','src/doom_xband_launcher.inc','tests/test_doom_xband_protocol.c','tests/test_doom_xband_bot.c']
for file in sources:
    dest=stage/'experiment-source'/file;dest.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(root/file,dest)
manifest={f:hashlib.sha256((root/f).read_bytes()).hexdigest() for f in sources+['CMakeLists.txt','recomp-ui/src/common/backends/imgui/launcher_imgui.cpp','recomp-ui/src/common/launcher_platform_sdl3.c','recomp-ui/src/netplay/recomp_netplay_host.c']}
(stage/'EXPERIMENT_SOURCE_SHA256.json').write_text(json.dumps(manifest,indent=2))
archive=stage.parent/(name+'.zip')
with zipfile.ZipFile(archive,'w',zipfile.ZIP_DEFLATED) as z:
    for file in sorted(stage.rglob('*')):
        if not file.is_file():continue
        assert file.suffix.lower() not in ('.sfc','.smc','.wad','.sav','.srm','.bin')
        assert file.name not in ('config.ini','state.toml','rom.cfg','xband-experiment.ini','last_run_report.json')
        assert 'local-test-research2' not in file.parts
        z.write(file,file.relative_to(stage.parent))
with zipfile.ZipFile(archive) as z:assert z.testzip() is None
result=dict(archive=str(archive),bytes=archive.stat().st_size,sha256=hashlib.sha256(archive.read_bytes()).hexdigest(),exe_sha256=hashlib.sha256(image).hexdigest(),playable_multiplayer=False)
(root/'build-evidence/xband-research2-20261023/package.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2))
