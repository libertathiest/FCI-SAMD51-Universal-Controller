// Host test of the saved-dump ring (src/dump_store.cpp) on a fake flash.
//   cd firmware/controller && c++ -std=c++11 -Wall -DDUMP_STORE_HOST -Isrc tools/test_dump_store.cpp src/dump_store.cpp -o /tmp/test_ds && /tmp/test_ds
#include "dump_store.h"
#include <stdio.h>
#include <string.h>
#include <string>
using namespace dump_store;
namespace dump_store { extern uint8_t g_flash[]; extern int g_badWrites; }

static int fails = 0;
#define CHECK(cond, ...) do { bool ok_ = (cond); printf("%s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

struct G { int k; int rows; };
static void gen(Sink sink, void *sc, void *gc) {         // a CSV like the controller's: header then numbered rows
  G &g = *(G *)gc; char b[96];
  int n = snprintf(b, sizeof b, "ST51 Series Controller\r\nSerial No.,%d\r\n\r\nResponse,Label,Value\r\n", g.k); sink(sc, b, n);
  for (int i = 1; i <= g.rows; i++) { n = snprintf(b, sizeof b, "%d,Param%d,%d.%07d\r\n", i, i + g.k % 7, i * 7, i); sink(sc, b, n); }
}
struct S { std::string s; };
static void collect(void *c, const char *t, size_t n) { ((S *)c)->s.append(t, n); }
static std::string expected(int k, int rows) { S s; G g = { k, rows }; gen(collect, &s, &g); return s.s; }

int main() {
  memset(g_flash, 0xFF, 8 * 8192);
  Entry e[MAX_FILES];
  CHECK(list(e, MAX_FILES) == 0, "empty flash: no files");

  // one file, read back
  G g1 = { 1, 70 };
  CHECK(save("650634", "clock not set", gen, &g1), "save #1 (%zu bytes)", expected(1, 70).size());
  int n = list(e, MAX_FILES);
  S s; if (n) read(e[0], collect, &s);
  CHECK(n == 1 && !strcmp(e[0].serial, "650634") && !strcmp(e[0].when, "clock not set") && s.s == expected(1, 70), "read back: serial [%s], time [%s], text identical", e[0].serial, e[0].when);

  // many files: wrap, newest first, nothing corrupted, only appends
  int saved = 1;
  for (int k = 2; k <= 60; k++) { G g = { k, 70 }; char ser[16]; snprintf(ser, sizeof ser, "%06d", 650000 + k % 3); if (save(ser, "2026-10-21 12:00:00", gen, &g)) saved = k; }
  n = list(e, MAX_FILES);
  bool order = true; for (int i = 1; i < n; i++) if (!((int32_t)(e[i - 1].seq - e[i].seq) > 0)) order = false;
  bool intact = true; for (int i = 0; i < n; i++) { S t; read(e[i], collect, &t); if (t.s != expected((int)e[i].seq, 70)) intact = false; }
  CHECK(saved == 60 && n >= 21 && n <= 24, "60 saves: %d files kept (at least 21)", n);
  CHECK(order && e[0].seq == 60, "newest first, newest is #%u", e[0].seq);
  CHECK(intact, "every kept file reads back identical (no overwrite damage)");
  CHECK(g_badWrites == 0, "flash was only ever written into erased pages (%d bad writes)", g_badWrites);

  // power failure while saving: data pages written, header never written
  uint8_t keep[8 * 8192]; memcpy(keep, g_flash, sizeof keep);
  G gp = { 99, 70 };
  { // emulate: write everything, then wipe the header page of the newest file
    save("650634", "t", gen, &gp);
    Entry z[MAX_FILES]; list(z, MAX_FILES); uint32_t hdrOff = z[0].addr - 0x6C000;
    memset(g_flash + hdrOff, 0xFF, 512);                  // the header never made it
  }
  n = list(e, MAX_FILES);
  CHECK(n >= 20 && e[0].seq == 60, "interrupted save: no half file appears, newest is still #%u (%d files)", e[0].seq, n);
  G g2 = { 61, 70 };
  CHECK(save("650634", "t", gen, &g2) && list(e, MAX_FILES) > 0 && e[0].seq == 61, "next save after the interruption works (#%u)", e[0].seq);
  CHECK(g_badWrites == 0, "still no write into a non-erased page (%d)", g_badWrites);

  // a corrupted text page is not listed
  { Entry z[MAX_FILES]; list(z, MAX_FILES); g_flash[z[0].addr - 0x6C000 + 512 + 10] ^= 0x01; }
  n = list(e, MAX_FILES);
  CHECK(n >= 1 && e[0].seq != 61, "a file with a flipped bit is dropped from the list (newest now #%u)", e[0].seq);

  // an oversized file is refused
  G big = { 5, 400 };
  CHECK(!save("1", "t", gen, &big), "a file that cannot fit one block is refused");

  printf("\n%d failure(s)\n", fails);
  return fails ? 1 : 0;
}
