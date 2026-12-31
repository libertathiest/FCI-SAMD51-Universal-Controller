// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#pragma once
#include <stdint.h>

// Dedicated read-only bench diagnostic, compiled only for HART_CMD0_TEST.
namespace hart_cmd0_test {
struct Status {
  uint32_t sent, successes, timeouts, errors;
  uint8_t lastError, lastCommand, lastResponse;
};
void begin();
void service();
void end();
Status status();
}
