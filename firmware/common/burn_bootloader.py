# SPDX-License-Identifier: MPL-2.0
# Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
# PlatformIO extra script: adds a "Burn bootloader (J-Link)" task.
#
# Runs firmware/bootloader/burn.jlink with SEGGER's JLinkExe: erases the whole
# chip and writes the FCI UF2 bootloader through the SWD header J3.  Needed once
# per new board; after that, uploads go over USB (FCIBOOT).
#
# VS Code: PlatformIO sidebar > Project Tasks > fci_uc > Custom > Burn bootloader
# Terminal: pio run -t burn_bootloader

import os
import shutil

Import("env")  # noqa: F821  (provided by PlatformIO)

bl_dir = os.path.normpath(os.path.join(env.subst("$PROJECT_DIR"), "..", "bootloader"))

# Prefer the SEGGER install; fall back to PlatformIO's own copy of the J-Link tools.
jlink = shutil.which("JLinkExe")
if not jlink:
    pkg = env.PioPlatform().get_package_dir("tool-jlink")
    jlink = os.path.join(pkg, "JLinkExe") if pkg else "JLinkExe"

env.AddCustomTarget(
    name="burn_bootloader",
    dependencies=None,
    actions=[f'cd "{bl_dir}" && "{jlink}" -NoGui 1 -ExitOnError 1 -CommandFile burn.jlink'],
    title="Burn bootloader (J-Link)",
    description="Erase the chip and write the FCI UF2 bootloader through J3 (SWD)",
)
