"""Write one-minute memory readings and an SVG for a validated soak capture."""

import argparse
import csv
import math
from pathlib import Path
from statistics import median
from capture import validate


def readings(stream, checkpoint=False, passed=True):
    start = None
    buckets = []
    signal = {}
    for row in csv.reader(stream):
        if row[:2] == ["TEST", "start"]:
            start = int(row[2])
            minutes = 360 if checkpoint else int(row[3]) // 60
            buckets = [[] for _ in range(minutes)]
        elif row[:2] == ["TEST", "rssi"]:
            signal[int(row[2])] = int(row[3])
        elif start is not None and row[:1] == ["LAB"]:
            # Bin by device time, not sample count. Include the closing sample
            # in the last minute even if it was a few milliseconds late.
            elapsed = int(row[1]) - start
            if elapsed >= 0:
                buckets[min(elapsed // 60000, len(buckets) - 1)].append(row)
    for minute, samples in enumerate(buckets, 1):
        if not samples:
            raise ValueError(f"Missing minute {minute}")
        last = samples[-1]

        def column(index):
            return [int(r[index]) for r in samples]

        yield {
            "minute": minute,
            "samples": len(samples),
            "free_internal_median_B": median(column(6)),
            "largest_block_median_B": median(column(8)),
            "largest_block_min_B": min(column(8)),
            "free_psram_median_B": median(column(9)),
            "stack_margin_min_B": min(column(10)),
            "verified_total": int(last[4]),
            "confirmed_total": int(last[14]),
            "expected_total": int(last[15]),
            "expected_drops_total": int(last[13]),
            "rssi_dBm": signal.get(minute, ""),
            "errors_total": int(last[5]),
            "qualification": "passed" if passed else "failed",
        }


def chart(rows, profile):
    title = "ESP32 · Standard" if profile == "standard" else "ESP32-S3 · PSRAM"
    status = rows[-1]["qualification"]
    status_color = "#a62713" if status == "failed" else "#006c5e"
    hours = len(rows) // 60
    keys = ["free_internal_median_B", "largest_block_median_B", "largest_block_min_B"]
    labels = ["Free heap, median", "Largest block, median", "Largest block, minimum"]
    colors = ["#006c5e", "#3559ae", "#ac510e"]
    top = max(64, 32 * math.ceil(max(r[k] for r in rows for k in keys) / 32768))

    def y(kib):
        return 259 - kib / top * 180

    out = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="720" height="309" viewBox="0 0 720 309" role="img">',
        f"<title>{title} internal memory over {hours} hours · Qualification {status}</title>",
        "<desc>Minute medians for free internal memory and the largest available block. "
        "The lower line records each minute's smallest sampled largest block. "
        "The dashed line marks the 16 KiB requirement.</desc>",
        '<rect width="720" height="309" fill="#f7f9fa" rx="10"/>',
        '<g font-family="system-ui, sans-serif" fill="#203237" font-size="13">',
        f'<text x="18" y="26" font-size="16" font-weight="600">{title} · Internal memory (KiB)</text>',
        f'<text x="698" y="26" text-anchor="end" font-weight="600" fill="{status_color}">Qualification {status}</text>',
    ]
    for i, label in enumerate(labels):
        x = [18, 212, 448][i]
        out.append(f'<path d="M{x} 50h23" stroke="{colors[i]}" stroke-width="3"/>')
        out.append(f'<text x="{x+30}" y="54">{label}</text>')
    for kib in range(0, top + 1, 32):
        yy = y(kib)
        out.append(f'<path d="M51 {yy}h648" stroke="#d4dedf"/>')
        out.append(f'<text x="42" y="{yy+4}" text-anchor="end">{kib}</text>')
    for hour in range(0, hours + 1, max(1, hours // 6)):
        x = 51 + 648 * hour / hours
        out.append(f'<text x="{x}" y="279" text-anchor="middle">{hour}</text>')
    out.append('<text x="375" y="300" text-anchor="middle">Elapsed hours</text>')
    out.append(f'<path d="M51 {y(16)}h648" stroke="#646f75" stroke-dasharray="5 4"/>')
    out.append(f'<text x="42" y="{y(16)+4}" text-anchor="end" fill="#646f75">16</text>')
    # Draw minimum first so a shared value does not obscure the median.
    for i in [2, 1, 0]:
        coords = " ".join(
            f'{51 + (r["minute"] - 0.5) * 648 / len(rows):.2f},{y(r[keys[i]] / 1024):.2f}'
            for r in rows
        )
        out.append(
            f'<polyline fill="none" stroke="{colors[i]}" stroke-width="1.6" points="{coords}"/>'
        )
    return "\n".join(out + ["</g></svg>", ""])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("--profile", choices=["standard", "psram"], required=True)
    parser.add_argument("--output", type=Path, required=True, help="Output directory")
    parser.add_argument(
        "--checkpoint", action="store_true", help="Use the six-hour host checkpoint"
    )
    parser.add_argument(
        "--include-failed",
        action="store_true",
        help="Label complete failed runs in both outputs",
    )
    args = parser.parse_args()
    try:
        passed = validate(
            args.capture, args.profile, args.checkpoint, args.include_failed
        )
    except ValueError as error:
        raise SystemExit(str(error))
    with args.capture.open() as stream:
        rows = list(readings(stream, args.checkpoint, passed))
    args.output.mkdir(parents=True, exist_ok=True)
    prefix = "soak-standard" if args.profile == "standard" else "soak-s3"
    # A distinct suffix prevents accidentally overwriting the input capture.
    with (args.output / (prefix + "-minutes.csv")).open("w", newline="") as out:
        writer = csv.DictWriter(out, fieldnames=rows[0].keys(), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    (args.output / (prefix + ".svg")).write_text(chart(rows, args.profile))
