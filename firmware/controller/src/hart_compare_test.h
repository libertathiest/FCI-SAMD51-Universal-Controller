// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#pragma once
#include <stdint.h>

// Isolated, read-only test. The host can inspect counters[] through the debugger.
namespace hart_compare_test {
constexpr uint8_t COMMAND_COUNT = 12;
constexpr uint8_t ROUNDS = 10;
struct Entry {
  uint32_t sent, ok, commandError, remoteError, timeout;
  uint32_t uartError, checksumError, otherError, lostBytes, rxParity, rxFraming;
  uint32_t lastResult, lastCommand, lastResponse, lastDeviceStatus, lastLength;
};
extern Entry counters[COMMAND_COUNT];
struct Progress { uint32_t sent, completed, ok, failed; uint8_t round, command; bool done; };
uint8_t command(uint8_t index);
void begin();
void service();
void end();
Progress progress();
}
