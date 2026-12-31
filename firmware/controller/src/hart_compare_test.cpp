// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#ifdef HART_COMPARE_TEST
#include "hart_compare_test.h"
#include "hart_frame.h"
#include "hart_uart.h"
#include "hart_log.h"

namespace hart_compare_test {
Entry counters[COMMAND_COUNT]{};
namespace {
namespace F = hart::frame;
constexpr uint8_t COMMANDS[COMMAND_COUNT] = {0, 1, 2, 3, 9, 12, 13, 14, 15, 20, 48, 170};
constexpr uint8_t UNIQUE[5] = {0x26, 0x7F, 0x0A, 0x0F, 0x2A};
constexpr uint8_t TEMPERATURE = 5; // CMD9, one requested device-variable slot
uint8_t index = 0, rounds = 0;
bool pending = false, counted = false;
uint32_t beforeSent = 0;
hart::Stats beforeUart{};
F::Reply reply;
}

uint8_t command(uint8_t i) { return i < COMMAND_COUNT ? COMMANDS[i] : 0; }

void begin() {
  F::begin(F::MASTER_SECONDARY);
  F::clearStats();
  F::setPreamble(20); // same preamble for every request
  for (auto &c : counters) c = {};
  index = rounds = 0;
  pending = counted = false;
  hart_log::note("COMPARE start: 12 read commands, 10 rounds, 20 preambles");
}

void service() {
  if (rounds >= ROUNDS) return;
  Entry &c = counters[index];
  if (pending) {
    const auto r = F::poll(reply);
    if (!counted && F::stats().sent != beforeSent) { ++c.sent; counted = true; }
    if (r == F::PENDING) return;
    pending = false;
    const auto nowUart = hart::stats();
    c.lostBytes += nowUart.lost - beforeUart.lost;
    c.rxParity += nowUart.parity - beforeUart.parity;
    c.rxFraming += nowUart.framing - beforeUart.framing;
    c.lastResult = r;
    c.lastCommand = reply.cmd;
    c.lastResponse = reply.respCode;
    c.lastDeviceStatus = reply.devStatus;
    c.lastLength = reply.len;
    switch (r) {
      case F::OK: if (reply.respCode == 0) ++c.ok; else ++c.commandError; break;
      case F::REMOTE_COMM_ERROR: ++c.remoteError; break;
      case F::TIMEOUT: ++c.timeout; break;
      case F::UART_ERROR: ++c.uartError; break;
      case F::BAD_CHECKSUM: ++c.checksumError; break;
      default: ++c.otherError; break;
    }
    hart_log::note2("COMPARE cmd / result", COMMANDS[index], r);
    hart_log::note2("COMPARE response / status", reply.respCode, reply.devStatus);
    if (++index == COMMAND_COUNT) { index = 0; ++rounds; }
    if (rounds >= ROUNDS) { hart_log::note("COMPARE finished"); return; }
  }

  F::Address a;
  if (COMMANDS[index] == 0) a = F::pollingAddress(0);
  else { a.longForm = true; for (uint8_t i = 0; i < 5; ++i) a.unique[i] = UNIQUE[i]; }
  beforeSent = F::stats().sent;
  beforeUart = hart::stats();
  counted = false;
  const uint8_t *data = COMMANDS[index] == 9 ? &TEMPERATURE : nullptr;
  const uint8_t length = COMMANDS[index] == 9 ? 1 : 0;
  if (F::request(a, COMMANDS[index], data, length)) pending = true;
}

void end() { F::end(); pending = false; }

Progress progress() {
  Progress p{};
  for (const auto &c : counters) {
    p.sent += c.sent;
    p.ok += c.ok;
    const uint32_t errors = c.commandError + c.remoteError + c.timeout + c.uartError + c.checksumError + c.otherError;
    p.failed += errors;
    p.completed += c.ok + errors;
  }
  p.round = rounds; p.command = COMMANDS[index]; p.done = rounds >= ROUNDS;
  return p;
}
}
#endif
