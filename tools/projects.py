"""Build the Arduino ZIP and independent PlatformIO projects for the Pages site."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

root = Path(__file__).resolve().parents[1]
downloads = root / "gh-pages/downloads"
version = json.loads((root / "library.json").read_text())["version"]
arduino = f"Nostr-{version}.zip"


def config(name):
    default = "lilygo-t-display-s3" if name == "LilyGoTDisplay" else "esp32dev"
    ini = f"""[platformio]
default_envs = {default}

[env]
platform = platformio/espressif32@6.12.0
framework = arduino
monitor_speed = 115200
"""
    if name == "LegacyNip04":
        ini += "build_flags = -DNOSTR_ENABLE_NIP04\n"
    if name != "LilyGoTDisplay":
        ini += "\n[env:esp32dev]\nboard = esp32dev\n"
    ini += """
[env:lilygo-t-display-s3]
board = lilygo-t-display-s3
board_upload.after_reset = watchdog_reset
build_flags = -DBOARD_HAS_PSRAM
"""
    if name == "LegacyNip04":
        ini += "    -DNOSTR_ENABLE_NIP04\n"
    if name == "LilyGoTDisplay":
        ini += "lib_deps = moononournation/GFX Library for Arduino@1.4.7\n"
    return ini


def build():
    subprocess.run([sys.executable, root / "tools/package.py"], check=True)
    downloads.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(root / "build" / arduino, downloads / arduino)
    with ZipFile(downloads / arduino) as source:
        library = {
            "lib/" + path: source.read(path)
            for path in source.namelist()
            if path.startswith("Nostr/src/")
            or path
            in ("Nostr/LICENSE", "Nostr/library.properties", "Nostr/library.json")
        }
        for ino in sorted((root / "examples").glob("*/*.ino")):
            name = ino.stem
            code = source.read(f"Nostr/examples/{name}/{name}.ino")
            keys = (
                "Use a disposable private key for `testSecretHex`."
                if b"testSecretHex" in code
                else "This sketch needs no private key."
            )
            contents = {
                **library,
                "platformio.ini": config(name),
                "src/main.cpp": b"#include <Arduino.h>\n" + code,
                "README.md": f"""# {name}

Open this folder in PlatformIO. It includes Nostr {version} in `lib/Nostr`.

1. Set `ssid` and `password` in `src/main.cpp`. {keys} Keep your configured copy private.
2. Check the [settings for {name}](https://lnbits.github.io/arduino-nostr/examples.html#{name.lower()}) and select your board in `platformio.ini`.
3. Build with `pio run`. Find the board with `pio device list` and upload with `pio run -t upload --upload-port PORT`, replacing `PORT` with that port.
4. Open Serial Monitor at 115200 baud.

""",
            }
            output = downloads / f"{name}-PlatformIO.zip"
            with ZipFile(output, "w") as dest:
                for path, data in sorted(contents.items()):
                    entry = ZipInfo(f"{name}/{path}")
                    entry.create_system = 3
                    entry.external_attr = 0o100644 << 16
                    dest.writestr(entry, data, compress_type=ZIP_DEFLATED)
            with ZipFile(output) as built:
                if built.testzip() is not None:
                    raise SystemExit(f"Checksum failure for {output.name}")
            print(output.name)


def compile_projects(board):
    # Build from the actual user download, independently of the checkout's src/.
    tmp = root / ".local"
    tmp.mkdir(exist_ok=True)
    for ino in sorted((root / "examples").glob("*/*.ino")):
        if ino.stem == "LilyGoTDisplay" and board == "esp32dev":
            continue
        archive = downloads / f"{ino.stem}-PlatformIO.zip"
        with tempfile.TemporaryDirectory(dir=tmp) as work:
            with ZipFile(archive) as zipped:
                zipped.extractall(work)
            subprocess.run(
                [os.environ.get("PIO", "pio"), "run", "-e", board, "-j", "6"],
                cwd=Path(work) / ino.stem,
                check=True,
            )
            print("Passed", ino.stem, board, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compile", choices=("lilygo-t-display-s3", "esp32dev"))
    args = parser.parse_args()
    build()
    if args.compile:
        compile_projects(args.compile)
