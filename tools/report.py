"""Validate a single continuous serial capture from qualification.cpp."""

import argparse
import csv
import sys
from pathlib import Path
from statistics import median

parser = argparse.ArgumentParser()
parser.add_argument("capture", type=Path)
parser.add_argument("--profile", choices=["psram", "standard"], required=True)
parser.add_argument(
    "--release",
    action="store_true",
    help="Require at least six continuous hours and release checks",
)
parser.add_argument(
    "--checkpoint",
    action="store_true",
    help="Validate a six-hour observation from a live 24-hour build using tools/checkpoint.py",
)
args = parser.parse_args()
if args.checkpoint and not args.release:
    parser.error("--checkpoint requires --release")
with args.capture.open() as stream:
    lines = list(csv.reader(stream))
samples = [r for r in lines if r[0:1] == ["LAB"]]
if len(samples) < 2 or any(len(r) != 16 for r in samples):
    raise SystemExit("Incomplete serial data")
checks = [r for r in lines if r[:2] == ["TEST", "final"]]
limits = [r for r in lines if r[:2] == ["TEST", "private_limit"]]
starts = [r for r in lines if r[:2] == ["TEST", "start"]]
recoveries = [r for r in lines if r[:2] == ["TEST", "recovered"]]
reservations = [r for r in lines if r[:2] == ["TEST", "rx_pool"]]
overlaps = [r for r in lines if r[:2] == ["TEST", "overlap"]]
benchmarks = [r for r in lines if r[:2] == ["TEST", "crypto_us"]]
schedules = [r for r in lines if r[:2] == ["TEST", "schedule"]]
if len(starts) != 1 or len(starts[0]) != 5:
    raise SystemExit("Missing or repeated timed start")
start, declared, psram = map(int, starts[0][2:])
required = 21600 if args.checkpoint else declared
observations = [
    r for r in lines if r[:2] in (["HOST", "checkpoint"], ["HOST", "failed-checkpoint"])
]
recorded_failure = bool(observations and observations[0][1] == "failed-checkpoint")
if args.checkpoint:
    if (
        declared != 86400
        or len(observations) != 1
        or len(observations[0]) != 6
        or observations[0] != lines[-1]
        or lines[-2] != samples[-1]
        or checks
        or any(r[:2] == ["HOST", "finish"] for r in lines)
    ):
        raise SystemExit("Expected a six-hour host checkpoint on a 24-hour build")
elif observations:
    raise SystemExit("A host checkpoint requires --release --checkpoint")
period = 55 if declared == 120 and schedules else 600
if schedules and schedules != [
    ["TEST", "schedule", str(period), "7000" if period == 55 else "60000"]
]:
    raise SystemExit("Unexpected schedule")
slots = 3 if args.profile == "psram" else 2
cap = 32768 if slots == 3 else 8192
errors = []
failures = []


def check(test, label):
    if not test:
        errors.append(label)


def measure(test, label):
    # A device failure fails qualification. Keep it distinct from invalid
    # evidence so the report screen can label a complete failed run.
    if not test:
        failures.append(label)


def values(i):
    return [int(s[i]) for s in samples]


times = values(1)
duration = (times[-1] - start) / 1000
if recorded_failure:
    # A diagnostic can show the workload stopping after a known error. It can
    # never pass, even if the final counters look healthy again.
    failures.append("explicitly failed checkpoint")
    check(values(5)[-1] > 0, "missing device failure")
    deliveries = [r for r in lines if r[:2] == ["TEST", "delivery"]]
    check(
        all(len(r) == 3 and r[2] in ("1", "2", "3") for r in deliveries)
        and values(14)[-1] + len(deliveries) == values(15)[-1],
        "unaccounted publish receipts",
    )
check(
    times[0] <= start <= times[-1] and duration >= required >= 120,
    "incomplete timed interval",
)
check((psram > 0) == (slots == 3), "wrong memory profile")
if reservations or args.release:
    check(
        len(reservations) == 1
        and len(reservations[0]) == 5
        and int(reservations[0][2]) == (98304 if slots == 3 else 8192),
        "missing or incorrect receive reservation",
    )
