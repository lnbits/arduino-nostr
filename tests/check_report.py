"""Test the host validator only. Synthetic rows never count as board evidence."""

import csv
from io import BytesIO
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
from xml.etree import ElementTree

root = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(root / "tools"))
import board_results
import checkpoint

short = (root / "docs/results/qualification-s3.csv").read_text()


def evaluate(data, profile="psram", release=False, checkpoint=False):
    with tempfile.TemporaryDirectory() as directory:
        file = Path(directory) / "synthetic.csv"
        file.write_text(data)
        cmd = [
            sys.executable,
            str(root / "tools/report.py"),
            str(file),
            "--profile",
            profile,
        ]
        if release:
            cmd.append("--release")
        if checkpoint:
            cmd.append("--checkpoint")
        return subprocess.run(cmd, capture_output=True, text=True)


def long_fixture(leak=False, stopped=False, duration=86400):
    # One sample every five seconds. Test the window logic independently of sample frequency.
    data = [
        "LAB,0,Setup,0,0,0,88000,85000,56000,0,6000,1,0,0,0,0",
        "TEST,rx_pool,8192,0,0",
        "TEST,overlap,8192,1",
        "TEST,private_limit,1000,5000,8192",
        f"TEST,start,1000,{duration},0",
    ]
    data.append("HOST,start,1000")
    for second in range(0, duration + 1, 5):
        if second % 600 == 25:
            number = second // 600 + 1
            data.append(f"TEST,recovered,{number},{number%2},1200")
        free = 60000 if leak and second > 85000 else 88000
        events = second // 10
        ack = (min(second, 40000) if stopped else second) // 30
        final = second == duration
        if final:
            data.append(
                f"TEST,final,1,{events//2},{events//2},0,1,1,1,{ack-2},{ack},{ack}"
            )
        status = "Checks passed" if final else "Verifying events"
        data.append(
            f"LAB,{second*1000+1000},{status},2,{events},0,{free},50000,45000,0,6000,10,8192,1,{ack},{ack}"
        )
    data.append(f"HOST,finish,{1000+duration},{duration}")
    return "\n".join(data)


def checkpoint_fixture():
    trace = long_fixture(duration=21600).splitlines()
    trace[4] = "TEST,start,1000,86400,0"
    trace[5:5] = ["TEST,schedule,600,60000", "TEST,inbound,1"]
    trace[-3] = "TEST,minute,360,1080,1080,0,300,300,12,1,1"
    trace[-2] = (
        trace[-2]
        .replace("Checks passed", "Verifying events")
        .replace(",8192,1,720,720", ",8192,2,720,720")
    )
    trace[-1] = "HOST,checkpoint,22600.1,21601000,300,300"
    return "\n".join(trace)


