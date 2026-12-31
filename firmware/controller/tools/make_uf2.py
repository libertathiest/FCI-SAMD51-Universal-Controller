#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
"""Convert a firmware .bin to a UF2 file for the FCIBOOT bootloader (SAMD51, app at 0x4000).

usage: make_uf2.py [in.bin] [out.uf2]
default in:  .pio/build/fci_uc/firmware.bin   default out: .pio/build/fci_uc/firmware.uf2
Update the board: double-tap RESET, then drop the .uf2 on the FCIBOOT drive.
"""
import struct, sys, pathlib

BASE = 0x4000               # the bootloader occupies 0x0000-0x3FFF
FAMILY = 0x55114460         # ATSAMD51
CHUNK = 256

root = pathlib.Path(__file__).resolve().parent.parent
src = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else root / ".pio/build/fci_uc/firmware.bin"
dst = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else src.with_suffix(".uf2")

data = src.read_bytes()
if len(data) % CHUNK:
    data += b"\xff" * (CHUNK - len(data) % CHUNK)
n = len(data) // CHUNK
out = bytearray()
for i in range(n):
    payload = data[i * CHUNK:(i + 1) * CHUNK]
    hdr = struct.pack("<8I", 0x0A324655, 0x9E5D5157, 0x2000, BASE + i * CHUNK, CHUNK, i, n, FAMILY)
    out += hdr + payload + b"\x00" * (476 - CHUNK) + struct.pack("<I", 0x0AB16F30)
dst.write_bytes(out)
print(f"{src.name}: {len(data)} bytes, {n} blocks -> {dst}")
