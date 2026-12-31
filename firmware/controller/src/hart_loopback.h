// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#pragma once
#include <stdint.h>

// Dedicated bench image only: repeats the exact read-only long request already
// observed on this meter. The target is a test fixture, not a detected identity.
namespace hart_loopback {
struct Stats {
  uint32_t sent, matched, noEcho, mismatch, uartError;
  uint16_t lastBytes;
  uint32_t shortSent, shortMatched, longSent, longMatched;
  uint32_t shortNoEcho, longNoEcho, shortMismatch, longMismatch;
};
void begin();
void service();
void end();
Stats stats();
}