class ReportTests(unittest.TestCase):
    @patch("builtins.print")
    def test_live_observer(self, _print):
        # The final send can still be in progress when the clocks reach six hours.
        # Keep every byte through the first settled sample, excluding later rows.
        prefix = (
            b"HOST,start,1000\nTEST,start,1000,86400,0\n"
            b"LAB,21601000,Inbox switch,2,42,0,64000,56000,40000,0,6000,70,8192,1,5,6\n"
            b"LAB,21602000,Verifying events,2,43,0,64000,56000,40000,0,6000,70,8192,1,6,6\n"
        )
        with tempfile.TemporaryDirectory() as tmp:
            relay = Path(tmp) / "relay.log"
            out = Path(tmp) / "capture.csv"
            relay.write_text(
                "1970-01-01T00:16:39Z private copy /standard/inbox false\n"
                "1970-01-01T00:16:41Z private copy /standard/inbox true\n"
                "1970-01-01T00:16:42Z private copy /psram/0 true\n"
                "1970-01-01T06:16:40Z private copy /standard/0 true\n"
                "1970-01-01T06:16:42Z private copy /standard/0 true\n"
            )

            def observe(*times):
                with patch.object(checkpoint.time, "time", side_effect=times):
                    checkpoint.observe(
                        BytesIO(prefix + b"later\n"), relay, "standard", out
                    )

            with self.assertRaisesRegex(ValueError, "before"):
                observe(22600)
            with self.assertRaisesRegex(ValueError, "15 seconds"):
                observe(1000, 1000, 22600, 22616)
            self.assertFalse(out.exists())
            observe(1000, 1000, 22600, 22601)
            self.assertEqual(
                out.read_bytes(), prefix + b"HOST,checkpoint,22601.000,21602000,1,1\n"
            )
            with self.assertRaises(FileExistsError):
                observe(1000, 1000, 22600, 22601)
            failed = Path(tmp) / "failed.csv"
            with patch.object(checkpoint.time, "time", side_effect=[1000, 1000, 22600]):
                with self.assertRaisesRegex(ValueError, "recorded device error"):
                    checkpoint.observe(BytesIO(prefix), relay, "standard", failed, True)
            with patch.object(checkpoint.time, "time", side_effect=[1000, 1000, 22600]):
                checkpoint.observe(
                    BytesIO(prefix.replace(b",42,0,", b",42,1,")),
                    relay,
                    "standard",
                    failed,
                    True,
                )
            self.assertIn(
                "HOST,failed-checkpoint,22600.000,21601000,1,1", failed.read_text()
            )
            relay.write_text("1970-01-01T00:16:41Z private copy /standard/0 false\n")
            with self.assertRaisesRegex(ValueError, "Unverified"):
                observe(1000, 1000, 22600, 22601)

    def test_report_screen(self):
        with tempfile.TemporaryDirectory() as tmp:
            capture = Path(tmp) / "capture.csv"
            trace = checkpoint_fixture().replace(
                "TEST,minute,360", "TEST,rssi,360,-55\nTEST,minute,360"
            )
            capture.write_text(trace)
            self.assertEqual(
                board_results.summary(capture, "standard", True),
                [
                    6,
                    2,
                    2160,
                    720,
                    8192,
                    2,
                    0,
                    36,
                    50000,
                    45000,
                    0,
                    6000,
                    10,
                    1200,
                    -55,
                    1,
                    720,
                ],
            )
            capture.write_text(trace.replace(",720,720", ",719,720"))
            with self.assertRaisesRegex(ValueError, "publish receipts"):
                board_results.summary(capture, "standard", True)
            with self.assertRaisesRegex(ValueError, "publish receipts"):
                board_results.summary(capture, "standard", True, True)

    @patch("sys.stderr")
    def test_failed_diagnostic(self, _stderr):
        trace = (
            checkpoint_fixture()
            .replace("TEST,minute,360", "TEST,failure,7\nTEST,minute,360")
            .replace(",2160,0,88000", ",2160,1,88000")
        )
        result = evaluate(trace, "standard", True, True)
        self.assertEqual(result.returncode, 3)
        self.assertIn("unexpected errors", result.stderr)
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            capture = out / "input.csv"
            capture.write_text(trace)
            cmd = [
                sys.executable,
                root / "tools/trends.py",
                capture,
                "--profile",
                "standard",
                "--output",
                out,
                "--checkpoint",
            ]
            self.assertNotEqual(subprocess.run(cmd, capture_output=True).returncode, 0)
            self.assertFalse((out / "soak-standard.svg").exists())
            with self.assertRaisesRegex(ValueError, "unexpected errors"):
                board_results.summary(capture, "standard", True)
            screen = board_results.summary(capture, "standard", True, True)
            self.assertEqual(screen[6], 1)
            self.assertEqual(screen[-2], 0)
            subprocess.run(cmd + ["--include-failed"], capture_output=True, check=True)
            with (out / "soak-standard-minutes.csv").open() as stream:
                rows = list(csv.DictReader(stream))
            self.assertTrue(all(r["qualification"] == "failed" for r in rows))
            self.assertEqual(rows[-1]["errors_total"], "1")
            self.assertIn(
                "Qualification failed", (out / "soak-standard.svg").read_text()
            )
            capture.write_text(trace.replace("HOST,checkpoint", "HOST,missing"))
            with self.assertRaisesRegex(ValueError, "host checkpoint"):
                board_results.summary(capture, "standard", True, True)
            result = subprocess.run(cmd + ["--include-failed"], capture_output=True)
            self.assertNotEqual(result.returncode, 0)

    def test_lost_private_receipt(self):
        trace = checkpoint_fixture().replace(
            "HOST,checkpoint", "HOST,failed-checkpoint"
        )
        self.assertEqual(evaluate(trace, "standard", True, True).returncode, 1)
        trace = (
            trace.replace("TEST,minute,360", "TEST,delivery,3\nTEST,minute,360")
            .replace(",2160,0,88000", ",2160,1,88000")
            .replace(",720,720", ",719,720")
            .replace("21601000,Verifying events", "21601000,Inbox switch")
            .replace(",0,300,300,12", ",0,299,300,12")
            .replace("21601000,300,300", "21601000,300,299")
        )
        failure = evaluate(trace, "standard", True, True)
        self.assertEqual(failure.returncode, 3, failure.stderr)
        for reason in (
            "explicitly failed checkpoint",
            "unfinished workload",
            "publish receipts",
            "unequal private copies",
        ):
            self.assertIn(reason, failure.stderr)
        incomplete = trace.replace("TEST,delivery,3\n", "")
        self.assertEqual(evaluate(incomplete, "standard", True, True).returncode, 1)
        partial = trace.replace(
            "HOST,failed-checkpoint,22600", "HOST,failed-checkpoint,22599"
        )
        self.assertEqual(evaluate(partial, "standard", True, True).returncode, 1)

    def test_six_hours(self):
        result = evaluate(long_fixture(duration=21600), "standard", True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("6-hour candidate passed", result.stdout)
        trace = checkpoint_fixture()
        self.assertNotEqual(evaluate(trace, "standard", True).returncode, 0)
        result = evaluate(trace, "standard", True, True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("6-hour host checkpoint passed", result.stdout)
        for original, replacement in (
            ("22600.1", "22599.9"),
            ("21601000", "21600999"),
            ("TEST,minute,360", "TEST,minute,359"),
            ("TEST,recovered,36,", "TEST,missing,36,"),
            ("TEST,inbound,1", "TEST,inbound,2"),
            ("HOST,checkpoint", "HOST,finish"),
            ("21601000,300,300", "21601000,300,299"),
            (",720,720", ",719,720"),
            ("TEST,minute", "HOST,gap,12\nTEST,minute"),
        ):
            trial = evaluate(
                trace.replace(original, replacement), "standard", True, True
            )
            self.assertNotEqual(trial.returncode, 0, original)

    def test_minute_export(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            capture = out / "input.csv"
            cmd = [
                sys.executable,
                root / "tools/trends.py",
                capture,
                "--profile",
                "standard",
                "--output",
                out,
            ]
            capture.write_text(short)
            self.assertNotEqual(subprocess.run(cmd, capture_output=True).returncode, 0)
            self.assertFalse((out / "soak-standard.svg").exists())
            trace = long_fixture().replace(",50000,45000,0,", ",50000,30000,0,", 1)
            capture.write_text(trace + "\nTEST,rssi,1,-50\n")
            result = subprocess.run(cmd, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            with (out / "soak-standard-minutes.csv").open() as f:
                rows = list(csv.DictReader(f))
            self.assertEqual(len(rows), 1440)
            self.assertEqual(rows[0]["largest_block_min_B"], "30000")
            self.assertEqual(float(rows[0]["largest_block_median_B"]), 45000)
            self.assertEqual(rows[0]["rssi_dBm"], "-50")
            self.assertEqual(rows[1]["rssi_dBm"], "")
            self.assertEqual(rows[-1]["verified_total"], "8640")
            svg = ElementTree.parse(out / "soak-standard.svg")
            self.assertEqual(len(svg.findall(".//{*}polyline")), 3)
            capture.write_text(checkpoint_fixture())
            result = subprocess.run(
                cmd + ["--checkpoint"], capture_output=True, text=True
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            with (out / "soak-standard-minutes.csv").open() as f:
                self.assertEqual(len(list(csv.DictReader(f))), 360)
            self.assertIn("over 6 hours", (out / "soak-standard.svg").read_text())

    def test_s3_lost_ack_capture(self):
        # Deliberate loss in the two-minute on-board regression must remain
        # visible even though both later failovers and more sends completed.
        data = (root / "docs/results/lost-ack-s3.csv").read_text()
        result = evaluate(data)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("publish receipts", result.stderr)
        self.assertIn("firmware check failed", result.stderr)
        self.assertNotIn("missing or slow failover", result.stderr)
        self.assertEqual(data.count("TEST,delivery,3\n"), 1)
        self.assertLess(data.index("TEST,delivery,3"), data.index("TEST,recovered,1,"))
        self.assertIn("TEST,recovered,2,0,", data)
        self.assertIn("TEST,final,0,35,34,28,1,12,11,17,40,41", data)

    def test_short(self):
        trial = evaluate(short)
        self.assertEqual(trial.returncode, 0, trial.stderr)
        self.assertIn(
            "less than 6 continuous hours", evaluate(short, release=True).stderr
        )
        self.assertIn("wrong memory profile", evaluate(short, "standard").stderr)
        self.assertNotEqual(evaluate(short + short).returncode, 0)

    def test_missing_data(self):
        self.assertNotEqual(evaluate(short.split("TEST,final,")[0]).returncode, 0)
        self.assertIn(
            "board reset",
            evaluate(short.replace("TEST,final,", "rst:0x1\nTEST,final,")).stderr,
        )
        self.assertIn(
            "telemetry gap", evaluate(short.replace("LAB,", "LAB,99999", 1)).stderr
        )

    def test_candidate_preflight(self):
        for board, profile in (("s3", "psram"), ("standard", "standard")):
            latest = (root / f"docs/results/slots-{board}.csv").read_text()
            actual = evaluate(latest, profile)
            self.assertEqual(actual.returncode, 0, actual.stderr)
            self.assertIn(
                "cache benchmark",
                evaluate(
                    latest.replace("TEST,crypto_us,1,7,", "TEST,omitted,1,7,"), profile
                ).stderr,
            )
            for name in ("reuse", "compact", "candidate"):
                data = (root / f"docs/results/{name}-{board}.csv").read_text()
                result = evaluate(data, profile)
                self.assertEqual(result.returncode, 0, result.stderr)
            missing = latest.replace("TEST,recovered,2,", "TEST,omitted,2,")
            self.assertIn("missing or slow failover", evaluate(missing, profile).stderr)
        for name, profile in (
            ("short-hold-s3", "psram"),
            ("early-close-standard", "standard"),
            ("retry-delay-standard", "standard"),
            ("delayed-receipt-s3", "psram"),
            ("backlog-s3", "psram"),
            ("weak-signal-s3", "psram"),
            ("throttled-s3", "psram"),
            ("burst-s3", "psram"),
            ("sizing-standard", "standard"),
            ("rejoin-standard", "standard"),
            ("offline-standard", "standard"),
            ("offline-s3", "psram"),
            ("stall-s3", "psram"),
            ("fragmentation-standard", "standard"),
        ):
            data = (root / f"docs/results/{name}.csv").read_text()
            self.assertNotEqual(evaluate(data, profile).returncode, 0)

    def test_single_low_block(self):
        # One transient dip failed the earlier board even with ample total heap.
        trace = long_fixture()
        marker = ",50000,45000,0,6000,"
        self.assertIn(marker, trace)
        for size, passed in ((16384, True), (16372, False)):
            sample = trace.replace(marker, f",50000,{size},0,6000,", 1)
            result = evaluate(sample, "standard", True)
            self.assertEqual(result.returncode == 0, passed, result.stderr)
            if not passed:
                self.assertIn("internal memory margin", result.stderr)

    def test_release_windows(self):
        passed = evaluate(long_fixture(), "standard", True)
        self.assertEqual(passed.returncode, 0, passed.stderr)
        for original, replacement, label in (
            ("TEST,overlap,8192,1", "TEST,overlap,8192,0", "simultaneous receive"),
            ("TEST,rx_pool,8192", "TEST,rx_pool,512", "receive reservation"),
            ("TEST,final,1,4320", "TEST,final,1,4321", "final counts"),
            ("TEST,final", "TEST,delivery,3\nTEST,final", "error marker"),
        ):
            result = evaluate(
                long_fixture().replace(original, replacement), "standard", True
            )
            self.assertIn(label, result.stderr)
        self.assertIn(
            "host timing",
            evaluate(
                long_fixture().replace("HOST,finish,87400,86400", ""), "standard", True
            ).stderr,
        )
        self.assertIn(
            "host capture gap",
            evaluate(long_fixture() + "\nHOST,gap,44", "standard", True).stderr,
        )
        self.assertIn(
            "memory loss", evaluate(long_fixture(leak=True), "standard", True).stderr
        )
        self.assertIn(
            "confirmation progress",
            evaluate(long_fixture(stopped=True), "standard", True).stderr,
        )


if __name__ == "__main__":
    unittest.main()
