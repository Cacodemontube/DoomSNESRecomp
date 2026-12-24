import csv
import io
import tempfile
import unittest
from pathlib import Path
import sys
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from scripts.analyze_diagnostic_report import load_report, summarize


def as_csv(items):
    out = io.StringIO()
    writer = csv.DictWriter(out, fieldnames=list(items[0]))
    writer.writeheader()
    writer.writerows(items)
    return out.getvalue()


def fixture():
    cadence, timing, presents = [], [], []
    outcomes = ["accepted", "busy", "occluded", "accepted"]
    codes = ["00000000", "887a000a", "087a0001", "00000000"]
    for i, field in enumerate([100, 101, 103, 103]):
        cadence.append(dict(seconds=i / 10, clock_ns=1_000_000_000 + i * 100_000_000,
                            picture_sequence=i + 1, field=field, menu=0,
                            scene_id="00520000", native_x=-1, native_y=-1))
        timing.append(dict(frame=field, guest_ms=[999, 4, 8, 0][i],
                           raster_ms=[999, 1, 2, 0][i], compose_ms=i + 1,
                           present_ms=1, sync_wait_ms=0, audio_underflows=[10, 10, 11, 11][i],
                           audio_missing_frames=[10, 11, 14, 14][i], audio_dropped_audible=0))
        presents.append(dict(clock_ns=1_010_000_000 + i * 100_000_000,
                             picture_sequence=i + 1, field=field, backend=11,
                             outcome=outcomes[i], hresult=codes[i], interval_raw=0, flags_raw="00000200"))
    return cadence, timing, presents


def files(cadence, timing, presents=None):
    result = {"cadence.csv": as_csv(cadence), "timing.csv": as_csv(timing)}
    if presents is not None:
        result["presentation.csv"] = as_csv(presents)
    return result


