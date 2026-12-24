"""Read a diagnostic folder/ZIP without extracting or changing its evidence.

API acceptance, composed pictures and native-field updates are separate metrics.
No metric here measures physical monitor scanout or proves a game freeze.
"""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
import csv
import io
import json
import math
from pathlib import Path, PurePosixPath
import re
import zipfile

FILES = ("cadence.csv", "timing.csv", "presentation.csv", "report.txt")
OUTCOMES = ("accepted", "busy", "occluded", "other-success", "failed")


def load_report(path: Path) -> dict[str, str]:
    if path.is_dir():
        candidates = [path / "cadence.csv"] if (path / "cadence.csv").is_file() else list(path.rglob("cadence.csv"))
        if len(candidates) == 1:
            folder = candidates[0].parent
            return {name: (folder / name).read_text(encoding="utf-8-sig") for name in FILES if (folder / name).is_file()}
        if candidates:
            raise ValueError("Multiple reports found; choose one report folder or ZIP.")
        archives = list(path.glob("*.zip"))
        if len(archives) == 1:
            return load_report(archives[0])
        raise ValueError("No unique diagnostic report found.")
    with zipfile.ZipFile(path) as archive:
        candidates = [i for i in archive.infolist() if PurePosixPath(i.filename).name == "cadence.csv"]
        if len(candidates) != 1:
            raise ValueError("ZIP must contain exactly one cadence.csv report.")
        parent = PurePosixPath(candidates[0].filename).parent
        result = {}
        for name in FILES:
            member = str(parent / name)
            if member in archive.namelist():
                result[name] = archive.read(member).decode("utf-8-sig")
        return result


def rows(text: str | None) -> list[dict[str, str]]:
    if text is None:
        return []
    reader = csv.DictReader(io.StringIO(text), strict=True)
    if reader.fieldnames and len(set(reader.fieldnames)) != len(reader.fieldnames):
        raise ValueError("Duplicate CSV column names.")
    result = list(reader)
    if any(None in row or None in row.values() for row in result):
        raise ValueError("CSV row does not match its header.")
    return result


def number(row: dict[str, str], key: str) -> float:
    value = float(row[key])
    if not math.isfinite(value):
        raise ValueError(f"Non-finite {key} value.")
    return value


def percentile(values: list[float], fraction: float) -> float | None:
    return sorted(values)[int((len(values) - 1) * fraction)] if values else None


def mean(values: list[float]) -> float | None:
    return sum(values) / len(values) if values else None


