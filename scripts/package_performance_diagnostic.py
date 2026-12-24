"""Package a standalone Windows diagnostic from a previously audited asset set."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import zipfile


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--binary', type=Path, required=True)
    parser.add_argument('--base', type=Path, required=True)
    parser.add_argument('--name', required=True)
    parser.add_argument('--version', required=True)
    parser.add_argument('--build-info', type=Path)
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[1]
    if Path(args.name).name != args.name or not args.name.startswith('DoomSNESRecomp-'):
        parser.error('name must be a DoomSNESRecomp package basename')
    stage = repo / 'dist' / args.name
    archive = stage.with_suffix('.zip')
    if stage.exists() or archive.exists():
        parser.error('destination already exists; retain previous packages')
    # Audit the input before creating the package. Never copy a development
    # build tree, imported samples/sprites, user configuration or saves.
    files = [p for p in args.base.rglob('*') if p.is_file()]
    for p in files:
        rel = p.relative_to(args.base)
        if p.suffix.lower() in {'.sfc', '.smc', '.wad', '.lmp', '.sav', '.srm', '.log'}:
            raise ValueError(f'private or runtime file in asset template: {rel}')
        if p.suffix.lower() == '.exe' and p.name != 'DoomSNESRecomp.exe':
            raise ValueError(f'unexpected executable: {rel}')
        if p.name == 'rom.cfg' and p.read_bytes().strip():
            raise ValueError('asset template has a selected ROM path')
        if 'xband' in str(rel).lower():
            raise ValueError(f'excluded reference: {rel}')
    binary = args.binary.read_bytes()
    if args.version.encode() not in binary and args.version.encode('utf-16le') not in binary:
        raise ValueError('executable does not contain the requested build version')
    pe = struct.unpack_from('<I', binary, 0x3c)[0]
    assert binary[pe:pe+4] == b'PE\0\0'
    assert struct.unpack_from('<H', binary, pe+4)[0] == 0x8664
    assert struct.unpack_from('<H', binary, pe+24+68)[0] == 2  # GUI, no console
    shutil.copytree(args.base, stage, ignore=lambda directory, names:
                    {'TITLE.MOD', 'title.wav', 'launcher.wav'} if Path(directory).name == 'launcher_assets' else set())
    (stage / 'launcher_assets').mkdir(exist_ok=True)
    for music_file in ('dread.xm', 'MUSIC.txt', 'PLAYER-LICENSE.txt'):
        shutil.copy2(repo / 'launcher_assets' / music_file, stage / 'launcher_assets' / music_file)
    (stage / 'DoomSNESRecomp.exe').write_bytes(binary)
    (stage / 'VERSION').write_text(args.version + '\n')
    (stage / 'SOURCE_REVISIONS').write_text(
        f'Local performance diagnostic: {args.version}\n'
        + ''.join(f'{subprocess.check_output(["git", "-C", str(repo/p), "rev-parse", "HEAD"], text=True).strip()}  {p}\n'
                  for p in ['.', 'snesrecomp', 'recomp-ui']) +
        'Source hashes (local changes included):\n' + ''.join(
            f'{hashlib.sha256((repo/p).read_bytes()).hexdigest()}  {p}\n'
            for p in [
                'snesrecomp/runner/src/desktop/host_main.c',
                'snesrecomp/runner/src/desktop/host_main.h',
                'snesrecomp/runner/src/desktop/opengl.c',
                'snesrecomp/runner/src/desktop/opengl.h',
                'snesrecomp/runner/src/desktop/host_clock.c',
                'snesrecomp/runner/src/desktop/host_clock.h',
                'snesrecomp/runner/src/desktop/host_fps.h',
                'snesrecomp/runner/src/snes_osd.c',
                'snesrecomp/runner/src/snes_osd.h',
                'snesrecomp/runner/src/snes/superfx.c',
                'src/doom_diagnostic.c', 'src/doom_diagnostic.h',
                'src/main.c', 'src/doom_renderer.c', 'src/doom_renderer.h',
                'src/doom_resolution.h', 'src/doom_single_view.inc',
                'CMakeLists.txt']))
    if args.build_info:
        info=json.loads(args.build_info.read_text())
        (stage/'BUILD_INFO.json').write_text(json.dumps(info,indent=2)+'\n')
    (stage / 'START HERE.txt').write_text(
        f'DoomSNESRecomp performance diagnostic\n{args.version}\n\n'
        '1. Extract the whole ZIP into a new folder.\n'
        '2. Run DoomSNESRecomp.exe and select your own Doom (USA).sfc.\n'
        '3. Play for at least two minutes. Try moving, turning and firing in\n'
        '   both small and large rooms with the controls you normally use.\n'
        '4. Close normally. The report folder opens automatically. Send the\n'
        '   newly generated report ZIP back, and say which controls you used\n'
        '   and whether movement, turning or firing felt delayed.\n\n'
        'Default test settings: widescreen 16:9, 2x resolution, requested\n'
        '120 FPS, modern controls and vertical look. Enhanced picture pacing\n'
        'adapts to available CPU time; native simulation keeps its normal rate.\n'
        'Repeat with your usual settings if they differ and send both reports.\n\n'
        'Reports contain hardware/driver details, settings, performance logs\n'
        'and input timing. Scene IDs and in-game camera coordinates help locate\n'
        'slow areas. Reports do not record raw key/button/mouse-motion values or\n'
        'include ROMs, WADs or saves. Nothing is uploaded automatically.\n'
        'Reports are under %LOCALAPPDATA%\\DoomSNESRecomp\\Diagnostics.\n')
    packaged = sorted(p for p in stage.rglob('*') if p.is_file())
    for p in packaged:
        data = p.read_bytes().lower()
        if b'xband' in data or 'xband'.encode('utf-16le') in data:
            raise ValueError(f'excluded reference in packaged file: {p.name}')
    with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED) as z:
        for p in packaged:
            z.write(p, p.relative_to(stage.parent).as_posix())
    with zipfile.ZipFile(archive) as z:
        assert z.testzip() is None
    print(json.dumps({'archive': str(archive), 'files': len(packaged),
                      'bytes': archive.stat().st_size,
                      'sha256': hashlib.sha256(archive.read_bytes()).hexdigest(),
                      'exe_sha256': hashlib.sha256(binary).hexdigest()}, indent=2))


if __name__ == '__main__':
    main()
