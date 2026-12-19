"""Prepare only the original sources, without examples or credentials."""

from pathlib import Path
import subprocess

root = Path(".local/legacy")
root.mkdir(parents=True, exist_ok=True)
ref = "6ee395d6ccdcc302c52440d2f9789ef5accc860f"
for name in (
    subprocess.check_output(["git", "ls-tree", "-r", "--name-only", ref, "src"])
    .decode()
    .splitlines()
):
    content = subprocess.check_output(["git", "show", ref + ":" + name])
    if name.endswith("NostrRelayManager.cpp"):
        # The original hard-codes 443 and does not supply a trust anchor.
        content = b'#include "lab.h"\n' + content.replace(
            b"beginSSL(host, 443, path)",
            b"beginSslWithCA(host.c_str(), 18443, path.c_str(), LAB_CA)",
        )
    (root / Path(name).name).write_bytes(content)
