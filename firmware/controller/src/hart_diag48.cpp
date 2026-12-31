// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#ifdef HART_DIAG48
#include "hart_diag48.h"
#include "hart_frame.h"
#include "hart_log.h"
#include <Arduino.h>
namespace hart_diag48 {
namespace {
namespace F = hart::frame;
Status state{}; F::Reply reply; bool pending = false; uint32_t nextMs = 0;
}
void begin() { F::begin(F::MASTER_SECONDARY); F::setPreamble(20); state = {}; pending = false; nextMs = millis(); }
void service() {
  if (state.successes) return;
  const uint32_t now = millis();
  if (pending) {
    const auto r = F::poll(reply);
    if (r == F::PENDING) return;
    pending = false;
    if (r == F::OK && reply.cmd == 48 && reply.respCode == 0 && !reply.commError()) {
      state.response = reply.respCode; state.deviceStatus = reply.devStatus; state.length = reply.len;
      for (uint8_t i=0; i<reply.len; ++i) state.data[i] = reply.data[i];
      ++state.successes;
      hart_log::frame('D', state.data, state.length);
      hart_log::note2("command 48 success status / bytes", state.deviceStatus, state.length);
      return;
    }
    if (r == F::TIMEOUT) ++state.timeouts;
    else {
      ++state.errors;
      state.lastError = r;
      state.errorCommand = reply.cmd;
      state.errorResponse = reply.respCode;
    }
    nextMs = now + 250;
  }
  if ((int32_t)(now-nextMs) < 0) return;
  F::Address address; address.longForm = true;
  address.unique[0]=0x26; address.unique[1]=0x7f; address.unique[2]=0x0a; address.unique[3]=0x0f; address.unique[4]=0x2a;
  if (F::request(address, 48)) { ++state.sent; pending = true; }
}
void end() { F::end(); pending = false; }
Status status() { return state; }
}
#endif
