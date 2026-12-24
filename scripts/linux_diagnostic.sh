#!/usr/bin/env bash
# Launch the bundled v0.04 runtime with its built-in timing instrumentation.
set -u
cd -- "$(dirname -- "${BASH_SOURCE[0]}")" || exit 1
root="$PWD/reports"
mkdir -p -- "$root" || exit 1
report=$(mktemp -d "$root/report-$(date +%Y%m%d-%H%M%S)-XXXXXX") || exit 1
{
    printf 'DoomSNESRecomp v0.04 Linux x64 diagnostic launcher\n'
    printf 'Existing release runtime; host timing and renderer logging enabled.\n'
    printf 'No sampled-picture cadence instrumentation in this Linux executable.\n'
    date -Iseconds
    uname -srmo
    grep -m1 'model name' /proc/cpuinfo || true
    grep -E 'MemTotal|MemAvailable' /proc/meminfo || true
    printf 'Session type: %s\n' "${XDG_SESSION_TYPE:-unknown}"
    for device in /sys/class/drm/card[0-9]*/device; do
        [ -e "$device" ] || continue
        printf 'GPU PCI IDs: '
        cat "$device/vendor" "$device/device" 2>/dev/null || true
        printf 'Driver: '; basename "$(readlink -f "$device/driver")"
    done
    command -v lspci >/dev/null && lspci -nn | grep -Ei 'VGA|3D|Display' || true
    sha256sum DoomSNESRecomp
    cat SOURCE_REVISIONS
} > "$report/report.txt" 2>&1
printf 'Play in a problem area for 2 minutes, then close normally.\nReport folder: %s\n' "$report"
chmod +x ./DoomSNESRecomp
export SNESRECOMP_FRAME_TIMING="$report/timing.csv"
export SNESRECOMP_HOST_PROFILE=1 SNESRECOMP_HOST_PROFILE_START_FRAME=120 DOOM_RENDER_STATS=1
./DoomSNESRecomp "$@" > "$report/stdout.log" 2> "$report/stderr.log"
result=$?
printf '\nExit code: %s\n' "$result" >> "$report/report.txt"
# Config contains no ROM path in these sections; never copy saves, WADs or ROMs.
if [ -f config.ini ]; then
    sed -n '/^\[Graphics\]/,/^\[/p' config.ini >> "$report/report.txt"
fi
if [ -f mods/preloaded/state.toml ]; then
    # Restrict options to the performance features; exclude custom WAD paths.
    grep -E '^(package_id|id|enabled|fps|aspect|scale) = ' mods/preloaded/state.toml >> "$report/report.txt" || true
fi
if command -v zip >/dev/null; then
    (cd "$root" && zip -q -r "$(basename "$report").zip" "$(basename "$report")")
    archive="$report.zip"
elif command -v python3 >/dev/null; then
    python3 - "$report" <<'PY'
import pathlib, sys, zipfile
p=pathlib.Path(sys.argv[1])
with zipfile.ZipFile(str(p)+'.zip','w',zipfile.ZIP_DEFLATED) as z:
    for f in p.iterdir():
        if f.is_file(): z.write(f,f.name)
PY
    archive="$report.zip"
else
    tar -czf "$report.tar.gz" -C "$root" "$(basename "$report")"
    archive="$report.tar.gz"
fi
printf '\nSend this report back: %s\n' "$archive"
command -v xdg-open >/dev/null && xdg-open "$root" >/dev/null 2>&1 || true
exit "$result"
