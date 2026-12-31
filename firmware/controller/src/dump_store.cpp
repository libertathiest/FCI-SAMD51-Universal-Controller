// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#include "dump_store.h"
#include "robust.h"
#include <string.h>

#ifndef DUMP_STORE_HOST
#include <Arduino.h>
#endif

namespace dump_store {
namespace {

constexpr uint32_t MAGIC = 0x53444D50;                    // "PMDS"
constexpr uint32_t BLOCK = 8192, PAGE = 512, PPB = BLOCK / PAGE;
constexpr uint32_t MAX_LEN = (PPB - 1) * PAGE;

struct Hdr { uint32_t magic, seq, len, crc; char serial[16]; char when[24]; };
static_assert(sizeof(Hdr) == 56, "header layout");

uint32_t crc32(const uint8_t *p, size_t n, uint32_t c = 0xFFFFFFFF) {
  while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1))); }
  return c;                                               // not inverted: chained calls just continue
}
uint32_t crcDone(uint32_t c) { return ~c; }

// ---------------------------------------------------------------- flash access
#ifdef DUMP_STORE_HOST
}  // namespace
uint8_t g_flash[NBLOCKS * 8192];                          // the test's fake flash (a bit can only go 1 -> 0 until the block is erased)
int g_badWrites = 0;
namespace {
const uint8_t *fl(uint32_t addr) { return g_flash + (addr - BASE); }
void eraseBlock(uint32_t b) { memset(g_flash + b * BLOCK, 0xFF, BLOCK); }
void writePage(uint32_t addr, const uint8_t *page) {
  uint8_t *d = g_flash + (addr - BASE);
  for (uint32_t i = 0; i < PAGE; i++) { if ((d[i] & page[i]) != page[i]) g_badWrites++; d[i] &= page[i]; }
}
#else
const uint8_t *fl(uint32_t addr) { return (const uint8_t *)addr; }
void nvmWait() { while (!NVMCTRL->STATUS.bit.READY) {} robust::kick(); }
void nvmCommand(uint16_t cmd) {
  nvmWait();
  NVMCTRL->INTFLAG.reg = NVMCTRL_INTFLAG_DONE;
  NVMCTRL->CTRLB.reg = NVMCTRL_CTRLB_CMDEX_KEY | cmd;
  nvmWait();
}
void invalidateCache() {                                  // same as settings_store: the cache would keep serving the old page
  bool on = CMCC->SR.bit.CSTS;
  if (on) { CMCC->CTRL.bit.CEN = 0; while (CMCC->SR.bit.CSTS) {} }
  CMCC->MAINT0.reg = CMCC_MAINT0_INVALL;
  if (on) CMCC->CTRL.bit.CEN = 1;
}
void eraseBlock(uint32_t b) {
  nvmWait();
  NVMCTRL->ADDR.reg = BASE + b * BLOCK;
  nvmCommand(NVMCTRL_CTRLB_CMD_EB);
  invalidateCache();
}
void writePage(uint32_t addr, const uint8_t *page) {
  NVMCTRL->CTRLA.bit.WMODE = 0;                           // manual page write
  nvmCommand(NVMCTRL_CTRLB_CMD_PBC);
  volatile uint32_t *dst = (volatile uint32_t *)addr;
  for (uint32_t i = 0; i < PAGE / 4; i++) { uint32_t w; memcpy(&w, page + 4 * i, 4); dst[i] = w; }
  nvmCommand(NVMCTRL_CTRLB_CMD_WP);
  invalidateCache();
}
#endif

uint32_t pageAddr(uint32_t b, uint32_t p) { return BASE + b * BLOCK + p * PAGE; }
bool erasedPage(uint32_t addr) {
  const uint8_t *q = fl(addr);
  for (uint32_t i = 0; i < PAGE; i += 4) if (q[i] != 0xFF || q[i + 1] != 0xFF || q[i + 2] != 0xFF || q[i + 3] != 0xFF) return false;
  return true;
}
uint32_t dataPages(uint32_t len) { return (len + PAGE - 1) / PAGE; }

bool validAt(uint32_t addr, Hdr &h) {
  memcpy(&h, fl(addr), sizeof h);
  if (h.magic != MAGIC || h.len == 0 || h.len > MAX_LEN) return false;
  return crcDone(crc32(fl(addr + PAGE), h.len)) == h.crc;
}

struct Found { uint32_t seq, block, page, pages; };
// Every valid file, in no particular order; also where the newest ends (for appending).
int scan(Found *out, int max) {
  int n = 0;
  for (uint32_t b = 0; b < (uint32_t)NBLOCKS; b++) {
    uint32_t p = 0;
    while (p < PPB) {
      uint32_t a = pageAddr(b, p);
      Hdr h;
      if (validAt(a, h)) {
        uint32_t pages = 1 + dataPages(h.len);
        if (p + pages > PPB) { p++; continue; }
        if (n < max) out[n++] = { h.seq, b, p, pages };
        p += pages;
      } else p++;
    }
  }
  return n;
}
bool newer(uint32_t a, uint32_t b) { return (int32_t)(a - b) > 0; }

struct CountCtx { size_t n; };
void countSink(void *c, const char *, size_t n) { ((CountCtx *)c)->n += n; }

struct WriteCtx { uint32_t addr; uint8_t page[PAGE]; uint32_t fill, crc; uint32_t written; };
void flushPage(WriteCtx &w) {
  if (!w.fill) return;
  memset(w.page + w.fill, 0xFF, PAGE - w.fill);
  writePage(w.addr, w.page); w.addr += PAGE; w.written++; w.fill = 0;
}
void writeSink(void *c, const char *s, size_t n) {
  WriteCtx &w = *(WriteCtx *)c;
  w.crc = crc32((const uint8_t *)s, n, w.crc);
  while (n) {
    uint32_t k = PAGE - w.fill; if (k > n) k = (uint32_t)n;
    memcpy(w.page + w.fill, s, k); w.fill += k; s += k; n -= k;
    if (w.fill == PAGE) flushPage(w);
  }
}

}  // namespace