if overlaps or args.release:
    check(
        len(overlaps) == 1
        and len(overlaps[0]) == 4
        and lines.index(overlaps[0]) < lines.index(starts[0])
        and int(overlaps[0][2]) >= (98304 if slots == 3 else 8192)
        and (int(overlaps[0][3]) == 0 if slots == 3 else int(overlaps[0][3]) > 0),
        "incomplete simultaneous receive check",
    )
if benchmarks:
    check(
        [r[2:4] for r in benchmarks]
        == [[str(mode), str(i)] for mode in (1, 0) for i in range(16)]
        and all(len(r) == 6 and min(map(int, r[4:])) > 0 for r in benchmarks),
        "incomplete cache benchmark",
    )
if args.checkpoint:
    # The running device has no end marker at six hours. Cross-check the
    # original minute counters against adjacent samples and relay receipts.
    checkpoint = observations[0]
    last_ms, recipient, sender = map(int, checkpoint[3:])
    minute = [r for r in lines if r[:3] == ["TEST", "minute", "360"]]
    if len(minute) != 1 or len(minute[0]) != 11:
        raise SystemExit("Missing or repeated six-hour device counters")
    a, b, c, sent, received, duplicates, oversize, full = map(int, minute[0][3:])
    cut = lines.index(minute[0])
    prior = next((r for r in reversed(lines[:cut]) if r[:1] == ["LAB"]), None)
    after = next((r for r in lines[cut:] if r[:1] == ["LAB"]), None)
    check(
        prior
        and after
        and int(prior[1]) < start + required * 1000 <= int(after[1])
        and last_ms == times[-1]
        and duration <= required + 15
        and schedules
        and int(prior[4]) <= a + b + c <= int(after[4])
        and int(prior[13]) <= oversize + full <= int(after[13])
        and min(a, b) >= 5
        and (c >= 5 if slots == 3 else c == 0)
        and duplicates > 0
        and oversize > 0
        and (full == 0 if slots == 3 else full > 0)
        and [r for r in lines if r[:2] == ["TEST", "inbound"]]
        == [["TEST", "inbound", "1"]]
        and 0 < sent <= sender <= sent + 1
        and 0 < received <= recipient <= received + 1
        and values(14)[-1] > sender + recipient,
        "inconsistent six-hour counters or relay copies",
    )
    measure(samples[-1][2] == "Verifying events", "unfinished workload")
    measure(recipient == sender and sent == received, "unequal private copies")
else:
    check(
        len(checks) == 1
        and len(checks[0]) == 12
        and (checks[0][2], samples[-1][2])
        in (("1", "Checks passed"), ("0", "Check failed")),
        "missing or failed final marker",
    )
    measure(samples[-1][2] == "Checks passed", "firmware check failed")
check(
    len(limits) == 1
    and len(limits[0]) == 5
    and int(limits[0][4]) == cap
    and 0 < int(limits[0][2]) < int(limits[0][3]) <= cap,
    "missing or invalid message-size trial",
)
check(
    all(0 <= b - a <= 10000 for a, b in zip(times, times[1:])), "reset or telemetry gap"
)
# A serial adapter can capture the power-on reset before the first sample.
check(
    not any(
        r
        and r[0].startswith(
            ("rst:", "Guru Meditation", "Backtrace:", "abort()", "assert failed")
        )
        for r in lines[lines.index(samples[0]) :]
    ),
    "board reset",
)
measure(not max(values(5)), "unexpected errors")
measure(
    not any(r[:2] in (["TEST", "failure"], ["TEST", "delivery"]) for r in lines),
    "unexpected error marker",
)
check(max(values(3)) == slots, "relay count")
measure(values(3)[-1] == slots, "incomplete relay pool at finish")
check(max(values(12)) >= (98304 if slots == 3 else 8192), "payload overlap")
timed_gap = max((v for t, v in zip(times, values(11)) if t > start), default=0)
measure(timed_gap <= 2000, "timed polling gap exceeded 2 seconds")
measure(
    len(recoveries) == len(range(25, required - 30, period))
    and all(
        len(r) == 5 and int(r[2]) == n and int(r[3]) == n % 2 and 0 < int(r[4]) <= 15000
        for n, r in enumerate(recoveries, 1)
    ),
    "missing or slow failover",
)
check(
    values(4)[-1] >= 5 * slots and values(13)[-1] > 0,
    "event or oversize fixture missing",
)
if recorded_failure:
    measure(values(14)[-1] == values(15)[-1] > 0, "publish receipts")
