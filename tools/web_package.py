#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Put the built firmware on the update page: fw/build/SY1.fwsc -> docs/SY1.fwsc and docs/firmware.json.

  python3 tools/web_package.py        (after tools/fw_build.sh and tools/fw_package.py)
"""
import hashlib
import json
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def text(*path):
    with open(os.path.join(ROOT, *path), encoding="utf-8") as f:
        return f.read()


def main():
    with open(os.path.join(ROOT, "fw", "build", "SY1.fwsc"), "rb") as f:
        package = f.read()
    version = text("fw", "app", "version.h")
    build = re.search(r"fm1_build_id\[32\] = \{([^}]*)\}", text("fw", "build", "generated", "build_identity.c"))[1]
    meta = {
        "version": re.search(r'FM1_RELEASE_VERSION "([^"]+)"', version)[1],
        "product": re.search(r'FM1_UPDATE_PRODUCT "([^"]+)"', version)[1],
        "build_id": bytes(int(b, 16) for b in build.split(",")).hex(),
        "file": "SY1.fwsc",
        "bytes": len(package),
        "sha256": hashlib.sha256(package).hexdigest(),
    }
    with open(os.path.join(ROOT, "docs", "SY1.fwsc"), "wb") as f:
        f.write(package)
    with open(os.path.join(ROOT, "docs", "firmware.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(meta, f, indent=2)
        f.write("\n")
    print(f"docs/SY1.fwsc: {meta['version']} ({meta['product']}), {meta['bytes']} bytes, build {meta['build_id'][:16]}")


if __name__ == "__main__":
    main()
