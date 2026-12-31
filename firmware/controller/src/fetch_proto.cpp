// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#include "fetch_proto.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#ifndef DUMP_STORE_HOST
#include <Arduino.h>
#include "app.h"
#endif

namespace fetch_proto {
namespace {
void out(dump_store::Sink sink, void *ctx, const char *s) { sink(ctx, s, strlen(s)); }
bool eq(const char *a, const char *b) { while (*a && *b) { if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return false; a++; b++; } return !*a && !*b; }
}  // namespace

bool handle(const char *line, dump_store::Sink sink, void *ctx, const char *fwText) {
  while (*line == ' ' || *line == '\t') line++;
  char cmd[12] = ""; size_t k = 0;
  while (line[k] && line[k] != ' ' && line[k] != '\t' && k < sizeof cmd - 1) { cmd[k] = line[k]; k++; }
  cmd[k] = 0;
  const char *arg = line + k; while (*arg == ' ' || *arg == '\t') arg++;
  char b[96];

  if (eq(cmd, "PING")) { snprintf(b, sizeof b, "FCI-UC %s\r\n", fwText); out(sink, ctx, b); return true; }
  if (eq(cmd, "LIST")) {
    dump_store::Entry *e = dump_store::sharedList();   // the one list buffer (2 KB) shared with the Saved dumps screen and the USB drive
    int n = dump_store::list(e, dump_store::MAX_FILES), st51 = 0;
    for (int i = 0; i < n; i++) if (dump_store::isSt51(e[i])) st51++;   // the ST51 pages see ST51 dumps only (FS10 and AF88 files skipped)
    snprintf(b, sizeof b, "LIST %d\r\n", st51); out(sink, ctx, b);
    for (int i = 0; i < n; i++) if (dump_store::isSt51(e[i])) { snprintf(b, sizeof b, "%u\t%s\t%s\t%u\r\n", (unsigned)e[i].seq, e[i].serial, e[i].when, (unsigned)e[i].len); out(sink, ctx, b); }
    out(sink, ctx, "END\r\n");
    return true;
  }
  if (eq(cmd, "GET")) {
    char *end; unsigned long want = strtoul(arg, &end, 10);
    dump_store::Entry *e = dump_store::sharedList();   // the one list buffer (2 KB) shared with the Saved dumps screen and the USB drive
    int n = (end != arg) ? dump_store::list(e, dump_store::MAX_FILES) : 0;
    for (int i = 0; i < n; i++) if (e[i].seq == want && dump_store::isSt51(e[i])) {
      snprintf(b, sizeof b, "FILE %u %u\r\n", (unsigned)e[i].seq, (unsigned)e[i].len); out(sink, ctx, b);
      dump_store::read(e[i], sink, ctx);
      out(sink, ctx, "\r\nEND\r\n");
      return true;
    }
    out(sink, ctx, "ERR no such file\r\n");
    return true;
  }
  return false;
}

static Extra g_extra = nullptr;
void setExtra(Extra fn) { g_extra = fn; }
#ifdef DUMP_STORE_HOST
void service() {}
#else
void service() {
  static char buf[40]; static uint8_t len = 0;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (len) {
        buf[len] = 0; len = 0;
        if (!handle(buf, [](void *, const char *t, size_t n) { Serial.write((const uint8_t *)t, n); }, nullptr, FW_NUMBER " " __DATE__) && g_extra) g_extra(buf);
      }
    } else if (len < sizeof buf - 1) buf[len++] = c;
    else len = 0;                                           // too long to be a command: start over
  }
}
#endif

}  // namespace fetch_proto
