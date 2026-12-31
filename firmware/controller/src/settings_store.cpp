// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#include "settings_store.h"
#include "robust.h"
#include <Arduino.h>
#include <string.h>

namespace settings_store {
namespace {

constexpr uint32_t MAGIC = 0x53494346;          // "FCIS"
constexpr uint32_t BLOCK = 8192, NBLOCKS = 2, PAGE = 512, PAGES_PER_BLOCK = BLOCK / PAGE;
constexpr uint16_t VERSION = 1;

struct Header { uint32_t magic, seq; uint16_t ver, len; uint32_t crc; };
static_assert(sizeof(Header) == 16, "header must be one quad-word");

uint32_t crc32(const uint8_t *p, size_t n, uint32_t c = 0xFFFFFFFF) {
  while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1))); }
  return ~c;
}

uint32_t pageAddr(uint32_t block, uint32_t page) { return BASE + block * BLOCK + page * PAGE; }

// CRC over version, length and payload.
uint32_t recordCrc(const Header &h, const uint8_t *payload) {
  uint32_t c = crc32((const uint8_t *)&h.ver, 4);
  c = crc32(payload, h.len, ~c);
  return c;
}

bool validAt(uint32_t addr, Header &h) {
  memcpy(&h, (const void *)addr, sizeof h);
  if (h.magic != MAGIC || h.len > MAX_PAYLOAD) return false;
  return h.crc == recordCrc(h, (const uint8_t *)(addr + sizeof h));
}

bool erasedAt(uint32_t addr) {                  // first quad-word still 0xFF: the page was never written
  const uint32_t *w = (const uint32_t *)addr;
  return w[0] == 0xFFFFFFFF && w[1] == 0xFFFFFFFF && w[2] == 0xFFFFFFFF && w[3] == 0xFFFFFFFF;
}

// ---- NVM controller
void nvmWait() { while (!NVMCTRL->STATUS.bit.READY) {} robust::kick(); }
void nvmCommand(uint16_t cmd) {
  nvmWait();
  NVMCTRL->INTFLAG.reg = NVMCTRL_INTFLAG_DONE;
  NVMCTRL->CTRLB.reg = NVMCTRL_CTRLB_CMDEX_KEY | cmd;
  nvmWait();
}
// The flash cache keeps serving the OLD contents of a page after it was erased or rewritten, unless it is invalidated, and
// the invalidate only takes effect while the cache is disabled (found on the bench: new records stayed invisible).
void invalidateCache() {
  bool on = CMCC->SR.bit.CSTS;
  if (on) { CMCC->CTRL.bit.CEN = 0; while (CMCC->SR.bit.CSTS) {} }
  CMCC->MAINT0.reg = CMCC_MAINT0_INVALL;
  if (on) CMCC->CTRL.bit.CEN = 1;
}

void eraseBlock(uint32_t block) {
  nvmWait();
  NVMCTRL->ADDR.reg = BASE + block * BLOCK;
  nvmCommand(NVMCTRL_CTRLB_CMD_EB);
  invalidateCache();
}

void writePage(uint32_t addr, const uint8_t *page512) {
  NVMCTRL->CTRLA.bit.WMODE = 0;                 // manual page write
  nvmCommand(NVMCTRL_CTRLB_CMD_PBC);            // clear the page buffer
  volatile uint32_t *dst = (volatile uint32_t *)addr;
  for (uint32_t i = 0; i < PAGE / 4; i++) {     // fill the whole page, 32 bits at a time
    uint32_t w; memcpy(&w, page512 + 4 * i, 4);
    dst[i] = w;
  }
  nvmCommand(NVMCTRL_CTRLB_CMD_WP);
  invalidateCache();
}

// Newest valid record: its block, page and sequence.  false if none.
bool newest(uint32_t &block, uint32_t &page, uint32_t &seq) {
  bool found = false;
  for (uint32_t b = 0; b < NBLOCKS; b++)
    for (uint32_t p = 0; p < PAGES_PER_BLOCK; p++) {
      Header h;
      if (validAt(pageAddr(b, p), h) && (!found || (int32_t)(h.seq - seq) > 0)) { found = true; block = b; page = p; seq = h.seq; }
    }
  return found;
}

}  // namespace

bool load(void *dst, size_t size) {
  uint32_t b, p, s;
  if (!newest(b, p, s)) return false;
  Header h; uint32_t a = pageAddr(b, p);
  validAt(a, h);
  memcpy(dst, (const void *)(a + sizeof h), h.len < size ? h.len : size);
  return true;
}

bool save(const void *src, size_t size) {
  if (size > MAX_PAYLOAD) return false;
  uint32_t b = 0, p = 0, seq = 0;
  bool have = newest(b, p, seq);
  uint32_t nb, np;                              // where the new record goes
  if (!have) { eraseBlock(0); nb = 0; np = 0; seq = 0; }          // nothing valid: start clean in block 0
  else {
    nb = b; np = p + 1;
    if (np >= PAGES_PER_BLOCK || !erasedAt(pageAddr(nb, np))) {   // block full (or next page unusable): rotate
      nb = (b + 1) % NBLOCKS; np = 0;
      eraseBlock(nb);
    }
  }
  uint8_t page[PAGE];
  memset(page, 0xFF, sizeof page);
  Header h = { MAGIC, seq + 1, VERSION, (uint16_t)size, 0 };
  memcpy(page + sizeof h, src, size);
  h.crc = recordCrc(h, page + sizeof h);
  memcpy(page, &h, sizeof h);
  writePage(pageAddr(nb, np), page);
  Header back;                                  // verify what is really in flash
  return validAt(pageAddr(nb, np), back) && back.seq == h.seq && memcmp((const void *)(pageAddr(nb, np) + sizeof h), src, size) == 0;
}

}  // namespace settings_store