int list(Entry *out, int max) {
  Found f[MAX_FILES * 2];
  int n = scan(f, MAX_FILES * 2);
  for (int i = 1; i < n; i++) { Found t = f[i]; int j = i - 1; while (j >= 0 && newer(t.seq, f[j].seq)) { f[j + 1] = f[j]; j--; } f[j + 1] = t; }   // newest first
  if (n > max) n = max;
  for (int i = 0; i < n; i++) {
    Hdr h; uint32_t a = pageAddr(f[i].block, f[i].page); validAt(a, h);
    out[i].seq = h.seq; out[i].len = h.len; out[i].addr = a;
    memcpy(out[i].serial, h.serial, 16); out[i].serial[15] = 0;
    memcpy(out[i].when, h.when, 24); out[i].when[23] = 0;
  }
  return n;
}

bool save(const char *serial, const char *when, Generator gen, void *genCtx) {
  CountCtx cc = { 0 };
  gen(countSink, &cc, genCtx);
  if (cc.n == 0 || cc.n > MAX_LEN) return false;
  uint32_t need = 1 + dataPages((uint32_t)cc.n);

  Found f[MAX_FILES * 2];
  int n = scan(f, MAX_FILES * 2);
  int best = -1; for (int i = 0; i < n; i++) if (best < 0 || newer(f[i].seq, f[best].seq)) best = i;
  uint32_t nb, np, seq = 0;
  if (best < 0) { nb = 0; np = 0; if (!erasedPage(pageAddr(0, 0))) eraseBlock(0); }
  else {
    seq = f[best].seq; nb = f[best].block; np = f[best].page + f[best].pages;
    bool room = np + need <= PPB;
    for (uint32_t i = 0; room && i < need; i++) if (!erasedPage(pageAddr(nb, np + i))) room = false;
    if (!room) { nb = (nb + 1) % NBLOCKS; np = 0; eraseBlock(nb); }                    // next block: its oldest files are overwritten
  }

  WriteCtx w; w.addr = pageAddr(nb, np + 1); w.fill = 0; w.crc = 0xFFFFFFFF; w.written = 0;
  gen(writeSink, &w, genCtx);
  flushPage(w);

  Hdr h = { MAGIC, seq + 1, (uint32_t)cc.n, crcDone(w.crc), {0}, {0} };
  strncpy(h.serial, serial, sizeof h.serial - 1); strncpy(h.when, when, sizeof h.when - 1);
  uint8_t page[PAGE]; memset(page, 0xFF, sizeof page); memcpy(page, &h, sizeof h);
  writePage(pageAddr(nb, np), page);                                                      // the header last: only now the file exists
  Hdr back; return validAt(pageAddr(nb, np), back) && back.seq == h.seq;
}

Entry *sharedList() { static Entry list[MAX_FILES]; return list; }
const uint8_t *data(const Entry &e) { return fl(e.addr + PAGE); }

void read(const Entry &e, Sink sink, void *ctx) {
  for (uint32_t off = 0; off < e.len; ) {
    uint32_t k = e.len - off; if (k > 128) k = 128;
    sink(ctx, (const char *)fl(e.addr + PAGE + off), k); off += k;
  }
}

}  // namespace dump_store
