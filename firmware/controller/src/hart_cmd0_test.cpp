// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#ifdef HART_CMD0_TEST
#include "hart_cmd0_test.h"
#include "hart_frame.h"
#include "hart_log.h"

namespace hart_cmd0_test {
namespace {
namespace F = hart::frame;
Status counts{};
F::Reply reply;
bool pending = false;
}

void begin() {
  F::begin(F::MASTER_SECONDARY);
  F::clearStats();
  F::setPreamble(5);
  counts = {};
  pending = false;
  hart_log::note("CMD0 test: read-only polling address 0, five preambles, 400ms quiet");
}

void service() {
  if (pending) {
    const auto r = F::poll(reply);
    if (r == F::PENDING) return;
    pending = false;
    if (r == F::OK && reply.respCode == 0) {
      ++counts.successes;
      hart_log::note2("CMD0 test successes / errors", counts.successes, counts.errors);
    } else if (r == F::TIMEOUT) {
      ++counts.timeouts;
    } else {
      ++counts.errors;
      counts.lastError = r;
      counts.lastCommand = reply.cmd;
      counts.lastResponse = reply.respCode;
      hart_log::note2("CMD0 test error cmd / rc", reply.cmd, reply.respCode);
    }
  }
  if (F::request(F::pollingAddress(0), 0)) pending = true;
}

void end() { F::end(); pending = false; }
Status status() {
  counts.sent = F::stats().sent; // count actual transmissions, not queued requests
  return counts;
}
}
#endif
