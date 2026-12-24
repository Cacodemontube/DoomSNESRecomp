"""Prepare the pinned static x64 Windows HTTPS libraries. No runtime DLLs."""
import hashlib
import io
import pathlib
import sys
import urllib.request
import zipfile

VERSION = "8.24.0_3"
STEM = f"curl-{VERSION}-win64-mingw"
URL = f"https://curl.se/windows/dl-{VERSION}/{STEM}.zip"
SHA256 = "bb0c8b1cfd86738ec66486a307f03b3cdeb0ec22483136e108816a391d5840a5"


def prepare(dest):
    dest.mkdir(parents=True, exist_ok=True)
    package = dest / (STEM + ".zip")
    if package.exists():
        data = package.read_bytes()
    else:
        with urllib.request.urlopen(URL, timeout=60) as response:
            data = response.read(16 * 1024 * 1024)
    if hashlib.sha256(data).hexdigest() != SHA256:
        raise RuntimeError(f"Unexpected digest for {STEM}. Refusing the download.")
    if not package.exists():
        package.write_bytes(data)
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        for name in archive.namelist():
            if name.endswith("/"):
                continue
            path = pathlib.PurePosixPath(name).relative_to(STEM)
            if path.name.startswith(("LICENSE", "COPYING")):
                path = "licenses" / path
            elif not (path.parts[0] == "include" or
                      (path.parts[0] == "lib" and name.endswith(".a") and not name.endswith(".dll.a"))):
                continue
            out = dest / path
            out.parent.mkdir(parents=True, exist_ok=True)
            blob = archive.read(name)
            if not out.exists() or out.read_bytes() != blob:
                out.write_bytes(blob)


if __name__ == "__main__":
    prepare(pathlib.Path(sys.argv[1]))