class DiagnosticAnalysisTests(unittest.TestCase):
    def test_separates_acceptance_composition_native_work_and_cumulative_audio(self):
        c, t, p = fixture()
        result = summarize(files(c, t, p))
        self.assertAlmostEqual(result["composition"]["pictures_per_second"], 10)
        self.assertAlmostEqual(result["composition"]["native_fields_per_second"], 10)
        self.assertEqual(result["composition"]["maximum_native_fields_between_pictures"], 2)
        self.assertEqual(result["composition"]["intervals_with_multiple_native_fields"], 1)
        self.assertAlmostEqual(result["presentation"]["api_acceptance_per_second"], 1 / .3)
        self.assertEqual(result["presentation"]["outcomes"]["accepted"], 2)
        self.assertEqual(result["presentation"]["composition_join"]["matched"], 4)
        self.assertEqual(result["presentation"]["composition_join"]["api_return_after_composition_mean_ms"], 10)
        self.assertEqual(result["simulation"]["native_phase_wall_ms_per_field"], 4)
        self.assertEqual(result["simulation"]["native_raster_wall_ms_per_field"], 1)
        self.assertEqual(result["simulation"]["audio_underflows_delta"], 1)
        self.assertEqual(result["simulation"]["audio_missing_frames_delta"], 4)
        self.assertEqual(result["long_gap_arrival_cells"][0]["x_bin"], -512)

    def test_older_and_empty_backend_reports_are_unmeasured_not_zero_fps(self):
        c, t, p = fixture()
        for item in c:
            item.pop("clock_ns")
            item.pop("picture_sequence")
        for data in [files(c, t), {**files(c, t), "presentation.csv": as_csv(p).splitlines()[0] + "\n"}]:
            result = summarize(data)
            self.assertFalse(result["presentation"]["observed"])
            self.assertIsNone(result["presentation"]["api_acceptance_per_second"])
            self.assertEqual(result["presentation"]["outcomes"], {})
            self.assertAlmostEqual(result["composition"]["pictures_per_second"], 10)

    def test_truncated_rings_and_bad_associations_are_explicit(self):
        c, t, p = fixture()
        p[2]["field"] = 999
        result = summarize(files(c[1:], t, p))
        joins = result["presentation"]["composition_join"]
        self.assertEqual(joins["outside_retained_cadence"], 1)
        self.assertEqual(joins["field_or_clock_mismatches"], 1)
        self.assertEqual(joins["matched"], 2)
        self.assertTrue(any("join coverage" in warning for warning in result["warnings"]))

    def test_initialization_and_represented_picture_are_not_conflated(self):
        c, t, p = fixture()
        initial = [dict(p[0], picture_sequence=0, clock_ns=910_000_000),
                   dict(p[0], picture_sequence=0, clock_ns=920_000_000)]
        repeated = dict(p[-1], clock_ns=1_320_000_000)
        result = summarize(files(c, t, initial + p + [repeated]))
        joins = result["presentation"]["composition_join"]
        self.assertEqual(joins["unassociated_sequence_zero"], 2)
        self.assertEqual(joins["consecutive_calls_reusing_picture_sequence"], 1)
        self.assertEqual(joins["matched"], 5)

    def test_occlusion_is_observed_but_not_monitor_performance(self):
        c, t, p = fixture()
        for row in p:
            row.update(outcome="occluded", hresult="087a0001")
        result = summarize(files(c, t, p))
        self.assertEqual(result["presentation"]["api_acceptance_per_second"], 0)
        self.assertTrue(any("does not establish onscreen" in warning for warning in result["warnings"]))

    def test_explicit_window_filters_all_streams_and_excludes_first_boundary_work(self):
        data = files(*fixture())
        result = summarize(data, 101, 103)
        self.assertEqual(result["composition"]["retained_pictures"], 3)
        self.assertEqual(result["simulation"]["retained_timing_rows"], 3)
        self.assertEqual(result["presentation"]["retained_api_calls"], 3)
        self.assertEqual(result["presentation"]["composition_join"]["matched"], 3)
        self.assertAlmostEqual(result["presentation"]["api_acceptance_per_second"], 5)
        self.assertEqual(result["simulation"]["native_phase_wall_ms_per_field"], 4)
        self.assertEqual(result["field_window"]["input_retained_rows"]["cadence"], 4)
        with self.assertRaises(ValueError):
            summarize(data, 103, 101)

    def test_default_profiler_window_excludes_boot_bursts_without_discarding_evidence(self):
        c, t, p = fixture()
        c.insert(0, dict(c[0], seconds=-.1, clock_ns=900_000_000, picture_sequence=0, field=70,
                         scene_id="00000000"))
        result = summarize(files(c, t, p))
        self.assertEqual(result["field_window"]["mode"], "timing-window")
        self.assertEqual(result["composition"]["retained_pictures"], 4)
        self.assertEqual(result["composition"]["maximum_native_fields_between_pictures"], 2)
        self.assertEqual(result["field_window"]["input_retained_rows"]["cadence"], 5)
        full = summarize(files(c, t, p), first_field=0)
        self.assertEqual(full["composition"]["maximum_native_fields_between_pictures"], 30)

    def test_rewinds_resets_and_insufficient_spans_do_not_make_false_rates(self):
        c, t, p = fixture()
        c[-1]["field"] = 90
        t[-1]["audio_underflows"] = 0
        result = summarize(files(c, t))
        self.assertIsNone(result["composition"]["native_fields_per_second"])
        self.assertIsNone(result["simulation"]["audio_underflows_delta"])
        result = summarize(files(c[:1], t[:1], p[:1]))
        self.assertIsNone(result["composition"]["pictures_per_second"])
        self.assertIsNone(result["presentation"]["api_acceptance_per_second"])

    def test_rejects_bad_csv_nonfinite_costs_and_nonmonotonic_clocks(self):
        c, t, p = fixture()
        t[1]["guest_ms"] = "nan"
        with self.assertRaises(ValueError):
            summarize(files(c, t, p))
        c, t, p = fixture()
        p[2]["clock_ns"] = 1
        with self.assertRaises(ValueError):
            summarize(files(c, t, p))
        c, t, p = fixture()
        p[0]["hresult"] = "087a0001"
        with self.assertRaises(ValueError):
            summarize(files(c, t, p))
        with self.assertRaises(ValueError):
            summarize({"cadence.csv": "seconds,field\n0,100,extra\n"})

    def test_nested_zip_matches_folder_and_ambiguous_reports_are_rejected(self):
        data = files(*fixture())
        with tempfile.TemporaryDirectory() as temporary:
            folder = Path(temporary)
            for name, text in data.items():
                (folder / name).write_text(text, encoding="utf-8")
            archive = folder / "test.zip"
            with zipfile.ZipFile(archive, "w") as z:
                for name, text in data.items():
                    z.writestr("reports/test/" + name, text)
            self.assertEqual(summarize(load_report(folder)), summarize(load_report(archive)))
            with zipfile.ZipFile(archive, "a") as z:
                z.writestr("reports/another/cadence.csv", data["cadence.csv"])
            with self.assertRaises(ValueError):
                load_report(archive)


if __name__ == "__main__":
    unittest.main()