def summarize(files: dict[str, str], first_field: int | None = None, last_field: int | None = None) -> dict:
    if first_field is not None and last_field is not None and first_field > last_field:
        raise ValueError("First field must not exceed last field.")
    cadence = rows(files.get("cadence.csv"))
    timing = rows(files.get("timing.csv"))
    presents = rows(files.get("presentation.csv"))
    input_counts = {"cadence": len(cadence), "timing": len(timing), "presentation": len(presents)}
    window_mode = "explicit" if first_field is not None or last_field is not None else "all-retained"
    raw_rewinds = any(int(b["field"]) < int(a["field"]) for a, b in zip(cadence, cadence[1:]))
    raw_rewinds |= any(int(b["frame"]) < int(a["frame"]) for a, b in zip(timing, timing[1:]))
    if window_mode == "all-retained" and timing and not raw_rewinds:
        # Match the profiler's retained range by default; its startup exclusion
        # must also apply to cadence rather than silently mixing two windows.
        first_field, last_field = int(timing[0]["frame"]), int(timing[-1]["frame"])
        window_mode = "timing-window"

    def in_window(row: dict[str, str], key: str) -> bool:
        value = int(row[key])
        return (first_field is None or value >= first_field) and (last_field is None or value <= last_field)

    all_sequences = {int(x["picture_sequence"]) for x in cadence if "picture_sequence" in x}
    cadence = [x for x in cadence if in_window(x, "field")]
    selected_sequences = {int(x["picture_sequence"]) for x in cadence if "picture_sequence" in x}
    timing = [x for x in timing if in_window(x, "frame")]
    # Prefer the composition association when available, so a bad API field
    # cannot silently remove a mismatch from an otherwise selected picture.
    def present_in_window(row: dict[str, str]) -> bool:
        sequence = int(row["picture_sequence"])
        if sequence and sequence in all_sequences:
            return sequence in selected_sequences
        return in_window(row, "field")
    presents = [x for x in presents if present_in_window(x)]
    warnings = []
    result = {"schema_version": 1, "warnings": warnings,
              "field_window": {"mode": window_mode, "first": first_field, "last": last_field, "input_retained_rows": input_counts},
              "scope": "Retained diagnostic samples. API acceptance is not monitor scanout; repeated world samples can be legitimate. Rates use each stream's own retained timestamps; different routes/windows are not controlled performance comparisons."}
    clocks = [int(x["clock_ns"]) / 1e9 if "clock_ns" in x else number(x, "seconds") for x in cadence]
    gaps = [(b - a) * 1000 for a, b in zip(clocks, clocks[1:])]
    if any(gap < 0 for gap in gaps):
        raise ValueError("Cadence clock resets; select a monotonic session before aggregating.")
    fields = [int(x["field"]) for x in cadence]
    steps = [b - a for a, b in zip(fields, fields[1:])]
    span = clocks[-1] - clocks[0] if len(clocks) > 1 else 0
    result["composition"] = {
        "retained_pictures": len(cadence), "span_seconds": span,
        "first_field": fields[0] if fields else None, "last_field": fields[-1] if fields else None,
        "pictures_per_second": (len(cadence) - 1) / span if span > 0 else None,
        "gap_p99_ms": percentile(gaps, .99), "maximum_gap_ms": max(gaps, default=None),
        "gaps_over_50ms": sum(gap > 50 for gap in gaps),
        "maximum_native_fields_between_pictures": max(steps, default=None),
        "intervals_with_multiple_native_fields": sum(step > 1 for step in steps),
        "native_field_rewinds": sum(step < 0 for step in steps),
        "native_fields_per_second": (fields[-1] - fields[0]) / span if span > 0 and not any(step < 0 for step in steps) else None,
    }
    if any(step < 0 for step in steps):
        warnings.append("Native fields rewind/reset; a single native update rate is unavailable.")
    result["largest_composition_gaps"] = [
        {"gap_ms": gap, "previous_field": int(previous["field"]), "field": int(current["field"]),
         "scene_id": current.get("scene_id"), "menu": current.get("menu"),
         "native_x": current.get("native_x"), "native_y": current.get("native_y")}
        for previous, current, gap in sorted(zip(cadence, cadence[1:], gaps), key=lambda item: item[2], reverse=True)[:12]
    ]

    # These are arrival locations of composition gaps, not causal CPU profiles.
    cells = defaultdict(list)
    for row, gap in zip(cadence[1:], gaps):
        if gap <= 50 or int(row.get("menu", "1")) or row.get("scene_id", "00000000") == "00000000":
            continue
        if "native_x" in row and "native_y" in row:
            key = (row["scene_id"], int(row["native_x"]) // 512 * 512, int(row["native_y"]) // 512 * 512)
            cells[key].append(gap)
    result["long_gap_arrival_cells"] = [
        {"scene_id": key[0], "x_bin": key[1], "y_bin": key[2], "gap_count": len(values), "maximum_gap_ms": max(values)}
        for key, values in sorted(cells.items(), key=lambda item: max(item[1]), reverse=True)[:12]
    ]

    simulation = {"retained_timing_rows": len(timing)}
    if timing:
        frame_steps = [int(b["frame"]) - int(a["frame"]) for a, b in zip(timing, timing[1:])]
        delta = int(timing[-1]["frame"]) - int(timing[0]["frame"])
        valid = delta > 0 and not any(step < 0 for step in frame_steps)
        simulation.update(first_field=int(timing[0]["frame"]), last_field=int(timing[-1]["frame"]), native_fields=delta if valid else None)
        for source, label in [("guest_ms", "native_phase_wall_ms_per_field"), ("raster_ms", "native_raster_wall_ms_per_field")]:
            simulation[label] = sum(number(x, source) for x in timing[1:]) / delta if valid and source in timing[0] else None
        for source in ["compose_ms", "present_ms", "sync_wait_ms"]:
            simulation[source + "_per_picture"] = mean([number(x, source) for x in timing]) if source in timing[0] else None
        for name in ["audio_underflows", "audio_missing_frames", "audio_dropped_audible"]:
            if name in timing[0]:
                values = [int(x[name]) for x in timing]
                simulation[name + "_delta"] = values[-1] - values[0] if all(b >= a for a, b in zip(values, values[1:])) else None
    result["simulation"] = simulation

    presentation = {"observed": bool(presents), "retained_api_calls": len(presents),
                    "api_acceptance_per_second": None, "outcomes": {}, "composition_join": {}}
    if presents:
        if any(x["outcome"] not in OUTCOMES or x["backend"] not in ("9", "11") for x in presents):
            raise ValueError("Unknown presentation outcome/backend schema.")
        for row in presents:
            code = int(row["hresult"], 16)
            if not 0 <= code <= 0xffffffff or (row["outcome"] == "accepted" and code != 0):
                raise ValueError("Invalid HRESULT or S_OK classification.")
            if row["outcome"] == "failed" and not code & 0x80000000:
                raise ValueError("Failure outcome carries a non-failing HRESULT.")
        ns = [int(x["clock_ns"]) for x in presents]
        if any(b < a for a, b in zip(ns, ns[1:])):
            raise ValueError("Presentation clock resets; cannot aggregate a single session.")
        counts = Counter(x["outcome"] for x in presents)
        duration = (ns[-1] - ns[0]) / 1e9
        # Exclude the first event at the observation boundary, just as picture FPS excludes its first sample.
        accepted = sum(x["outcome"] == "accepted" for x in presents[1:])
        presentation.update(outcomes={name: counts[name] for name in OUTCOMES}, span_seconds=duration,
                            first_field=int(presents[0]["field"]), last_field=int(presents[-1]["field"]),
                            api_acceptance_per_second=accepted / duration if duration > 0 else None,
                            backend_calls=dict(Counter(x["backend"] for x in presents)),
                            hresults=dict(Counter(x["hresult"] for x in presents)),
                            modes=dict(Counter(f'{x["backend"]}/{x["interval_raw"]}/{x["flags_raw"]}' for x in presents)))
        by_sequence = {int(x["picture_sequence"]): x for x in cadence if "picture_sequence" in x}
        if len(by_sequence) != sum("picture_sequence" in x for x in cadence):
            raise ValueError("Duplicate cadence picture sequences.")
        matched = unmatched = unassociated = mismatches = reused = 0
        previous = None
        delays = []
        for row in presents:
            seq = int(row["picture_sequence"])
            if seq and seq == previous:
                reused += 1
            previous = seq
            if not seq:
                unassociated += 1
                continue
            composition = by_sequence.get(seq)
            if composition is None or "clock_ns" not in composition:
                unmatched += 1
                continue
            delay = (int(row["clock_ns"]) - int(composition["clock_ns"])) / 1e6
            if row["field"] != composition["field"] or delay < 0:
                mismatches += 1
                continue
            matched += 1
            delays.append(delay)
        presentation["composition_join"] = {"matched": matched, "outside_retained_cadence": unmatched,
            "unassociated_sequence_zero": unassociated, "field_or_clock_mismatches": mismatches,
            "consecutive_calls_reusing_picture_sequence": reused,
            "api_return_after_composition_mean_ms": mean(delays),
            "api_return_after_composition_p99_ms": percentile(delays, .99)}
        if counts["occluded"] == len(presents):
            warnings.append("All observed API calls report occlusion. Composed-picture FPS does not establish onscreen presentation.")
        if unmatched or mismatches:
            warnings.append("Some API returns cannot be joined to retained composition samples; inspect join coverage before correlating timing.")
        if counts["busy"] or counts["failed"]:
            warnings.append("Busy/failed API calls were observed; inspect their timing and backend before changing presentation policy.")
    else:
        warnings.append("No presentation API results observed in the selected samples. Missing counters or unsupported backends do not imply zero displayed frames.")
    result["presentation"] = presentation
    text = files.get("report.txt", "")
    result["input_timing"] = {}
    for label in ["Mean event queue delay", "Longest event queue delay", "Mean input-batch event-to-composition time"]:
        match = re.search(re.escape(label) + r":\s*([0-9.]+) ms", text)
        if match:
            result["input_timing"][label] = float(match[1])
    return result


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("report", type=Path)
    parser.add_argument("--first-field", type=int, help="Inclusive lower bound across all CSVs; 0 includes startup. Default: timing.csv range.")
    parser.add_argument("--last-field", type=int, help="Inclusive upper bound across all CSVs. Default: timing.csv range unless an explicit bound is given.")
    parser.add_argument("--output", type=Path, help="Write analysis JSON; input evidence is never modified.")
    args = parser.parse_args()
    try:
        result = summarize(load_report(args.report), args.first_field, args.last_field)
        result["source"] = str(args.report.resolve())
        text = json.dumps(result, indent=2, allow_nan=False) + "\n"
        if args.output:
            if args.output.suffix.lower() != ".json":
                raise ValueError("Use a .json analysis output so report CSV/ZIP evidence remains untouched.")
            if args.output.resolve() == args.report.resolve():
                raise ValueError("Output must differ from the input report.")
            args.output.parent.mkdir(parents=True, exist_ok=True)
            args.output.write_text(text, encoding="utf-8")
        else:
            print(text, end="")
    except (ValueError, KeyError, OSError, csv.Error, zipfile.BadZipFile) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
