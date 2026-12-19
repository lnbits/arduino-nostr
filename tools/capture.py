"""Run the strict validator before rendering a board report or memory chart."""

from pathlib import Path
import subprocess
import sys


def validate(path, profile, checkpoint, include_failed=False):
    cmd = [
        sys.executable,
        Path(__file__).with_name("report.py"),
        path,
        "--profile",
        profile,
        "--release",
    ]
    if checkpoint:
        cmd.append("--checkpoint")
    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode == 0:
        return True
    message = f"{profile} report rejected. {result.stderr.strip()}"
    if not include_failed or result.returncode != 3:
        raise ValueError(message)
    print(message, file=sys.stderr)
    return False
