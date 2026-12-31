// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#ifdef HART_LONG_LOOPBACK
#ifndef HART_HW_UART
#error "Long loopback requires the dedicated hardware-UART HART board"
#endif
#include "hart_loopback.h"
#include "hart_frame.h"
#include "hart_uart.h"
#include "hart_log.h"
#include <Arduino.h>

namespace hart_loopback {
namespace {
namespace F = hart::frame;
Stats counts{};
bool waiting = false, compared = false;
bool shortRequest = false, nextShort = false;
uint32_t nextMs = 0;
uint32_t sentAtStart = 0;
F::Reply reply;

// Captured command 3: twenty FF preambles followed by these nine bytes.
constexpr uint8_t PACKET[] = {0x82, 0x26, 0x7F, 0x0A, 0x0F, 0x2A, 0x03, 0x00, 0xF7};
constexpr uint16_t LENGTH = 20 + sizeof PACKET;
constexpr uint8_t SHORT_PACKET[] = {0x02, 0x00, 0x00, 0x00, 0x02};

void compareEcho() {
  hart::TxEcho echo;
  hart::txEcho(echo);
  counts.lastBytes = echo.count;
  if (!echo.count) {
    ++counts.noEcho;
    if (shortRequest) ++counts.shortNoEcho; else ++counts.longNoEcho;
    return;
  }
  const uint16_t length = shortRequest ? 10 : LENGTH;
  const uint16_t preambles = shortRequest ? 5 : 20;
  const uint8_t *packet = shortRequest ? SHORT_PACKET : PACKET;
  bool correct = echo.count == length && !echo.dropped;
  bool errors = echo.parity || echo.framing || echo.overrun;
  for (uint16_t i = 0; i < echo.count && i < hart::TX_ECHO_MAX; ++i) {
    if (echo.err[i]) errors = true;
    const uint8_t expected = i < preambles ? 0xFF : i < length ? packet[i - preambles] : 0;
    if (echo.data[i] != expected) correct = false;
  }
  if (errors) ++counts.uartError;
  if (correct && !errors) {
    ++counts.matched;
    if (shortRequest) ++counts.shortMatched; else ++counts.longMatched;
  } else {
    ++counts.mismatch;
    if (shortRequest) ++counts.shortMismatch; else ++counts.longMismatch;
  }
  hart_log::note2("long self-test matched / mismatch", counts.matched, counts.mismatch);
}
}

void begin() {
  F::begin(F::MASTER_SECONDARY);
  F::setPreamble(20);
  counts = Stats{};
  waiting = compared = false;
  shortRequest = nextShort = false;
  nextMs = millis();
  hart_log::note("Alternating long command 3 / short command 0; echo is not a meter reply");
}

void service() {
  const uint32_t now = millis();
  if (waiting) {
    const auto result = F::poll(reply);
    if (!compared && F::stats().sent != sentAtStart && !hart::txBusy()) { compareEcho(); compared = true; }
    if (result == F::PENDING) return;
    waiting = false;
    nextMs = now + 20;
  }
  if ((int32_t)(now - nextMs) < 0) return;
  F::Address address;
  address.longForm = true;
  address.unique[0] = 0x26; address.unique[1] = 0x7F;
  address.unique[2] = 0x0A; address.unique[3] = 0x0F; address.unique[4] = 0x2A;
  F::setPreamble(nextShort ? 5 : 20);
  sentAtStart = F::stats().sent;
  if (F::request(nextShort ? F::pollingAddress(0) : address, nextShort ? 0 : 3)) {
    ++counts.sent;
    shortRequest = nextShort;
    if (shortRequest) ++counts.shortSent; else ++counts.longSent;
    nextShort = !nextShort;
    waiting = true;
    compared = false;
  }
}

void end() { F::end(); waiting = false; }
Stats stats() { return counts; }
}
#endif
