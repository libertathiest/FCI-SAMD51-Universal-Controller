// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Saved ST51 diagnostics dumps in flash: a ring of text files named by the meter's serial number, so a user can pull them
// off over USB later.  64 KB between the program (the linker script stops it at 0x6C000) and the settings store (0x7C000).
//
// Layout: eight 8 KB erase blocks of sixteen 512-byte pages.  A file is a run of pages inside ONE block: the data pages (CSV text),
// then its header page FIRST in the run but WRITTEN LAST (header { magic, sequence, length, crc32 of the text, serial, time }),
// so a power failure while saving leaves no valid file and the earlier ones stay intact.  A file of about 1.7 KB takes 5 pages,
// three per block: at least 21 files are kept; when every block holds files, the next block is erased and its oldest files go.
// Files are never rewritten, only appended, so one meter can have many entries, told apart by sequence number and time.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace dump_store {

constexpr uint32_t BASE = 0x0006C000;
constexpr int NBLOCKS = 8;
constexpr int MAX_FILES = 40;

struct Entry { uint32_t seq, len, addr; char serial[16]; char when[24]; };

typedef void (*Sink)(void *ctx, const char *text, size_t n);
typedef void (*Generator)(Sink sink, void *sinkCtx, void *genCtx);   // must write the same bytes every time it is called

int list(Entry *out, int max);                                       // valid files, newest first
bool save(const char *serial, const char *when, Generator gen, void *genCtx);   // append a file; false if it did not read back
void read(const Entry &e, Sink sink, void *ctx);                     // stream a stored file's text
Entry *sharedList();                                                 // one MAX_FILES list buffer for every user (fetch, Saved dumps, USB drive): RAM is tight
const uint8_t *data(const Entry &e);                                 // the file's text in flash (e.len bytes, read-only), for the USB drive
// FS10 "Save settings" files share this store. Their serial field starts with FS10_TAG, so the ST51 screens and the
// ST51 web pages (fetch LIST/GET) skip them; the USB drive shows them as FS10_Settings_<serial>_<n>.csv.
constexpr const char *FS10_TAG = "FS10-";
inline bool isFs10(const Entry &e) { return e.serial[0] == 'F' && e.serial[1] == 'S' && e.serial[2] == '1' && e.serial[3] == '0' && e.serial[4] == '-'; }
// AF88 dumps do the same: AF88_D-Menu_<n>.csv (the meter does not report a serial number).
constexpr const char *AF88_TAG = "AF88-";
inline bool isAf88(const Entry &e) { return e.serial[0] == 'A' && e.serial[1] == 'F' && e.serial[2] == '8' && e.serial[3] == '8' && e.serial[4] == '-'; }
inline bool isSt51(const Entry &e) { return !isFs10(e) && !isAf88(e); }

}  // namespace dump_store