else:
    check(values(14)[-1] == values(15)[-1] > 0, "publish receipts")
if len(checks) == 1 and len(checks[0]) == 12:
    first, second, third, incoming, recipient, sender, public, confirmed, expected = (
        map(int, checks[0][3:])
    )
    check(
        first + second + third == values(4)[-1]
        and min(first, second) >= 5
        and (third >= 5 if slots == 3 else third == 0)
        and incoming == 1
        and sender == recipient > 0
        and public > 0
        and public + sender + recipient == confirmed == expected == values(14)[-1],
        "inconsistent final counts",
    )
measure(min(values(7)) >= 32768 and min(values(8)) >= 16384, "internal memory margin")
measure(min(values(10)) >= 2048, "stack margin")
for idx in (4, 5, 12, 13, 14, 15):
    series = values(idx)
    check(all(b >= a for a, b in zip(series, series[1:])), "counter went backwards")
if args.release:
    check(duration >= required >= 21600, "less than 6 continuous hours")
if args.release and duration >= 21600:
    # Independently compare host elapsed time and the board clock. Allow clock drift.
    begin = [r for r in lines if r[:2] == ["HOST", "start"]]
    end = (
        observations
        if args.checkpoint
        else [r for r in lines if r[:2] == ["HOST", "finish"]]
    )
    check(
        len(begin) == len(end) == 1
        and len(begin[0]) == 3
        and (
            required <= float(end[0][2]) - float(begin[0][2]) <= required + 15
            if args.checkpoint
            else len(end[0]) == 4 and abs(float(end[0][3]) - duration) < 60
        )
        and abs(float(end[0][2]) - float(begin[0][2]) - duration) < 60,
        "missing or inconsistent host timing",
    )
    check(not any(r[:2] == ["HOST", "gap"] for r in lines), "host capture gap")
    # Use board time so dropped samples cannot change the reference windows.
    for idx in (6, 8, 9):
        window = values(idx)
        reference = [v for t, v in zip(times, window) if 600000 <= t - start < 1200000]
        final = [v for t, v in zip(times, window) if times[-1] - t <= 600000]
        measure(
            reference and median(final) + 8192 >= median(reference),
            "sustained memory loss",
        )
    for idx in (4, 14):
        series = values(idx)
        last = start
        for t, a, b in zip(times[1:], series, series[1:]):
            if t < start:
                continue
            if t - last > 180000:
                failures.append("no event or confirmation progress")
                break
            if b > a:
                last = t
print(
    "Profile",
    args.profile,
    "seconds",
    duration,
    "events",
    values(4)[-1],
    "confirmed",
    values(14)[-1],
    "expected",
    values(15)[-1],
    "expected drops",
    values(13)[-1],
)
print(
    "Minimum internal",
    min(values(7)),
    "largest free block minimum",
    min(values(8)),
    "stack margin",
    min(values(10)),
    "peak RX",
    max(values(12)),
    "max timed poll gap",
    timed_gap,
    "recoveries",
    len(recoveries),
    "max recovery ms",
    max((int(r[4]) for r in recoveries if len(r) == 5), default=0),
)
if errors or failures:
    print("FAILED " + ", ".join(sorted(set(errors + failures))), file=sys.stderr)
    # Both statuses are failures. Only complete, internally consistent
    # captures may be exported as failed diagnostic reports.
    raise SystemExit(1 if errors else 3)
if args.checkpoint:
    print("6-hour host checkpoint passed (24-hour firmware timer)")
elif args.release:
    print(f"{required / 3600:g}-hour candidate passed")
else:
    print("Short trial passed")
