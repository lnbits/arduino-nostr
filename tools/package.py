"""Assemble an installable ZIP without build products, local config or lab firmware."""

import json
import re
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

root = Path(__file__).resolve().parent.parent
meta = json.loads((root / "library.json").read_text())
version = meta["version"]
if (
    not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+(?:-[0-9a-zA-Z.]+)?", version)
    or f"\nversion={version}\n" not in (root / "library.properties").read_text()
):
    raise SystemExit("Invalid or inconsistent library version")
out = root / "build" / f"Nostr-{version}.zip"
out.parent.mkdir(exist_ok=True)
files = [
    root / x
    for x in (
        "LICENSE",
        "README.md",
        "library.json",
        "library.properties",
        "src/detail/secp/COPYING",
    )
]
files.extend(
    f
    for f in (root / "src").rglob("*")
    if f.suffix in {".h", ".c", ".cpp", ".inc", ".md"}
)
files.extend(root.glob("examples/*/*.ino"))
files.extend(root.glob("docs/*.md"))
files.extend(root.glob("docs/results/*.md"))
files.extend(root.glob("docs/results/*-s3*.csv"))
files.extend(root.glob("docs/results/*-standard*.csv"))
files.extend(root.glob("docs/results/soak-*.svg"))
for f in files:
    relative = f.relative_to(root)
    if (
        not f.is_file()
        or f.resolve() != f
        or any(p.startswith(".") for p in relative.parts)
        or f.name.lower() in {"secrets.h", "lab.h", "wifi.h", "credentials.h"}
    ):
        raise SystemExit(f"Unexpected package input {relative}")
    if f.suffix == ".ino" and re.search(
        r'(?:ssid|password|testSecretHex|peerHex|recipient)\s*=\s*"[^"]+', f.read_text(), re.I
    ):
        raise SystemExit(f"Local configuration in {f.name}")
# Use a fixed ZIP timestamp and file mode so the same inputs give identical archives.
with ZipFile(out, "w") as archive:
    for f in sorted(files):
        entry = ZipInfo("Nostr/" + f.relative_to(root).as_posix())
        entry.create_system = 3
        entry.external_attr = 0o100644 << 16
        archive.writestr(entry, f.read_bytes(), compress_type=ZIP_DEFLATED)
with ZipFile(out) as archive:
    if archive.testzip() is not None:
        raise SystemExit("Archive failed checksum verification")
print(out.name, len(files), out.stat().st_size)
