"""Exercise an XBAND match with two unpacked Windows builds on loopback.

Pass --host and --guest the folders containing DoomSNESRecomp.exe. Use a
fresh --output path for each case. The lobby fixture needs no account.
Python 3.11+ is required for tomllib. The ROM stays at its original path.
Pass --rotations host, guest, or both and --iwad PATH to exercise the
actual lobby checkbox and file picker in the requested windows.
"""
import argparse
import concurrent.futures
import json
import os
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import time
import tomllib
from contextlib import contextmanager


@contextmanager
def endpoint(args):
    if not args.online:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        yield port
        return

    fixture = Path(__file__).with_name("xband_lobby_fixture.py").resolve()
    server = subprocess.Popen([sys.executable, fixture, "--evidence", args.output],
                              cwd=args.output, creationflags=subprocess.CREATE_NO_WINDOW)
    try:
        path = args.output / "server-port.txt"
        for _ in range(100):
            if path.exists() and path.stat().st_size:
                yield int(path.read_text(encoding="ascii"))
                return
            if server.poll() is not None:
                break
            time.sleep(.1)
        raise RuntimeError("The loopback lobby fixture did not start")
    finally:
        server.terminate()
        server.wait(timeout=10)


def prepare(work, source, args, host):
    work.mkdir()
    (work / "dumps").mkdir()
    shutil.copy2(source / "DoomSNESRecomp.exe", work)
    for folder in ("assets", "launcher_assets", "mods/preloaded/packages"):
        shutil.copytree(source / folder, work / folder)
    (work / "rom.cfg").write_text(str(args.rom) + "\n", encoding="utf-8")
    (work / "prefs.ini").write_text("Music=0\nSounds=0\nUpdates=0\n")
    (work / "config.ini").write_text(
        "[General]\nAutosave = 0\nDisableFrameDelay = 0\nSkipLauncher = 0\n"
        "[Graphics]\nRenderer = auto\nWindowScale = 2\nFullscreen = 0\n"
        "NewRenderer = 1\nNoSpriteLimits = 1\nVSync = 1\n[Sound]\nEnableAudio = 1\n"
        "[Controller]\nSourceP1 = 1\nSourceP2 = 0\n[Netplay]\nPlayerName = " + work.name + "\n")
    # Each player starts with the opposite single-player rotation preference.
    # A stale enabled mod without its IWAD must never block a frontal player.
    (work / "xband-experiment.ini").write_text(
        f"MultiplayerSoundEffects = {int(host)}\nAnimatedMarines = {int(host)}\n"
        f"Cooperative = {int(args.online == host)}\nCoopDifficulty = 2\n"
        f"MirrorMode = {int(not args.mirror)}\nUnusedFaces = {int(not args.faces)}\n")
    state = work / "mods/preloaded/state.toml"
    original = {"mirror-mode": not args.mirror, "status-faces": not args.faces,
                "keyboard-cheats": True, "pc-rotations": args.rotations not in (work.name, "both")}
    with state.open("w") as stream:
        stream.write("format_version = 1\n")
        for pkg, key in (("doom.mirror", "mirror-mode"), ("doom.faces", "status-faces"),
                         ("doom.cheats", "keyboard-cheats"), ("doom.rotations", "pc-rotations")):
            stream.write(f'\n[[package]]\nid = "{pkg}"\nversion = "1.0.0"\n'
                         f'\n[[feature]]\npackage_id = "{pkg}"\nid = "{key}"\n'
                         f'enabled = {str(original[key]).lower()}\n')
    return state, original


