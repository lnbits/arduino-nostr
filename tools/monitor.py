"""Capture only lab counters and reset reasons. Avoid raw events or local configuration."""

import sys
import time
import serial

with serial.Serial(sys.argv[1], 115200, timeout=1) as port:
    if "--reset" in sys.argv:
        port.dtr = False
        port.rts = True
        time.sleep(0.1)
        port.rts = False
    until = time.monotonic() + int(sys.argv[2])
    started = previous = None
    while time.monotonic() < until:
        line = port.readline(4096).decode("ascii", "ignore").strip()
        if line.startswith(
            (
                "LAB,",
                "Guru Meditation",
                "Backtrace:",
                "rst:",
                "abort()",
                "assert failed",
                "E (",
                "TEST,",
            )
        ):
            now = time.monotonic()
            if line.startswith("TEST,start,"):
                started = previous = now
                print(f"HOST,start,{time.time():.3f}", flush=True)
            if started is not None and line.startswith("LAB,"):
                if now - previous > 10:
                    print(f"HOST,gap,{now-previous:.3f}", flush=True)
                previous = now
            print(line[:220], flush=True)
            if line.startswith("LAB,") and line.split(",")[2:3] in (
                ["Checks passed"],
                ["Check failed"],
            ):
                if started is not None:
                    print(
                        f"HOST,finish,{time.time():.3f},{now-started:.3f}", flush=True
                    )
                break
