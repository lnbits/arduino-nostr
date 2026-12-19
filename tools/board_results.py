"""Validate both board captures and export only measured counters for the offline display."""

import argparse
import csv
from pathlib import Path
from capture import validate


def summary(path, profile, checkpoint, include_failed=False):
    passed = validate(path, profile, checkpoint, include_failed)
    with path.open() as stream:
        rows = list(csv.reader(stream))
    start = next(r for r in rows if r[:2] == ["TEST", "start"])
    seconds = 21600 if checkpoint else int(start[3])
    samples = [r for r in rows if r[:1] == ["LAB"]]
    final = samples[-1]
    signals = [int(r[3]) for r in rows if r[:2] == ["TEST", "rssi"]]
    times = [int(r[4]) for r in rows if r[:2] == ["TEST", "recovered"]]
    return [
        seconds // 3600,
        int(final[3]),
        int(final[4]),
        int(final[14]),
        int(final[12]),
        int(final[13]),
        int(final[5]),
        len(times),
        min(int(r[7]) for r in samples),
        min(int(r[8]) for r in samples),
        int(final[9]) // 1024,
        min(int(r[10]) for r in samples),
        int(final[11]),
        max(times, default=0),
        signals[-1] if signals else 0,
        int(passed),
        int(final[15]),
    ]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--standard", type=Path, required=True)
    parser.add_argument("--s3", type=Path, required=True)
    parser.add_argument("--checkpoint", action="store_true")
    parser.add_argument(
        "--include-failed",
        action="store_true",
        help="Label complete failed runs on the display",
    )
    args = parser.parse_args()
    try:
        results = [
            summary(args.s3, "psram", args.checkpoint, args.include_failed),
            summary(args.standard, "standard", args.checkpoint, args.include_failed),
        ]
    except ValueError as error:
        raise SystemExit(str(error))
    output = Path(__file__).resolve().parents[1] / ".local" / "soak_results.h"
    output.parent.mkdir(exist_ok=True)
    output.write_text(
        "static const Summary results[] = {\n"
        + "".join("    {" + ", ".join(map(str, r)) + "},\n" for r in results)
        + "};\n"
    )
    print("Wrote", output.name)
