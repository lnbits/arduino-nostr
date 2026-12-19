"""Record a six-hour host checkpoint for an already running 24-hour board test.

Start before six hours. The original monitor keeps the unmodified USB stream.
The output is its exact prefix and one independently observed HOST row. No
firmware timestamps, counters or TEST,final records are synthesized.
"""

import argparse
from datetime import datetime
from pathlib import Path
import time

TARGET = 6 * 3600


def private_copies(relay, profile, start, end):
    counts = {"inbox": 0, "0": 0}
    for line in relay.read_text().splitlines():
        parts = line.split()
        if len(parts) != 5 or parts[1:3] != ["private", "copy"]:
            continue
        if not parts[3].startswith(f"/{profile}/"):
            continue
        stamp = datetime.fromisoformat(parts[0].replace("Z", "+00:00")).timestamp()
        if start <= stamp <= end:
            if parts[4] != "true":
                raise ValueError("Unverified private copy")
            counts[parts[3].split("/")[-1]] += 1
    return counts["inbox"], counts["0"]


def observe(stream, relay, profile, output, record_failure=False):
    host = start = None
    raw = bytearray()
    last = time.monotonic()
    while True:
        pos = stream.tell()
        line = stream.readline()
        if not line.endswith(b"\n"):
            stream.seek(pos)
            if time.monotonic() - last > 15:
                raise ValueError("USB stream stopped")
            time.sleep(0.1)
            continue
        last = time.monotonic()
        now = time.time()
        raw.extend(line)
        r = line.decode("ascii").strip().split(",")
        if r[:2] == ["HOST", "start"]:
            host = float(r[2])
            if now - host >= TARGET:
                raise ValueError("Start observation before the six-hour deadline")
        if r[:2] == ["TEST", "start"]:
            if host is None or start is not None or int(r[3]) != 86400:
                raise ValueError("Expected one live 24-hour run")
            start = int(r[2])
            print(profile, "observing for a six-hour checkpoint", flush=True)
        if r[:1] != ["LAB"] or start is None:
            continue
        ms = int(r[1])
        if ms - start < TARGET * 1000 or now - host < TARGET:
            continue
        # Only allow time for the pending inbox switch to settle. Retain every
        # preceding row, including any failure or late receipt, for validation.
        if ms - start > (TARGET + 15) * 1000 or now - host > TARGET + 15:
            raise ValueError("No settled six-hour checkpoint within 15 seconds")
        if record_failure:
            if not int(r[5]):
                raise ValueError("A failed checkpoint requires a recorded device error")
        elif r[14] != r[15] or r[2] != "Verifying events":
            continue
        recipient, sender = private_copies(relay, profile, host, now)
        marker = "failed-checkpoint" if record_failure else "checkpoint"
        with output.open("xb") as dst:
            dst.write(raw)
            dst.write(f"HOST,{marker},{now:.3f},{ms},{recipient},{sender}\n".encode())
        print(profile, "saved", output, "elapsed host seconds", round(now - host, 3))
        return


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("--relay", type=Path, required=True)
    parser.add_argument("--profile", choices=["standard", "psram"], required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument(
        "--record-failure",
        action="store_true",
        help="Save a failed device's counters at six hours, even with outstanding work. Always fails qualification.",
    )
    args = parser.parse_args()
    with args.capture.open("rb") as src:
        observe(src, args.relay, args.profile, args.output, args.record_failure)
