# SPDX-License-Identifier: MPL-2.0
# Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
"""Refresh the splash timestamp for every PlatformIO build, including incremental builds."""
Import("env")
from datetime import datetime
from zoneinfo import ZoneInfo
from pathlib import Path
import json

now = datetime.now(ZoneInfo("America/Los_Angeles"))
info = {"stamp": now.strftime("%Y-%m-%d %H:%M:%S %Z"),
        "id": now.strftime("%Y-%m-%d_%H%M%S_%Z"), "environment": env.subst("$PIOENV")}
build_dir = Path(env.subst("$BUILD_DIR"))
build_dir.mkdir(parents=True, exist_ok=True)
header = build_dir / "build_stamp.h"
content = "#pragma once\n#define FW_BUILD_STAMP " + json.dumps(info["stamp"]) + "\n"
if not header.exists() or header.read_text() != content:
    header.write_text(content)
(build_dir / "build_info.json").write_text(json.dumps(info, indent=2) + "\n")
env.Append(CPPPATH=[str(build_dir)])
print("Splash build stamp: " + info["stamp"] + " (" + info["environment"] + ")")
