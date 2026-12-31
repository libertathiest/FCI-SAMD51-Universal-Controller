// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// The controller as a USB drive: a small read-only FAT12 volume made up on the fly from the saved ST51 dumps.
//
// Nothing is stored as a file system.  build() takes a snapshot of the dump list and lays out, in RAM, the boot sector,
// the FAT and the root directory; readSector() serves those, and serves each file's data straight from the dump ring in flash.
// The volume (label FCI-UC, 1 MB) holds:
//   INFO.TXT                              firmware, how many dumps, one line per dump (newest first)
//   ST51_D-Menu_<serial>_<number>.csv     every saved dump, the same names the fetch web page uses
// File dates are the dump's save time (or 2026-01-01 when the clock was not set).  The host can not write: the drive is read-only.
// build() keeps a POINTER to the caller's list (no copy: RAM is tight), and everything is worked out from it per read, so
// the list must not change until the next build().  Call build() again (and tell the host the medium changed) after a new dump.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "dump_store.h"

namespace drive_fat {

constexpr uint32_t SECTOR = 512;
constexpr uint32_t TOTAL_SECTORS = 2048;          // 1 MB

void build(const dump_store::Entry *files, int n, const char *fwText);
void readSector(uint32_t lba, uint8_t *out);      // out: 512 bytes
int fileCount();                                  // dumps in the current snapshot

}  // namespace drive_fat
