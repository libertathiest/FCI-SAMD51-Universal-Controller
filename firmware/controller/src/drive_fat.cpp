// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#include "drive_fat.h"
#include <string.h>
#include <stdio.h>

// RAM is tight on this board (the 150 KB frame buffer), so nothing of the volume is kept in RAM: the boot sector, the FAT,
// the root directory and INFO.TXT are all generated again for every sector the PC reads, from the dump list it was given.
namespace drive_fat {
namespace {

// ---- geometry: FAT12, one 512-byte sector per cluster
constexpr uint32_t RESERVED = 1, NFATS = 2, FAT_SECTORS = 6, ROOT_ENTRIES = 256;
constexpr uint32_t ROOT_SECTORS = ROOT_ENTRIES * 32 / SECTOR;                       // 16
constexpr uint32_t FAT_LBA = RESERVED, ROOT_LBA = FAT_LBA + NFATS * FAT_SECTORS;    // 1, 13
constexpr uint32_t DATA_LBA = ROOT_LBA + ROOT_SECTORS;                              // 29
constexpr uint32_t CLUSTERS = TOTAL_SECTORS - DATA_LBA;                             // 2019: under 4085, so FAT12
static_assert(CLUSTERS < 4085, "must stay FAT12");
static_assert((CLUSTERS + 2) * 3 / 2 <= FAT_SECTORS * SECTOR, "FAT too small");
constexpr uint32_t INFO_START = 2;                                                  // INFO.TXT's first cluster

const dump_store::Entry *g_e = nullptr; int g_n = 0;                                // the snapshot (the caller's list)
uint16_t g_start[dump_store::MAX_FILES];                                            // each dump's first cluster (0: not placed)
uint32_t g_infoLen = 0;
const char *g_fw = "";

uint32_t clustersOf(uint32_t len) { return (len + SECTOR - 1) / SECTOR; }

void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
void put32(uint8_t *p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }

// "YYYY-MM-DD HH:MM:SS" -> FAT date and time; anything else (e.g. "clock not set") -> 2026-01-01 00:00
bool digits(const char *s, int n) { for (int i = 0; i < n; i++) if (s[i] < '0' || s[i] > '9') return false; return true; }
int num(const char *s, int n) { int v = 0; for (int i = 0; i < n; i++) v = v * 10 + (s[i] - '0'); return v; }
void fatStamp(const char *w, uint16_t &date, uint16_t &time) {
  int y = 2026, mo = 1, d = 1, h = 0, mi = 0, se = 0;
  if (w && strlen(w) >= 16 && digits(w, 4) && w[4] == '-' && digits(w + 5, 2) && w[7] == '-' && digits(w + 8, 2) &&
      digits(w + 11, 2) && w[13] == ':' && digits(w + 14, 2)) {
    y = num(w, 4); mo = num(w + 5, 2); d = num(w + 8, 2); h = num(w + 11, 2); mi = num(w + 14, 2);
    if (strlen(w) >= 19 && w[16] == ':' && digits(w + 17, 2)) se = num(w + 17, 2);
    if (y < 1980 || y > 2107 || mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || se > 59) { y = 2026; mo = d = 1; h = mi = se = 0; }
  }
  date = (uint16_t)(((y - 1980) << 9) | (mo << 5) | d);
  time = (uint16_t)((h << 11) | (mi << 5) | (se / 2));
}

// The same file name the fetch web page gives: ST51_D-Menu_<serial>_<number>.csv (serial kept to letters, digits, - and _)
void longName(const dump_store::Entry &e, char *out, size_t n) {
  char ser[16]; size_t k = 0;
  const bool fs10 = dump_store::isFs10(e);
  if (dump_store::isAf88(e)) { snprintf(out, n, "AF88_D-Menu_%u.csv", (unsigned)e.seq); return; }
  for (const char *p = e.serial + (fs10 ? 5 : 0); *p && k < sizeof ser - 1; p++)
    if ((*p >= '0' && *p <= '9') || (*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || *p == '-' || *p == '_') ser[k++] = *p;
  ser[k] = 0;
  snprintf(out, n, fs10 ? "FS10_Settings_%s_%u.csv" : "ST51_D-Menu_%s_%u.csv", k ? ser : "unknown", (unsigned)e.seq);
}
void shortName(const dump_store::Entry &e, char *s12) { snprintf(s12, 12, "DMP%05uCSV", (unsigned)(e.seq % 100000)); }

// ---- INFO.TXT, generated into a window: only the bytes in [from, from + SECTOR) land in out
struct Win { uint8_t *out; uint32_t from, pos; };
void emit(Win &w, const char *s) {
  for (; *s; s++, w.pos++) if (w.out && w.pos >= w.from && w.pos < w.from + SECTOR) w.out[w.pos - w.from] = (uint8_t)*s;
}
uint32_t infoText(uint8_t *out, uint32_t from) {          // returns the full length
  Win w = { out, from, 0 }; char line[120], name[48];
  emit(w, "FCI Universal Controller\r\n");
  snprintf(line, sizeof line, "Firmware: %s\r\n", g_fw); emit(w, line);
  snprintf(line, sizeof line, "Saved files: %d (newest first)\r\n\r\n", g_n); emit(w, line);
  for (int i = 0; i < g_n; i++) {
    longName(g_e[i], name, sizeof name);
    snprintf(line, sizeof line, "#%-5u %-15s %-20s %s\r\n", (unsigned)g_e[i].seq, g_e[i].serial, g_e[i].when, name); emit(w, line);
  }
  emit(w, "\r\nThis drive is read-only. Copy the files to keep them: the controller keeps about the newest 21 dumps\r\n"
          "and overwrites older ones. ST51 dumps can also be fetched with the web page (Chrome or Edge).\r\n");
  return w.pos;
}

// ---- the FAT: entry k, worked out from the layout
uint16_t fatEntry(uint32_t k) {
  if (k == 0) return 0xFF8;
  if (k == 1) return 0xFFF;
  uint32_t ic = clustersOf(g_infoLen);
  if (k >= INFO_START && k < INFO_START + ic) return k + 1 < INFO_START + ic ? (uint16_t)(k + 1) : 0xFFF;
  for (int i = 0; i < g_n; i++) {
    uint32_t s = g_start[i], c = clustersOf(g_e[i].len);
    if (s && k >= s && k < s + c) return k + 1 < s + c ? (uint16_t)(k + 1) : 0xFFF;
  }
  return 0;
}
uint8_t fatByte(uint32_t b) {
  uint32_t j = b / 3, r = b % 3;
  if (r == 0) return (uint8_t)fatEntry(2 * j);
  if (r == 1) return (uint8_t)((fatEntry(2 * j) >> 8) | (fatEntry(2 * j + 1) << 4));
  return (uint8_t)(fatEntry(2 * j + 1) >> 4);
}

// ---- the root directory: walk every 32-byte entry in order, keep the ones in [first, first + 16)
struct Dir { uint8_t *out; uint32_t first, slot; };
uint8_t *nextSlot(Dir &d) { uint32_t s = d.slot++; return (s >= d.first && s < d.first + SECTOR / 32) ? d.out + (s - d.first) * 32 : nullptr; }
void shortEntry(uint8_t *p, const char *name11, uint8_t attr, uint16_t date, uint16_t time, uint16_t cluster, uint32_t size) {
  memcpy(p, name11, 11); p[11] = attr;
  put16(p + 14, time); put16(p + 16, date); put16(p + 18, date);   // created, last access
  put16(p + 22, time); put16(p + 24, date);                        // written
  put16(p + 26, cluster); put32(p + 28, size);
}
uint8_t lfnChecksum(const char *n11) { uint8_t s = 0; for (int i = 0; i < 11; i++) s = (uint8_t)(((s & 1) << 7) + (s >> 1) + (uint8_t)n11[i]); return s; }
void fileEntries(Dir &d, const char *lfn, const char *n11, uint16_t date, uint16_t time, uint16_t cluster, uint32_t size) {
  static const uint8_t OFS[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
  size_t len = lfn ? strlen(lfn) : 0; int parts = (int)((len + 12) / 13); uint8_t sum = lfnChecksum(n11);
  for (int k = parts; k >= 1; k--) {                                // long-name parts first, the last part first
    uint8_t *p = nextSlot(d); if (!p) continue;
    p[0] = (uint8_t)(k | (k == parts ? 0x40 : 0)); p[11] = 0x0F; p[13] = sum;
    for (int i = 0; i < 13; i++) {
      size_t c = (size_t)(k - 1) * 13 + i;
      put16(p + OFS[i], c < len ? (uint8_t)lfn[c] : c == len ? 0x0000 : 0xFFFF);
    }
  }
  uint8_t *p = nextSlot(d); if (p) shortEntry(p, n11, 0x01, date, time, cluster, size);   // 0x01: read-only
}
uint32_t slotsOf(const dump_store::Entry &e) { char n[48]; longName(e, n, sizeof n); return (uint32_t)((strlen(n) + 12) / 13) + 1; }
void rootSector(uint32_t sec, uint8_t *out) {
  Dir d = { out, sec * (SECTOR / 32), 0 };
  uint16_t date, time; fatStamp(g_n ? g_e[0].when : nullptr, date, time);
  if (uint8_t *p = nextSlot(d)) { memcpy(p, "FCI-UC     ", 11); p[11] = 0x08; put16(p + 22, time); put16(p + 24, date); }
  fileEntries(d, nullptr, "INFO    TXT", date, time, (uint16_t)INFO_START, g_infoLen);
  char name[48], n11[12];
  for (int i = 0; i < g_n && d.slot < d.first + SECTOR / 32; i++) {
    if (!g_start[i]) continue;                                    // did not fit (cannot happen with the ring's sizes)
    longName(g_e[i], name, sizeof name); shortName(g_e[i], n11); fatStamp(g_e[i].when, date, time);
    fileEntries(d, name, n11, date, time, g_start[i], g_e[i].len);
  }
}

void bootSector(uint8_t *b) {
  b[0] = 0xEB; b[1] = 0x3C; b[2] = 0x90; memcpy(b + 3, "FCI-UC  ", 8);
  put16(b + 11, SECTOR); b[13] = 1; put16(b + 14, RESERVED); b[16] = NFATS; put16(b + 17, ROOT_ENTRIES);
  put16(b + 19, TOTAL_SECTORS); b[21] = 0xF8; put16(b + 22, FAT_SECTORS); put16(b + 24, 32); put16(b + 26, 2);
  b[36] = 0x80; b[38] = 0x29; put32(b + 39, 0x46430051); memcpy(b + 43, "FCI-UC     ", 11); memcpy(b + 54, "FAT12   ", 8);
  b[510] = 0x55; b[511] = 0xAA;
}

}  // namespace

int fileCount() { return g_n; }

void build(const dump_store::Entry *files, int n, const char *fwText) {
  if (n > dump_store::MAX_FILES) n = dump_store::MAX_FILES;
  g_e = files; g_n = n < 0 ? 0 : n; g_fw = fwText ? fwText : "?";
  g_infoLen = infoText(nullptr, 0);
  uint32_t next = INFO_START + clustersOf(g_infoLen), slots = 2;  // label + INFO.TXT
  for (int i = 0; i < g_n; i++) {
    uint32_t c = clustersOf(g_e[i].len), s = slotsOf(g_e[i]);
    bool fits = c && next + c <= CLUSTERS + 2 && slots + s <= ROOT_ENTRIES;
    g_start[i] = fits ? (uint16_t)next : 0;
    if (fits) { next += c; slots += s; }
  }
}

void readSector(uint32_t lba, uint8_t *out) {
  memset(out, 0, SECTOR);
  if (lba == 0) { bootSector(out); return; }
  if (lba < ROOT_LBA) { uint32_t base = ((lba - FAT_LBA) % FAT_SECTORS) * SECTOR; for (uint32_t i = 0; i < SECTOR; i++) out[i] = fatByte(base + i); return; }
  if (lba < DATA_LBA) { rootSector(lba - ROOT_LBA, out); return; }
  if (lba >= TOTAL_SECTORS) return;
  uint32_t cl = lba - DATA_LBA + 2;
  uint32_t ic = clustersOf(g_infoLen);
  if (cl >= INFO_START && cl < INFO_START + ic) { infoText(out, (cl - INFO_START) * SECTOR); return; }
  for (int i = 0; i < g_n; i++) {
    uint32_t s = g_start[i], c = clustersOf(g_e[i].len);
    if (s && cl >= s && cl < s + c) {
      uint32_t off = (cl - s) * SECTOR, k = g_e[i].len - off; if (k > SECTOR) k = SECTOR;
      memcpy(out, dump_store::data(g_e[i]) + off, k);
      return;
    }
  }
}

}  // namespace drive_fat
