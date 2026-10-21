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

}  // namespace dump_store