def play(args, port, role):
    host = role == "host"
    work = args.output / role
    state, original = prepare(work, args.host if host else args.guest, args, host)
    # Both rows are in the initial viewport at this size. Click both once,
    # including the last enabled row in the "none" case.
    script = "wait:95;size:1100x880;wait:50;shot:@room.png;"
    rotates = args.rotations in (role, "both")
    if rotates:
        # Open the in-app picker, type the real IWAD path, then confirm.
        script += (f"click:485,{566 if host else 532};wait:24;text:{args.iwad.as_posix()};"
                   "wait:12;shot:@picker.png;click:310,724;wait:35;shot:@rotations.png;")
    else:
        script += "wait:71;"
    if host:
        script += ("click:380,771;wait:24;click:330,465;wait:16;click:330,565;"
                   "wait:28;shot:@mods.png;click:354,657;wait:80;click:973,775;")
    else:
        script += "wait:115;click:380,771;wait:24;shot:@mods.png;click:346,646;"
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("SNESRECOMP_", "DOOM_", "LNG_", "RNET_", "SNES_NET_"))}
    env.update(SDL_VIDEODRIVER="windows", SDL_AUDIODRIVER="dummy", SNESRECOMP_REWIND="0",
               SNESRECOMP_RUN_FRAMES="1710", SNESRECOMP_DUMP_DIR=str(work / "dumps"),
               DOOM_LAUNCHER_PREFS_PATH=str(work / "prefs.ini"), RNET_TEST_NO_ACCOUNT="1",
               RNET_LOBBY_URL=f"ws://127.0.0.1:{port if args.online else 1}",
               LNG_TEST_HIDDEN="1", LNG_SCRIPT=script.replace("@", work.as_posix() + "/") + "wait:2600",
               DOOM_XBAND_NO_UI="1", DOOM_XBAND_WAIT_IN_LOBBY="1", DOOM_XBAND_TEST_VOTE_LEVEL="0")
    cmd = [work / "DoomSNESRecomp.exe", "--config", work / "config.ini",
           "--rom", args.rom, "--launcher"]
    if args.online:
        env.update(DOOM_XBAND_ONLINE_TEST="1", DOOM_XBAND_ONLINE_TEST_ROLE=role)
    else:
        cmd.extend(["--xband-local-role", role, "--xband-test-port", str(port)])
    with (work / "process.log").open("wb") as stream:
        subprocess.run(cmd, env=env, cwd=work, stdout=stream, stderr=subprocess.STDOUT,
                       check=True, timeout=120, creationflags=subprocess.CREATE_NO_WINDOW)
    report = json.loads((work / "last_run_report.json").read_text(encoding="utf-8"))
    assert report["reason"] == "atexit" and report["status"]["frame"] == 1710, role
    trace = (work / "xband-engine-probe.log").read_text(encoding="utf-8")
    assert "fault=1" not in trace and "fixed-world-shutdown active=1" in trace, role
    mods = re.findall(r"match-mods mirror=(\d+) unused_faces=(\d+)", trace)
    assert set(mods) == {(str(int(args.mirror)), str(int(args.faces)))}, (role, mods)
    assert "match-rules mode=" + ("coop" if args.online else "deathmatch") in trace, role
    assert f"local_sfx={int(host)} animated_marines={int(host)}" in trace, role
    assert f"local-rotations requested={int(rotates)} active={int(rotates)}" in trace, role
    prefs = work / "xband.ini"
    if rotates:
        assert "SpriteRotations = 1" in prefs.read_text(), role
    log = (work / "process.log").read_text(encoding="utf-8", errors="replace")
    assert "requires doom.rotations@" not in log and "mods: plan rejected" not in log, role
    assert not re.search(r"^doom\.rotations@[^/]+/pc-rotations", log, re.M), role
    catalog = tomllib.loads(state.read_text(encoding="utf-8"))
    wads = [Path(r["path"]) for r in catalog.get("resource", []) if r["id"] == "doom-wad" and r["path"]]
    assert wads == ([args.iwad] if rotates else []), (role, wads)
    saved = {f["id"]: f["enabled"] for f in catalog["feature"]}
    assert original.items() <= saved.items(), (role, saved)
    return dict(re.findall(r"fixed-world-tick active=1 fault=0 tick=(\d+).*?world_crc=([a-f0-9]+)", trace))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("host", "guest", "rom", "output"):
        parser.add_argument("--" + arg, required=True, type=lambda s: Path(s).resolve())
    parser.add_argument("--online", action="store_true", help="Use the local WebSocket fixture and co-op")
    parser.add_argument("--mirror", action="store_true", help="Enable Mirror Mode for both players")
    parser.add_argument("--faces", action="store_true", help="Enable unused faces for both players")
    parser.add_argument("--rotations", choices=("none", "host", "guest", "both"), default="none")
    parser.add_argument("--iwad", type=lambda s: Path(s).resolve())
    args = parser.parse_args()
    if args.rotations != "none" and (not args.iwad or not args.iwad.is_file()):
        parser.error("--rotations needs --iwad pointing at a local Doom or Ultimate Doom IWAD")
    if sys.platform != "win32" or not args.rom.is_file():
        parser.error("Use Windows and a local Doom (USA).sfc file")
    args.output.mkdir(parents=True, exist_ok=False)
    with endpoint(args) as port, concurrent.futures.ThreadPoolExecutor(2) as pool:
        a, b = pool.map(lambda role: play(args, port, role), ("host", "guest"))
    common = sorted(a.keys() & b.keys(), key=int)
    assert "120" in common and all(a[t] == b[t] for t in common), (a, b)
    print("Both players matched the shared mods and kept their offline settings.")
    print("Players using local rotations", args.rotations)
    print("Matching gameplay checkpoints", {t: a[t] for t in common})


if __name__ == "__main__":
    main()
