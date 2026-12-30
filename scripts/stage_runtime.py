"""Stage portable runtime files only; dependencies are bundled separately."""
import argparse
import hashlib
import pathlib
import shutil
import struct
import subprocess
import sys
import zipfile

p=argparse.ArgumentParser()
p.add_argument('--build', default='build-release')
p.add_argument('--platform', required=True)
p.add_argument('--zip', action='store_true')
p.add_argument('--output-dir', default='dist')
p.add_argument('--update-demo', choices=['START','FINISH'], help='Only for the offline update simulation')
p.add_argument('--payload', type=pathlib.Path, help='Pinned v0.05 ZIP for the simulation starter')
a=p.parse_args()
root=pathlib.Path(__file__).resolve().parent.parent
build=root/a.build
cache=build/'CMakeCache.txt'
config={key.split(':')[0]:value for line in (cache.read_text().splitlines() if cache.is_file() else [])
        if ':' in line and '=' in line and not line.startswith(('#','//'))
        for key,value in [line.split('=',1)]}
if (a.update_demo or '') != config.get('DOOM_UPDATE_DEMO',''):
    raise RuntimeError('Refusing to mix demo and public builds')
if a.update_demo and a.platform!='Windows-x64':
    raise RuntimeError('This local demo only supports Windows x64')
version=(root/'VERSION').read_text().strip()
if a.update_demo:version='0.04' if a.update_demo=='START' else '0.05'
name=f'DoomSNESRecomp-v{version}-{a.platform}'
if a.update_demo=='START':name=f'DoomSNESRecomp-UpdateDemo-{a.platform}'
stage=root/a.output_dir/name
if not a.zip:
    stage.mkdir(parents=True,exist_ok=False)
    exe='DoomSNESRecomp.exe' if a.platform.startswith('Windows') else 'DoomSNESRecomp'
    shutil.copy2(build/exe,stage/exe)
    # The rotations cache is created from the player's own IWAD.
    shutil.copytree(build/'assets',stage/'assets',ignore=shutil.ignore_patterns('pc-rotations'))
    # Never stage a player's state or installed mods from a development build.
    packages=pathlib.Path('mods/preloaded/packages')
    for src in (build/packages).glob('doom.*/*/manifest.toml'):
        dest=stage/src.relative_to(build)
        dest.parent.mkdir(parents=True,exist_ok=True)
        shutil.copy2(src,dest)
    if not (stage/packages).is_dir():raise RuntimeError('Bundled mod manifests missing')
    (stage/'launcher_assets').mkdir()
    launcher=['dread.xm','MUSIC.txt','PLAYER-LICENSE.txt','CLICK.wav','SELECT.wav','RETURN.wav','GOOD.wav','WRONG.wav']
    if config.get('DOOM_XBAND_EXPERIMENT')=='ON':launcher+=['CHATRECEIVE.wav','CHATSEND.wav']
    for filename in launcher:
        shutil.copy2(build/'launcher_assets'/filename,stage/'launcher_assets'/filename)
    (stage/'VERSION').write_text(version+'\n',encoding='ascii')
    for filename in ('CHANGELOG.md','LICENSE','LICENSE.txt','LICENSE.md'):
        if (root/filename).is_file():shutil.copy2(root/filename,stage/filename)
    tracked=subprocess.check_output(['git','ls-files','--recurse-submodules'],cwd=root,text=True)
    for filename in tracked.splitlines():
        path=pathlib.Path(filename)
        if path.name.upper().startswith(('LICENSE','COPYING','NOTICE')):
            dest=stage/'licenses'/path;dest.parent.mkdir(parents=True,exist_ok=True)
            shutil.copy2(root/path,dest)
    if a.platform.startswith('Windows') and config.get('DOOM_RELEASE_UPDATES')=='ON':
        jsmn=(root/'src/third_party/jsmn.h').read_text().split('*/',1)[0].strip('/* \n')
        (stage/'licenses/jsmn.txt').write_text(jsmn+'\n')
        if not a.update_demo and a.platform=='Windows-x64' and (build/'licenses/curl').exists():
            shutil.copytree(build/'licenses/curl',stage/'licenses/curl')
        elif (build/'licenses/zlib.txt').is_file():
            shutil.copy2(build/'licenses/zlib.txt',stage/'licenses/zlib.txt')
    if config.get('SNESRECOMP_NET_ICE')=='ON':
        juice=root/'snesrecomp/lib/recomp-net/third_party/libjuice/LICENSE'
        if juice.is_file():shutil.copy2(juice,stage/'licenses/libjuice.txt')
    sdl=build/'_deps/sdl3-src/LICENSE.txt'
    if not sdl.is_file() and config.get('SDL3_DIR'):
        sdl=pathlib.Path(config['SDL3_DIR']).parent/'sdl3-src/LICENSE.txt'
    if not sdl.is_file():
        for line in cache.read_text().splitlines() if cache.is_file() else []:
            if line.startswith(('SDL3_SOURCE_DIR:','FETCHCONTENT_SOURCE_DIR_SDL3:','SNESRECOMP_SDL3_SOURCE_DIR:')):
                candidate=pathlib.Path(line.split('=',1)[1])/'LICENSE.txt'
                if candidate.is_file():sdl=candidate;break
    if not sdl.is_file():raise RuntimeError('SDL3 license missing')
    (stage/'licenses/SDL3').mkdir(parents=True,exist_ok=True)
    shutil.copy2(sdl,stage/'licenses/SDL3/LICENSE.txt')
    revisions=[]
    for label,directory in [('game',root),('snesrecomp',root/'snesrecomp'),('recomp-ui',root/'recomp-ui')]:
        rev=subprocess.check_output(['git','rev-parse','HEAD'],cwd=directory,text=True).strip()
        revisions.append(f'{label}={rev}')
    (stage/'SOURCE_REVISIONS').write_text('\n'.join(revisions)+'\n')
    (stage/'README.txt').write_text(
        f'DoomSNESRecomp v{version} - {a.platform}\n\n'
        f'Extract the complete archive and run {exe}. On macOS or Linux run\n'
        './DoomSNESRecomp from a terminal in this folder. Keep assets/ and mods/\n'
        'beside the executable. Select your own verified Doom (USA).sfc ROM.\n'
        'No ROM is included. Enhancements are optional and off by default.\n'
        'See CHANGELOG.md for changes and remaining limitations.\n')
    if a.update_demo=='START':
        if not a.payload or a.payload.name!='DoomSNESRecomp-v0.05-Windows-x64.zip' or \
           hashlib.sha256(a.payload.read_bytes()).hexdigest()!=config['DOOM_UPDATE_DEMO_SHA256']:
            raise RuntimeError('Missing or incorrect simulation ZIP')
        (stage/'UpdateDemo').mkdir()
        shutil.copy2(a.payload,stage/'UpdateDemo'/a.payload.name)
    if a.update_demo:
        (stage/'README.txt').write_text(
            'DoomSNESRecomp | Local update demo | Windows x64\n\n'
            '1. Use Extract All on the outer ZIP. Leave the ZIP in UpdateDemo alone.\n'
            '2. Run DoomSNESRecomp.exe from the extracted folder.\n'
            '3. Choose Update and restart. Wait for the simulation complete message.\n'
            '4. Click OK. To repeat, extract the original ZIP to a fresh folder.\n\n'
            'The test goes from simulated v0.04 to v0.05. Neither build checks GitHub.\n'
            'Only the extracted copy changes. Update Backups holds the old files.\n'
            'Choose Later to postpone the test. No account or ROM is needed to update.\n'
            'To play the game, supply your own verified Doom (USA).sfc.\n'
            'This is a local demonstration, not a public release.\n')
