"""List the final Windows ZIP files for upgrades started by the V1.0 helper."""
import hashlib
import json
from pathlib import Path
import sys


def write_inventory(stage):
    output = stage / 'BUILD_INFO.json'
    files = []
    for path in sorted(stage.rglob('*')):
        if path.is_symlink() or stage.resolve() not in path.resolve().parents:
            raise RuntimeError(f'Linked path in release folder: {path}')
        if path == output or not path.is_file():
            continue
        files.append({'path': path.relative_to(stage).as_posix(),
                      'sha256': hashlib.sha256(path.read_bytes()).hexdigest()})
    output.write_text(json.dumps({'release': stage.name, 'files': files}, indent=2) + '\n',
                      encoding='ascii')


if __name__ == '__main__':
    write_inventory(Path(sys.argv[1]))
