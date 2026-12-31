// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Persistent settings in the LAST 16 KB of flash, outside the program image.
//
// Why: the old FlashStorage library reserved its area inside the firmware image, so every flash (J-Link or a UF2 update)
// overwrote the user's calibration and choices.  Here the linker script stops the program at 0x7C000
// (common/variants/fci_uc/linker_scripts/gcc/flash_with_bootloader.ld), so a firmware update leaves the settings alone.
//
// Layout: two 8 KB erase blocks (0x7C000, 0x7E000), 16 pages of 512 bytes each.  A save writes ONE record into the next
// free page: header { magic, sequence, version, length, crc32 } + payload (up to 496 bytes).  The valid record with the
// highest sequence wins, a record cut short by a power failure fails its checksum and the previous one is used, and when a
// block is full the other block is erased and used.  A record carries its own length, so a newer firmware with more fields
// still reads an older record (the missing fields stay at their defaults).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace settings_store {

constexpr uint32_t BASE = 0x0007C000;        // last 16 KB of the 512 KB flash
constexpr uint32_t MAX_PAYLOAD = 496;

// Copy the newest valid record into dst (at most `size` bytes; dst should be pre-filled with defaults).
// Returns false when nothing valid is stored.
bool load(void *dst, size_t size);

// Store a new record.  Returns false if the flash did not read back what was written.
bool save(const void *src, size_t size);

}  // namespace settings_store
