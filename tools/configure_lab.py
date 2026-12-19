"""Generate private lab configuration. No Wi-Fi credentials in build flags or serial logs."""

import ipaddress
import json
import os
from pathlib import Path
import subprocess
import sys
import time

os.umask(0o077)
root = Path(".local")
root.mkdir(exist_ok=True)
host = str(ipaddress.IPv4Address(sys.argv[1]))
wifi = (
    json.loads((root / "wifi.json").read_text())
    if (root / "wifi.json").exists()
    else {}
)
ca = root / "lab.pem"
if (
    not ca.exists()
    or (root / "host").read_text().strip() != host
    or time.time() - ca.stat().st_mtime > 86400 * 5
):
    subprocess.run(
        [
            "openssl",
            "req",
            "-x509",
            "-newkey",
            "rsa:2048",
            "-nodes",
            "-days",
            "7",
            "-keyout",
            str(root / "lab.key"),
            "-out",
            str(ca),
            "-subj",
            f"/CN={host}",
            "-addext",
            "basicConstraints=critical,CA:TRUE",
            "-addext",
            f"subjectAltName=DNS:localhost,DNS:{host},IP:{host},IP:127.0.0.1",
        ],
        check=True,
        stderr=subprocess.DEVNULL,
    )
    (root / "host").write_text(host)
cfg = {
    "LAB_HOST": host,
    "LAB_CA": ca.read_text(),
    "LAB_SSID": wifi.get("ssid", ""),
    "LAB_PASSWORD": wifi.get("password", ""),
}
(root / "lab.h").write_text(
    "#pragma once\n"
    + "".join(
        "#define %s %s\n" % (k, json.dumps(v, ensure_ascii=False))
        for k, v in cfg.items()
    )
    + "#define LAB_TIME %dUL\n" % int(time.time())
)
print("Generated private configuration. Wi-Fi configured:", bool(cfg["LAB_SSID"]))
