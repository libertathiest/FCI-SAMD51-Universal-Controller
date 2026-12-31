// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Frame-level trace for the HART link, over SEGGER RTT on the J-Link (J3).
// Read it on the Mac with tools/fs10_log.sh, same as the FS10 and ST51 logs.
//
// rtt_tee logs one byte at a time, which suits the ASCII meter protocols. HART
// is binary, so every byte would come out as \xNN and a frame would span lines.
// This logs whole frames as hex instead, with the outcome on the end:
//
//   12345 HTX> FF FF FF FF FF 82 1A 05 0A F0 4D 03 00 9A
//   12412 HRX> FF FF FF FF FF 86 1A 05 0A F0 4D 03 1A 00 00 ... 7C
//   12413 H!>  ok cmd 3 rc 0 st 0 len 24
//   12800 H!>  timeout 0 bytes, try 2 of 3
//
// Compiles to nothing on the host (unit tests and the screen preview), so the
// same sources build everywhere. Never blocks: RTT drops output when its buffer
// is full, so an unattached J-Link costs nothing.
#pragma once
#include <stdint.h>

#if defined(FB_HOST) || defined(HART_NO_RTT)

namespace hart_log {
inline void frame(char, const uint8_t *, uint16_t) {}
inline void note(const char *) {}
inline void note2(const char *, long, long) {}
}  // namespace hart_log

#else

#include <Arduino.h>
#include <stdio.h>
#include "rtt/SEGGER_RTT.h"

namespace hart_log {

constexpr uint16_t MAX_SHOWN = 48;        // longest frame we print in full

inline void frame(char dir, const uint8_t *d, uint16_t n) {
  char out[3 * MAX_SHOWN + 32];
  int k = snprintf(out, sizeof out, "%10lu H%cX> ", (unsigned long)millis(), dir);
  uint16_t shown = n > MAX_SHOWN ? MAX_SHOWN : n;
  for (uint16_t i = 0; i < shown; ++i) k += snprintf(out + k, sizeof out - k, "%02X ", d[i]);
  if (shown < n) k += snprintf(out + k, sizeof out - k, "... (%u bytes)", (unsigned)n);
  out[k++] = '\n';
  SEGGER_RTT_Write(0, out, k);
}

inline void note(const char *s) {
  char out[96];
  int k = snprintf(out, sizeof out, "%10lu H!>  %s\n", (unsigned long)millis(), s);
  SEGGER_RTT_Write(0, out, k);
}

inline void note2(const char *s, long a, long b) {
  char out[96];
  int k = snprintf(out, sizeof out, "%10lu H!>  %s %ld %ld\n", (unsigned long)millis(), s, a, b);
  SEGGER_RTT_Write(0, out, k);
}

}  // namespace hart_log

#endif
