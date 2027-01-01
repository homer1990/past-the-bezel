#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

"""Assemble the reviewed files into a reproducible KWin script archive."""

import argparse
import json
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parents[1]
PACKAGE = ROOT / "kwin"
FILES = (
    "metadata.json",
    "contents/ui/main.qml",
    "contents/ui/Handoff.qml",
    "contents/ui/CloudStrip.qml",
    "contents/ui/Placement.js",
    "contents/ui/Stations.qml",
)


def main():
    plugin = json.loads((PACKAGE / "metadata.json").read_text(encoding="utf-8"))["KPlugin"]
    name = f"{plugin['Id']}-{plugin['Version']}.kwinscript"
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out-dir", type=Path, default=ROOT / "build")
    output = parser.parse_args().out_dir / name
    output.parent.mkdir(parents=True, exist_ok=True)
    entries = {path: (PACKAGE / path).read_bytes() for path in FILES}
    entries["LICENSE"] = (ROOT / "LICENSE").read_bytes()
    with ZipFile(output, "w") as archive:
        for path, data in entries.items():
            entry = ZipInfo(path)
            entry.external_attr = 0o100644 << 16
            archive.writestr(entry, data, compress_type=ZIP_DEFLATED)
    print(output)


if __name__ == "__main__":
    main()
