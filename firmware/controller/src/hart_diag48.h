// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#pragma once
#include <stdint.h>
namespace hart_diag48 {
struct Status {
  uint32_t sent, timeouts, errors, successes;
  uint8_t response, deviceStatus, length, data[200];
  uint8_t lastError, errorCommand, errorResponse;
};
void begin(); void service(); void end(); Status status();
}
