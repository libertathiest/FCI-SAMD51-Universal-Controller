// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Serial traffic log over SEGGER RTT (J-Link on J3, no USB needed).  Read it on the Mac with
// tools/fs10_log.sh.  One line per burst:  "<ms> <tag> <text>"  where tag is
//   PC>  PC software -> FS10 (through the USB bridge)
//   UC>  this controller -> FS10 (stand-alone monitor / programmer)
//   FS>  FS10 -> PC or controller   (ST>  ST51 meter -> controller, see meterTag())
// CR/LF are shown as \r \n; other control bytes as \xNN.  A line ends at CR/LF, after 40 ms of
// silence, when the direction changes, or when it is full.  Never blocks: RTT is set to skip
// output when the buffer is full (no J-Link attached costs nothing).
#pragma once
#include <Arduino.h>
#ifdef FB_HOST                                    // PC preview: no J-Link, the log goes nowhere
inline void SEGGER_RTT_Init() {}
inline unsigned SEGGER_RTT_Write(unsigned, const void *, unsigned n) { return n; }
#else
#include "rtt/SEGGER_RTT.h"
#endif

namespace rtt_tee {

constexpr uint8_t  MAX_TEXT = 96;
constexpr uint16_t GAP_MS   = 40;

struct Line { const char *tag; char text[MAX_TEXT]; uint8_t n; uint32_t t0, last; };
inline Line lines[3] = {{"PC>", {}, 0, 0, 0}, {"UC>", {}, 0, 0, 0}, {"FS>", {}, 0, 0, 0}};
enum { PC = 0, UC = 1, FS = 2 };
inline bool started = false;
inline void meterTag(const char *t) { lines[FS].tag = t; }   // the tag for what the meter sends back: "FS>" (FS10) or "ST>" (ST51)

inline void flush(Line &l) {
  if (!l.n) return;
  char out[MAX_TEXT + 24];
  int k = snprintf(out, sizeof out, "%10lu %s ", (unsigned long)l.t0, l.tag);
  memcpy(out + k, l.text, l.n); k += l.n; out[k++] = '\n';
  SEGGER_RTT_Write(0, out, k);
  l.n = 0;
}

inline void begin() {
  if (started) return;
  started = true;
  SEGGER_RTT_Init();
}

inline void put(Line &l, const char *s, uint8_t len) {
  if (l.n + len >= MAX_TEXT) flush(l);
  memcpy(l.text + l.n, s, len); l.n += len;
}

// Record one byte.  A change of direction flushes the other lines first so the log stays in order.
inline void byte(uint8_t dir, uint8_t b) {
  begin();
  uint32_t now = millis();
  for (uint8_t i = 0; i < 3; i++) if (i != dir) flush(lines[i]);
  Line &l = lines[dir];
  if (!l.n) l.t0 = now;
  l.last = now;
  if (b == '\r')      { put(l, "\\r", 2); }
  else if (b == '\n') { put(l, "\\n", 2); flush(l); }
  else if (b >= 32 && b < 127) { char c = (char)b; put(l, &c, 1); }
  else { char h[5]; put(l, h, snprintf(h, sizeof h, "\\x%02X", b)); }
}

inline void bytes(uint8_t dir, const char *s) { while (*s) byte(dir, (uint8_t)*s++); }

// Loop sense voltage sample for step-response timing: "<ms> LP> <volts>".  Divide by 0.150 for mA (uncalibrated).
inline void loopSample(float volts) {
  begin();
  char out[32];
  int k = snprintf(out, sizeof out, "%10lu LP> %.4f\n", (unsigned long)millis(), volts);
  SEGGER_RTT_Write(0, out, k);
}

// Call from the main loop: closes lines that have gone quiet.
inline void service() {
  if (!started) return;
  uint32_t now = millis();
  for (auto &l : lines) if (l.n && now - l.last >= GAP_MS) flush(l);
}

}  // namespace rtt_tee
