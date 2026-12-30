"""Offline release policy and archive regression tests. No ROM or network."""
import hashlib
import io
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import warnings
import zipfile


verify = Path(sys.argv[1]).resolve()
is64 = sys.argv[2] == '8'
platform = 'Windows-x64' if is64 else 'Windows-x86'
count = 0


def image(correct=True):
    """Just enough synthetic header bytes for validation, never executed."""
    data = bytearray(2048)
    data[:2] = b'MZ'
    struct.pack_into('<I', data, 60, 128)
    struct.pack_into('<IH', data, 128, 0x4550, 0x8664 if is64 == correct else 0x14c)
    struct.pack_into('<H', data, 152, 0x20b if is64 else 0x10b)
    struct.pack_into('<H', data, 220, 2)
    return bytes(data)


def archive(root, version, extra=(), compression=zipfile.ZIP_DEFLATED,
            exe=image(), skip='', symlink=False, logo=b'unit-test-logo', marker=None,
            inventory=None):
    raw = io.BytesIO()
    entries = [
        ('DoomSNESRecomp.exe', exe),
        ('assets/img/logo1.png', logo),
        ('launcher_assets/dread.xm', b'Extended Module: ' + bytes(100)),
        ('launcher_assets/GOOD.wav', bytes(220)),
        ('mods/preloaded/packages/doom.faces/1.0.0/manifest.toml', b'fixture'),
        ('VERSION', (marker or version).encode() + b'\r\n'),
    ]
    if inventory is not None:
        info = {'release': root, 'files': [
            {'path': name, 'sha256': hashlib.sha256(blob).hexdigest()} for name, blob in entries]}
        inventory(info)
        entries.append(('BUILD_INFO.json', json.dumps(info).encode('ascii')))
    with zipfile.ZipFile(raw, 'w', compression) as z, warnings.catch_warnings():
        warnings.simplefilter('ignore', UserWarning)
        for name, blob in entries + list(extra):
            if name != skip:
                z.writestr(root + '/' + name, blob)
        if symlink:
            link = zipfile.ZipInfo(root + '/assets/img/link.png')
            link.create_system = 3
            link.external_attr = 0o120777 << 16
            z.writestr(link, 'elsewhere')
    return raw.getvalue()


def case(label, expected='reject', version='0.05', installed='0.04', metadata=None, asset=None,
         root=None, corrupt=False, duplicate=False, truncate=False, **kwargs):
    global count
    stem = f'DoomSNESRecomp-v{version}-{platform}'
    raw = archive(root or stem, version, **kwargs)
    if truncate:
        raw = raw[:-1]
    item = {'name': stem + '.zip', 'size': len(raw), 'state': 'uploaded',
            'browser_download_url': 'https://github.com/Cacodemontube/DoomSNESRecomp/releases/'
                                    f'download/v{version}/{stem}.zip',
            'digest': 'sha256:' + hashlib.sha256(raw).hexdigest()}
    item.update(asset or {})
    info = {'tag_name': 'v' + version, 'draft': False, 'prerelease': False,
            'assets': [item, item] if duplicate else [item]}
    info.update(metadata or {})
    feed.write_text(json.dumps(info))
    data.write_bytes(raw if not corrupt else b'x' + raw[1:])
    result = subprocess.run([verify, feed, installed, data], capture_output=True, text=True, timeout=10)
    if expected == 'reject':
        assert result.returncode == 3, (label, result)
    else:
        assert result.returncode == 0 and result.stdout.strip() == expected, (label, result)
    count += 1


with tempfile.TemporaryDirectory() as temp:
    installed = Path(temp)/'DoomSNESRecomp'
    installed.mkdir()
    (installed/'VERSION').write_text('1.0\n')
    (installed/'xband.ini').write_text('test\n')
    (installed/'releases'/f'DoomSNESRecomp-v1.1-{platform}').mkdir(parents=True)

    def policy(folder):
        return subprocess.check_output([verify, '--folder-policy', folder],
                                       text=True, timeout=10).strip()

    assert policy(installed) == 'in-place'
    for marker in ('CMakeCache.txt', 'CMakeFiles', 'CMakeLists.txt', 'build.ninja', '.git'):
        source = Path(temp)/('dev-' + marker)
        source.mkdir()
        (source/marker).touch()
        assert policy(source) == 'separate'
    count += 6
    feed, data = Path(temp)/'release.json', Path(temp)/'package.zip'
    case('deflated', '0.05')
    case('stored', '0.05', compression=zipfile.ZIP_STORED)
    case('numeric sort', '0.10', version='0.10', installed='0.09')
    case('patch release', '0.04.1', version='0.04.1')
    case('public XBAND upgrade', '1.1', installed='1.0', version='1.1', inventory=lambda i: None)
    case('retry under patch-zero tag', '1.1.0', installed='1.0', version='1.1.0',
         inventory=lambda i: None)
    case('already upgraded', 'current', installed='1.1', version='1.1.0')
    case('mismatched release inventory', inventory=lambda i: i.update(release='other'))
    case('altered extracted file', inventory=lambda i: i['files'][0].update(sha256='0'*64))
    case('unexpected extracted file', inventory=lambda i: i['files'].pop())
    case('missing extracted file', inventory=lambda i: i['files'][0].update(path='LICENSE'))
    case('repeated extracted file', inventory=lambda i: i['files'].append(i['files'][0]))
    case('private path in inventory', inventory=lambda i: i['files'][0].update(path='rom.cfg'))
    case('unsafe path in inventory', inventory=lambda i: i['files'][0].update(path='../VERSION'))
    case('same', 'current', installed='0.05')
    case('equivalent', 'current', installed='0.5.0')
    case('downgrade', 'current', installed='0.06')
    case('draft', 'current', metadata={'draft': True})
    case('prerelease', 'current', metadata={'prerelease': True})
    case('non-stable tag', 'current', metadata={'tag_name': 'v0.08-rc1'})
    case('invalid tag', 'current', metadata={'tag_name': 'v../../0.09'})
    case('missing asset', metadata={'assets': []})
    case('bad host', asset={'browser_download_url': 'https://github.com.invalid/update.zip'})
    case('wrong platform', asset={'name': 'DoomSNESRecomp-v0.05-Linux-x64.zip'})
    case('incomplete upload', asset={'state': 'new'})
    case('duplicate asset', duplicate=True)
    case('missing digest', asset={'digest': None})
    case('malformed digest', asset={'digest': 'sha256:' + 'z'*64})
    case('oversized download', asset={'size': 100663297})
    case('modified archive', corrupt=True)
    case('truncated archive', truncate=True)
    case('unexpected folder', root='other')
    case('wrong PE machine', exe=image(False))
    case('mismatched version', marker='0.01')
    case('missing app', skip='DoomSNESRecomp.exe')
    case('missing music', skip='launcher_assets/dread.xm')
    case('missing logo', skip='assets/img/logo1.png')
    case('symlink', symlink=True)
    case('large inflated file', logo=bytes(80 * 1024 * 1024 + 1))
    for entry in ['../evil.exe', 'assets/../escape.png', 'assets\\..\\escape.png', 'assets/a:stream.png',
                  'assets/aux.png', 'assets/con .png', 'assets/bad./sample.png',
                  'VERSION', 'assets/img/Logo1.png', 'config.ini', 'keybinds.ini',
                  'rom.cfg', 'saves/start.srm', 'mods/preloaded/state.toml',
                  'mods/custom/manifest.toml', 'unrelated.dll', 'DoomSNESconv.exe', 'another.sfc']:
        case(entry, extra=[(entry, b'blocked')])
    print(f'{count} release and ZIP checks passed')