else:
    if a.platform.startswith('Windows') and not a.update_demo and config.get('DOOM_RELEASE_UPDATES')=='ON':
        # Generate this last, after runtime bundling and any release edits.
        subprocess.run([sys.executable, root/'scripts/windows_update_inventory.py', stage], check=True)
    files=list(stage.rglob('*'))
    forbidden={'.sfc','.smc','.srm','.sav','.mp4','.fig'}
    personal={'config.ini','rom.cfg','keybinds.ini','input.ini','state.toml'}
    for path in files:
        if path.is_file() and (path.suffix.lower() in forbidden or path.name in personal):
            raise RuntimeError(f'Forbidden runtime file: {path}')
        if path.name=='gen' or path.name=='funcs.h':raise RuntimeError('Generated source in package')
        if path.is_file() and (path.name.startswith(('DoomSNESconv','DoomSNESed')) or path.name=='DoomSNESAudio.dll'):
            raise RuntimeError(f'Unexpected runtime file: {path}')
    if a.platform.startswith('Windows'):
        image=(stage/'DoomSNESRecomp.exe').read_bytes()
        pe=struct.unpack_from('<I',image,0x3c)[0]
        expected=0x8664 if a.platform=='Windows-x64' else 0x14c
        if struct.unpack_from('<H',image,pe+4)[0]!=expected:
            raise RuntimeError('Executable architecture does not match package')
        if struct.unpack_from('<H',image,pe+24+68)[0]!=2:
            raise RuntimeError('Public Windows executable must use the GUI subsystem')
    with zipfile.ZipFile(stage.parent/f'{name}.zip',
                         'x',zipfile.ZIP_DEFLATED) as archive:
        for path in sorted(files):
            if path.is_file():archive.write(path,path.relative_to(stage.parent))
    print(stage.parent/f'{name}.zip')
