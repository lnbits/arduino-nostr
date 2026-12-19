"""Compile each shipped sketch against just the packaged Arduino library."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument("builder", choices=("arduino", "pio"))
parser.add_argument(
    "--standard", action="store_true", help="Final-stage ESP32 compile matrix"
)
args = parser.parse_args()
root = Path(__file__).resolve().parent.parent
tmp = root / ".local"
tmp.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(dir=tmp) as directory:
    project = Path(directory)
    library = project / "lib/Nostr"
    shutil.copytree(root / "src", library / "src")
    for name in ("library.properties", "library.json", "LICENSE"):
        shutil.copy2(root / name, library)
    main = project / "src"
    main.mkdir()
    for source in sorted(root.glob("examples/*/*.ino")):
        display = source.stem == "LilyGoTDisplay"
        if display and args.standard:
            continue
        legacy = source.stem == "LegacyNip04"
        print("Building", source.stem, flush=True)
        if args.builder == "arduino":
            board = "esp32" if args.standard else "lilygo_t_display_s3"
            cmd = [
                "arduino-cli",
                "compile",
                "--jobs",
                "6",
                "-b",
                "esp32:esp32:" + board,
                "--library",
                str(library),
            ]
            if display and os.environ.get("ARDUINO_GFX"):
                cmd += ["--library", os.environ["ARDUINO_GFX"]]
            if legacy:
                cmd += [
                    "--build-property",
                    "compiler.cpp.extra_flags=-DNOSTR_ENABLE_NIP04",
                ]
            cmd += [str(source.parent)]
        else:
            # Compile the .ino as a normal translation unit. Arduino.h is normally pre-included.
            (main / "main.cpp").write_text(
                "#include <Arduino.h>\n" + source.read_text()
            )
            board = "esp32dev" if args.standard else "lilygo-t-display-s3"
            flags = "" if args.standard else "-DBOARD_HAS_PSRAM"
            if legacy:
                flags += " -DNOSTR_ENABLE_NIP04"
            (project / "platformio.ini").write_text(
                "[env:example]\nplatform = platformio/espressif32@6.12.0\nframework = arduino\n"
                f"board = {board}\nbuild_flags = {flags}\n"
                + (
                    "lib_deps = moononournation/GFX Library for Arduino@1.4.7\n"
                    if display
                    else ""
                )
            )
            cmd = [os.environ.get("PIO", "pio"), "run", "-j", "6"]
        subprocess.run(cmd, cwd=project, check=True)
        print("Passed", source.stem, flush=True)
