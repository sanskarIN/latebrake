#!/usr/bin/env python3
"""End-to-end data-handling tests for a locally authorized replay archive.

All fixture archives are synthetic. A successful test does not establish
Unreal Engine UHT/build compatibility, native Chaos sample authentication,
network or release qualification.
"""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


class ReplayStudioCliTests(unittest.TestCase):
    inspector: Path
    fixture: Path

    def setUp(self) -> None:
        # Generic editor-test discovery imports this file without building the
        # native inspector/fixture. The dedicated Replay Studio CTest supplies
        # both paths and remains the authoritative end-to-end CLI run.
        if not hasattr(type(self), "inspector") or not hasattr(type(self), "fixture"):
            self.skipTest("Replay Studio CLI executables are supplied by the CTest integration target")
        self.directory = tempfile.TemporaryDirectory(prefix="lb-studio-cli-")
        self.addCleanup(self.directory.cleanup)
        self.folder = Path(self.directory.name)
        self.source = self.folder / "synthetic.lbrs"
        result = subprocess.run(
            [str(self.fixture), str(self.source)],
            text=True, capture_output=True, timeout=15, check=False,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(self.source.is_file())

    def run_cli(self, *arguments: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [str(self.inspector), *arguments],
            text=True, capture_output=True, timeout=20, check=False,
        )

    def test_json_inspection_hides_identifiers(self) -> None:
        result = self.run_cli("inspect", str(self.source))
        self.assertEqual(result.returncode, 0, result.stderr)
        payload = json.loads(result.stdout)
        self.assertEqual(payload["version"], 2)
        self.assertTrue(payload["sourceOnly"])
        self.assertFalse(payload["simulationAuthority"])
        self.assertTrue(payload["imported"])
        self.assertEqual(payload["frames"], 40)
        self.assertEqual(len(payload["actors"]), 6)
        for car in payload["actors"]:
            self.assertNotIn("actorId", car)

    def test_quality_output_is_non_authoritative(self) -> None:
        result = self.run_cli("quality", str(self.source))
        self.assertEqual(result.returncode, 0, result.stderr)
        payload = json.loads(result.stdout)
        self.assertTrue(payload["valid"])
        self.assertTrue(payload["sourceOnly"])
        self.assertFalse(payload["nativeAuthenticated"])
        self.assertEqual(payload["frames"], 40)
        self.assertEqual(payload["frameGaps"], 0)

    def test_traffic_queries_all_five_rivals(self) -> None:
        for slot in range(6):
            with self.subTest(slot=slot):
                result = self.run_cli("traffic", str(self.source), "--slot", str(slot))
                self.assertEqual(result.returncode, 0, result.stderr)
                value = json.loads(result.stdout)
                self.assertTrue(value["valid"])
                self.assertEqual(value["slot"], slot)
                self.assertFalse(value["officialRankingKnown"])
                self.assertGreater(value["nearestGapMeters"], 0)

    def test_search_has_bounded_output(self) -> None:
        result = self.run_cli("search", str(self.source), "--slot", "0")
        self.assertEqual(result.returncode, 0, result.stderr)
        value = json.loads(result.stdout)
        self.assertEqual(value["matched"], 40)
        self.assertEqual(value["shown"], 40)
        self.assertFalse(value["hasMore"])
        self.assertFalse(value["officialRankingKnown"])
        for row in value["frames"]:
            self.assertNotIn("actorId", row)
            self.assertNotIn("position", row)
        limited = self.run_cli("search", str(self.source),
                               "--slot", "0", "--min-speed", "500")
        self.assertEqual(limited.returncode, 0)
        self.assertEqual(json.loads(limited.stdout)["matched"], 0)

    def test_search_pair_gap(self) -> None:
        result = self.run_cli("search", str(self.source),
                              "--slot", "0", "--other", "1")
        self.assertEqual(result.returncode, 0)
        payload = json.loads(result.stdout)
        self.assertEqual(payload["matched"], 40)
        for row in payload["frames"]:
            self.assertEqual(row["gapMeters"], 4.0)

    def test_heatmap_is_bounded_and_source_only(self) -> None:
        result = self.run_cli("heatmap", str(self.source), "--slot", "3")
        self.assertEqual(result.returncode, 0, result.stderr)
        data = json.loads(result.stdout)
        self.assertTrue(data["valid"])
        self.assertEqual(data["slot"], 3)
        self.assertEqual(data["observations"], 40)
        self.assertGreater(data["occupiedCells"], 0)
        self.assertFalse(data["officialRoadVerdict"])
        self.assertLessEqual(len(data["cells"]), 768)

    def test_events_export_has_no_private_data(self) -> None:
        result = self.run_cli("events", str(self.source))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("source_confidence", result.stdout)
        self.assertNotIn("actor_id", result.stdout)
        self.assertNotIn("active_seconds", result.stdout)

    def test_export_requires_consent_and_a_destination(self) -> None:
        destination = self.folder / "summary.csv"
        result = self.run_cli("csv", str(self.source), "--out", str(destination))
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(destination.exists())
        result = self.run_cli("csv", str(self.source), "--consent")
        self.assertNotEqual(result.returncode, 0)
        result = self.run_cli("csv", str(self.source),
                              "--consent", "--out", str(destination))
        self.assertEqual(result.returncode, 0, result.stderr)
        value = json.loads(result.stdout)
        self.assertTrue(value["saved"])
        self.assertFalse(value["networkTransfer"])
        self.assertTrue(destination.exists())
        contents = destination.read_text()
        self.assertIn("source_frame", contents)
        self.assertNotIn("world_x_cm", contents)
        self.assertNotIn("actor_id", contents)
        self.assertNotIn("active_seconds", contents)
        self.assertEqual(len(contents.splitlines()), 1 + 40*6)

    def test_export_never_overwrites_file(self) -> None:
        destination = self.folder / "summary.csv"
        destination.write_text("keep this content")
        result = self.run_cli("csv", str(self.source),
                              "--consent", "--out", str(destination))
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(destination.read_text(), "keep this content")

    def test_private_columns_require_two_explicit_gates(self) -> None:
        destination = self.folder / "private.csv"
        for flags in (("--actor",), ("--coordinates",), ("--times",),
                      ("--private", "--coordinates")):
            with self.subTest(flags=flags):
                result = self.run_cli("csv", str(self.source),
                                      "--consent", "--out", str(destination), *flags)
                self.assertNotEqual(result.returncode, 0)
                self.assertFalse(destination.exists())
        result = self.run_cli("csv", str(self.source),
                              "--consent", "--private",
                              "--actor", "--coordinates", "--times",
                              "--out", str(destination))
        self.assertEqual(result.returncode, 0, result.stderr)
        content = destination.read_text()
        self.assertIn("actor_id", content)
        self.assertIn("world_x_cm", content)
        self.assertIn("active_seconds", content)

    def test_time_filter_limits_export(self) -> None:
        destination = self.folder / "slice.csv"
        result = self.run_cli("csv", str(self.source),
                              "--consent", "--out", str(destination),
                              "--start", "0.25", "--end", "0.5")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(len(destination.read_text().splitlines()), 1+6*6)

    def test_invalid_slot_is_rejected(self) -> None:
        for slot in ("-1", "6", "999", "NaN", "1.5", "0junk"):
            with self.subTest(slot=slot):
                result = self.run_cli("traffic", str(self.source), "--slot", slot)
                self.assertNotEqual(result.returncode, 0)

    def test_invalid_number_does_not_coerce(self) -> None:
        for invalid in ("nan", "inf", "1e999", "abc", "10junk", "-5"):
            with self.subTest(invalid=invalid):
                result = self.run_cli("search", str(self.source),
                                      "--min-speed", invalid)
                self.assertNotEqual(result.returncode, 0)

    def test_bad_operation_and_flags_are_rejected(self) -> None:
        self.assertNotEqual(self.run_cli("unknown", str(self.source)).returncode, 0)
        self.assertNotEqual(self.run_cli("inspect", str(self.source),
                                         "--bogus", "1").returncode, 0)
        self.assertNotEqual(self.run_cli("inspect", str(self.source),
                                         "--consent", "--actor").returncode, 0)
        self.assertNotEqual(self.run_cli("search", str(self.source),
                                         "--slot", "0", "--other", "0").returncode, 0)

    def test_corrupted_archive_fails_without_export(self) -> None:
        broken = self.folder / "corrupt.lbrs"
        data = bytearray(self.source.read_bytes())
        data[100] ^= 0x80
        broken.write_bytes(data)
        destination = self.folder / "should-not-exist.csv"
        result = self.run_cli("csv", str(broken),
                              "--consent", "--out", str(destination))
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(destination.exists())

    def test_truncated_archive_is_rejected(self) -> None:
        broken = self.folder / "truncated.lbrs"
        broken.write_bytes(self.source.read_bytes()[:-1])
        result = self.run_cli("inspect", str(broken))
        self.assertNotEqual(result.returncode, 0)

    def test_nonexistent_path_has_diagnostic(self) -> None:
        result = self.run_cli("inspect", str(self.folder / "missing.lbrs"))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("missing-file", result.stderr)

    def test_csv_import_cannot_promote_authority(self) -> None:
        destination = self.folder / "summary.csv"
        self.assertEqual(self.run_cli("csv", str(self.source),
                                      "--consent", "--out", str(destination)).returncode, 0)
        result = self.run_cli("inspect", str(destination))
        self.assertNotEqual(result.returncode, 0)
        self.assertNotIn("sourceOnly\":false", result.stdout)

    def test_cli_never_creates_sidecar_automatically(self) -> None:
        before = {p.name for p in self.folder.iterdir()}
        for operation in ("inspect", "quality", "events", "search", "heatmap", "traffic"):
            result = self.run_cli(operation, str(self.source))
            self.assertEqual(result.returncode, 0, result.stderr)
        after = {p.name for p in self.folder.iterdir()}
        self.assertEqual(before, after)

    def test_consentless_inspection_does_not_include_raw_actor_ids(self) -> None:
        inspect = self.run_cli("inspect", str(self.source))
        self.assertEqual(inspect.returncode, 0)
        for car in json.loads(inspect.stdout)["actors"]:
            self.assertNotIn("actorId", car)
        private = self.run_cli("inspect", str(self.source),
                               "--consent", "--private", "--actor")
        self.assertEqual(private.returncode, 0)
        for car in json.loads(private.stdout)["actors"]:
            self.assertIn("actorId", car)


    def test_digest_is_stable_but_not_source_authentication(self) -> None:
        left = self.run_cli("digest", str(self.source))
        right = self.run_cli("digest", str(self.source))
        self.assertEqual(left.returncode, 0, left.stderr)
        self.assertEqual(left.stdout, right.stdout)
        value = json.loads(left.stdout)
        self.assertTrue(value["valid"])
        self.assertEqual(value["frames"], 40)
        self.assertEqual(len(value["sha256"]), 64)
        self.assertFalse(value["nativeAuthenticated"])
        self.assertFalse(value["raceAuthority"])

    def test_braking_episodes_are_bounded_and_never_official(self) -> None:
        result = self.run_cli("brakes", str(self.source), "--slot", "0")
        self.assertEqual(result.returncode, 0, result.stderr)
        value = json.loads(result.stdout)
        self.assertTrue(value["valid"])
        self.assertEqual(value["slot"], 0)
        self.assertLessEqual(value["episodes"], 96)
        self.assertFalse(value["officialBrakingZones"])
        for zone in value["zones"]:
            self.assertLess(zone["firstSourceFrame"], zone["lastSourceFrame"])
            self.assertGreater(zone["durationSeconds"], 0)
            self.assertNotIn("actorId", zone)

    def test_racing_line_distinguishes_reference_from_road(self) -> None:
        result = self.run_cli("line", str(self.source))
        self.assertEqual(result.returncode, 0, result.stderr)
        value = json.loads(result.stdout)
        self.assertTrue(value["valid"])
        self.assertEqual(value["sourceSamples"], 40)
        self.assertFalse(value["officialTrackLimits"])
        self.assertLessEqual(len(value["cells"]), 96)
        for row in value["cells"]:
            self.assertNotIn("position", row)
            self.assertNotIn("actorId", row)

    def test_six_car_margins_are_all_fifteen_pairs(self) -> None:
        result = self.run_cli("margins", str(self.source))
        self.assertEqual(result.returncode, 0, result.stderr)
        value = json.loads(result.stdout)
        self.assertTrue(value["valid"])
        self.assertEqual(len(value["pairs"]), 15)
        self.assertFalse(value["collisionVerdict"])
        self.assertFalse(value["officialRanking"])
        pairs = {(r["firstSlot"], r["secondSlot"]) for r in value["pairs"]}
        self.assertEqual(len(pairs), 15)
        self.assertEqual(pairs, {(i, j) for i in range(6) for j in range(i+1, 6)})

    def test_input_balance_is_derived_from_source(self) -> None:
        result = self.run_cli("inputs", str(self.source), "--slot", "2")
        self.assertEqual(result.returncode, 0, result.stderr)
        value = json.loads(result.stdout)
        self.assertTrue(value["valid"])
        self.assertEqual(value["slot"], 2)
        self.assertEqual(len(value["modes"]), 6)
        self.assertFalse(value["driverPenalty"])
        self.assertAlmostEqual(sum(item["share"] for item in value["modes"]), 1.0, places=4)
        self.assertGreater(value["seconds"], 0)

    def test_insights_sorted_by_priority(self) -> None:
        result = self.run_cli("insights", str(self.source), "--slot", "1")
        self.assertEqual(result.returncode, 0, result.stderr)
        value = json.loads(result.stdout)
        self.assertTrue(value["valid"])
        self.assertFalse(value["officialResult"])
        self.assertLessEqual(value["count"], 10)
        self.assertEqual(value["count"], len(value["cards"]))
        self.assertEqual([c["priority"] for c in value["cards"]],
                         sorted([c["priority"] for c in value["cards"]], reverse=True))
        for card in value["cards"]:
            self.assertIn("detail", card)
            self.assertNotIn("actorId", card)

    def test_quantiles_sorted_and_source_only(self) -> None:
        result = self.run_cli("quantiles", str(self.source), "--slot", "4")
        self.assertEqual(result.returncode, 0, result.stderr)
        value = json.loads(result.stdout)
        self.assertTrue(value["valid"])
        self.assertEqual(value["samples"], 40)
        self.assertFalse(value["officialLeaderboard"])
        keys = ["min", "p05", "p25", "median", "p75", "p95", "max"]
        values = [value[key] for key in keys]
        self.assertEqual(values, sorted(values))
        self.assertLessEqual(value["min"], value["mean"])
        self.assertLessEqual(value["mean"], value["max"])

    def test_new_analysis_operations_do_not_create_files(self) -> None:
        before = {p.name for p in self.folder.iterdir()}
        for operation in ("digest", "brakes", "line", "margins", "inputs", "insights", "quantiles"):
            with self.subTest(operation=operation):
                result = self.run_cli(operation, str(self.source))
                self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(before, {p.name for p in self.folder.iterdir()})

    def test_new_analysis_rejects_invalid_source(self) -> None:
        corrupt = self.folder / "damaged.lbrs"
        content = bytearray(self.source.read_bytes())
        content[60] ^= 0x3f
        corrupt.write_bytes(content)
        for operation in ("digest", "brakes", "line", "margins", "inputs", "insights", "quantiles"):
            with self.subTest(operation=operation):
                result = self.run_cli(operation, str(corrupt))
                self.assertNotEqual(result.returncode, 0)
                self.assertEqual(result.stdout, "")

    def test_new_analysis_validates_user_ranges(self) -> None:
        for operation in ("brakes", "line", "margins", "inputs", "quantiles"):
            result = self.run_cli(operation, str(self.source),
                                  "--start", "0.5", "--end", "1.5")
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertTrue(json.loads(result.stdout)["valid"])
            invalid = self.run_cli(operation, str(self.source),
                                   "--start", "1.5", "--end", "0.5")
            self.assertNotEqual(invalid.returncode, 0)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--inspector", required=True, type=Path)
    parser.add_argument("--fixture", required=True, type=Path)
    args = parser.parse_args()
    ReplayStudioCliTests.inspector = args.inspector.resolve()
    ReplayStudioCliTests.fixture = args.fixture.resolve()
    unittest.main(argv=[__file__], exit=False, verbosity=2)


if __name__ == "__main__":
    main()
