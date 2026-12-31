// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#include "hart_frame.h"
#include "hart_uart.h"
#include "hart_log.h"
#include <Arduino.h>

namespace hart {
namespace frame {

namespace {

// Timing. The 300 ms reply timeout is a local default, not a claim about the
// device's allowed response time. Once bytes are arriving, a
// gap of more than ten character times (a character is 9.2 ms at 1200 baud)
// means the frame ended early.
constexpr uint32_t REPLY_TIMEOUT_MS = 300;
#ifdef HART_BOARD
// Adjustable through the debugger for controlled 300 ms versus late-reply tests.
// Keep the ordinary firmware's timing unchanged.
volatile uint32_t benchReplyTimeoutMs = REPLY_TIMEOUT_MS;
#endif
constexpr uint32_t GAP_TIMEOUT_MS   = 100;
// Twenty supported preamble bytes take about 184 ms at 1200 baud. Allow
// 250 ms after the reply deadline to finish acquiring a late preamble.
constexpr uint32_t ACQUIRE_TIMEOUT_MS = 250;
// Conservatively wait for a quiet link before each request, including retries.
// This is a simple guard, not a complete HART multi-master token implementation.
constexpr uint32_t QUIET_MS = 400;
#ifdef HART_BOARD
// Debugger-only A/B control on an isolated bench. Restore to 400 after testing.
volatile uint32_t benchQuietMs = QUIET_MS;
#endif

enum State : uint8_t { S_OFF, S_IDLE, S_QUIET, S_TX, S_WAIT, S_RX, S_DONE };

State state = S_OFF;
uint8_t masterBit = MASTER_SECONDARY;
uint8_t preambleCount = PREAMBLE_MIN;
Result result = PENDING;
Reply reply;
Stats st{};

uint32_t markMs = 0;          // start of the reply wait, or the last byte received
uint32_t replyWaitStartMs = 0;
uint32_t replyWaitStartUs = 0;
uint8_t txCmd = 0;
uint8_t txAddress[5] = {};
uint8_t txAddrLen = 0;
uint8_t txBuffer[hart::TX_MAX];
uint16_t txLength = 0;
uint32_t quietSinceMs = 0, quietCarrierCount = 0;
bool quietCarrierHigh = false;
bool quietTxBusy = false;

// Receive accumulator.  We keep the raw frame from the delimiter onward so the
// checksum can be taken over exactly the bytes the device sent.
constexpr uint16_t RX_MAX = 16 + MAX_DATA;
uint8_t rx[RX_MAX];
uint16_t rxLen = 0;
bool sawDelimiter = false;
uint8_t preambleRun = 0;      // consecutive clean 0xFF bytes before the delimiter
bool sawPreambleByte = false;
uint8_t addrLen = 0, expansion = 0;
uint16_t expectLen = 0;       // total frame length once the byte count is known, 0 = not yet

void resetRx() {
  rxLen = 0; sawDelimiter = false; preambleRun = 0; sawPreambleByte = false;
  addrLen = 0; expansion = 0; expectLen = 0;
}

void finish(Result r) {
  result = r;
  state = S_DONE;
  if (rxLen) hart_log::frame('R', rx, rxLen);
  switch (r) {
    case OK:           st.replies++;  hart_log::note2("ok  cmd, rc", reply.cmd, reply.respCode); break;
    case TIMEOUT:      st.timeouts++; hart_log::note2("timeout  bytes, expected", rxLen, expectLen); break;
    case BAD_CHECKSUM: st.checksum++; hart_log::note("bad checksum"); break;
    case BAD_FRAME:    st.framing++;  hart_log::note2("bad frame  len, addrLen", rxLen, addrLen); break;
    case UART_ERROR:   st.framing++;  hart_log::note("uart error: parity or framing on a received byte"); break;
    case REMOTE_COMM_ERROR: hart_log::note2("remote comm error cmd, rc", reply.cmd, reply.respCode); break;
    case UNEXPECTED_REPLY:  hart_log::note2("unexpected reply cmd, expected", reply.cmd, txCmd); break;
    default: break;
  }
#ifdef HART_BOARD
  const auto t = hart::modemTiming();
  hart_log::note2("timing TX us / max tick us", t.txFinishedUs - t.txStartedUs, t.maxTxTickUs);
  hart_log::note2("timing TX data / postamble us", (uint32_t)(t.txDataFinishedUs - t.txStartedUs), (uint32_t)(t.txFinishedUs - t.txDataFinishedUs));
  hart_log::note2("timing last RX / prior gap us", t.lastByteUs ? (long)(uint32_t)(t.lastByteUs - t.txFinishedUs) : -1L, t.priorLastByteUs ? (long)(uint32_t)(t.txStartedUs - t.priorLastByteUs) : -1L);
  hart_log::note2("timing CD delay us / RX edges", t.firstCarrierUs ? t.firstCarrierUs - t.txFinishedUs : -1L, t.rxEdges);
  hart_log::note2("timing first byte us / RX bytes", t.firstByteUs ? t.firstByteUs - t.txFinishedUs : -1L, t.rxBytes);
#endif
}

// Pull the frame apart once enough bytes have landed.  Returns false while it
// still needs more.
bool tryParse() {
  if (rxLen < 1) return false;
  uint8_t delim = rx[0];
  uint8_t type = delim & 0x07;
  if (type != FT_ACK && type != FT_BACK) { finish(BAD_FRAME); return true; }
  addrLen = (delim & 0x80) ? 5 : 1;
  expansion = (delim >> 5) & 0x03;

  uint16_t head = 1 + addrLen + expansion;     // up to and including the expansion bytes
  if (rxLen < head + 2) return false;          // need command and byte count
  uint8_t cmd = rx[head];
  uint8_t count = rx[head + 1];
  if (count < 2) { finish(BAD_FRAME); return true; }        // every reply carries two status bytes
  if (count - 2 > MAX_DATA) { finish(BAD_FRAME); return true; }

  uint16_t total = head + 2 + count + 1;       // + payload + checksum
  if (total > RX_MAX) { finish(BAD_FRAME); return true; }
  expectLen = total;
  if (rxLen < total) return false;

  uint8_t sum = 0;
  for (uint16_t i = 0; i < total - 1; ++i) sum ^= rx[i];
  if (sum != rx[total - 1]) { finish(BAD_CHECKSUM); return true; }

  reply.cmd = cmd;
  reply.respCode = rx[head + 2];
  reply.devStatus = rx[head + 3];
  reply.len = (uint8_t)(count - 2);
  for (uint8_t i = 0; i < reply.len; ++i) reply.data[i] = rx[head + 4 + i];

  // A BACK is unsolicited burst traffic, not the reply to this request.
  if (type == FT_BACK) { finish(UNEXPECTED_REPLY); return true; }

  // A damaged request can make the device echo a damaged command/address in
  // its communication-error ACK. Keep the decoded error for diagnosis even
  // if it cannot be correlated confidently with this request.
  if (reply.commError()) { finish(REMOTE_COMM_ERROR); return true; }

  // Bit 6 is the device's burst-mode indication, not part of its identity.
  // Compare the master bit and all address bits, and require the same form.
  bool matched = addrLen == txAddrLen && cmd == txCmd;
  if (matched && (rx[1] & 0xBF) != (txAddress[0] & 0xBF)) matched = false;
  for (uint8_t i = 1; matched && i < addrLen; ++i)
    if (rx[1 + i] != txAddress[i]) matched = false;
  if (!matched) { finish(UNEXPECTED_REPLY); return true; }
  finish(OK);
  return true;
}

}  // namespace

void begin(uint8_t mb) {
  masterBit = mb & 0x80;
  preambleCount = PREAMBLE_MIN;
  hart::begin();
  resetRx();
  state = S_IDLE;
  result = PENDING;
}

void end() { hart::end(); state = S_OFF; }
bool running() { return state != S_OFF; }

void setPreamble(uint8_t count) {
  if (count < PREAMBLE_MIN) count = PREAMBLE_MIN;
  if (count > PREAMBLE_MAX) count = PREAMBLE_MAX;
  preambleCount = count;
}
uint8_t preamble() { return preambleCount; }

bool busy() { return state == S_QUIET || state == S_TX || state == S_WAIT || state == S_RX; }

void cancel() {
  if (state == S_OFF) return;
  resetRx();
  state = S_IDLE;
  result = PENDING;
}

bool request(const Address &a, uint8_t cmd, const uint8_t *data, uint8_t len) {
  if (state == S_OFF || busy()) return false;
  if (len > MAX_DATA) return false;

  uint8_t *const buf = txBuffer;
  uint16_t n = 0;
  for (uint8_t i = 0; i < preambleCount; ++i) buf[n++] = 0xFF;

  uint16_t start = n;                          // checksum starts at the delimiter
  buf[n++] = (uint8_t)(FT_STX | (a.longForm ? 0x80 : 0x00));
  if (a.longForm) {
    buf[n++] = (uint8_t)((a.unique[0] & 0x3F) | masterBit);   // burst bit stays clear
    for (uint8_t i = 1; i < 5; ++i) buf[n++] = a.unique[i];
  } else {
    buf[n++] = (uint8_t)((a.poll & 0x3F) | masterBit);
  }
  buf[n++] = cmd;
  buf[n++] = len;
  for (uint8_t i = 0; i < len; ++i) buf[n++] = data[i];

  uint8_t sum = 0;
  for (uint16_t i = start; i < n; ++i) sum ^= buf[i];
  buf[n++] = sum;

  txCmd = cmd;
  txAddrLen = a.longForm ? 5 : 1;
  for (uint8_t i = 0; i < txAddrLen; ++i) txAddress[i] = buf[start + 1 + i];
  reply = Reply{};
  resetRx();
  result = PENDING;
  txLength = n;
  // Starting the timer at acceptance makes this conservative even when the
  // previous response or transmission ended just before this call.
  quietCarrierCount = hart::carrierCount();
  quietCarrierHigh = hart::carrier();
  quietTxBusy = hart::txBusy();
  quietSinceMs = millis();
  state = S_QUIET;
  return true;
}

Result poll(Reply &out) {
  switch (state) {
    case S_OFF:
      return NOT_RUNNING;

    case S_IDLE:
      return result;                           // whatever the last transaction left

    case S_QUIET: {
      // Drain old replies and other traffic without treating them as this
      // request's response. A carrier edge counter catches bursts between UI
      // service calls, even if no complete UART byte was received.
      bool activity = false;
      hart::Byte b;
      while (hart::read(b)) activity = true;
      const uint32_t carrierCount = hart::carrierCount();
      if (carrierCount != quietCarrierCount) activity = true;
      quietCarrierCount = carrierCount;
      const bool carrierHigh = hart::carrier();
      // Also restart when a previously observed carrier disappears: the
      // falling edge could have happened just before this service call.
      if (carrierHigh || quietCarrierHigh) activity = true;
      quietCarrierHigh = carrierHigh;
      // cancel() may be called while a prior hardware transmission is still
      // finishing; do not count that transmission as quiet time.
      const bool txBusy = hart::txBusy();
      if (txBusy || quietTxBusy) activity = true;
      quietTxBusy = txBusy;
      const uint32_t now = millis();
      if (activity) quietSinceMs = now;
      uint32_t quietMs = QUIET_MS;
#ifdef HART_BOARD
      if (benchQuietMs <= 2000) quietMs = benchQuietMs;
#endif
      // A strict comparison adds one timer tick to cover millis() rounding.
      if (activity || (quietMs && (uint32_t)(now - quietSinceMs) <= quietMs)) return PENDING;
      if (!hart::send(txBuffer, txLength)) return PENDING;
      hart_log::frame('T', txBuffer, txLength);
      state = S_TX;
      ++st.sent;
      return PENDING;
    }

    case S_TX:
      if (hart::txBusy()) return PENDING;
#ifdef HART_HW_UART
      {
        hart::TxEcho echo;
        hart::txEcho(echo);
        hart_log::note2("TX echo bytes / dropped", echo.count, echo.dropped);
        if (echo.count || echo.dropped) {
          hart_log::frame('E', echo.data, echo.count);
          hart_log::note2("TX echo parity / framing", echo.parity, echo.framing);
          hart_log::note2("TX echo overrun / CD bytes", echo.overrun, echo.cdBytes);
          if (echo.parity || echo.framing || echo.overrun) hart_log::frame('F', echo.err, echo.count);
        }
      }
#endif
      // TC1 has already switched to receive. A delayed main-loop pass may find
      // a legitimate reply in the ring; preserve it and parse it on the next pass.
      replyWaitStartMs = markMs = millis();
      replyWaitStartUs = micros();
      state = S_WAIT;
      return PENDING;

    case S_WAIT:
    case S_RX: {
      uint32_t replyLimitMs = REPLY_TIMEOUT_MS;
#ifdef HART_BOARD
      if (benchReplyTimeoutMs >= 300 && benchReplyTimeoutMs <= 2000)
        replyLimitMs = benchReplyTimeoutMs;
#endif
      hart::Byte b;
      while (hart::read(b)) {
        markMs = millis();
        if (!sawDelimiter) {
          // The modem may lock partway into the first preamble character and
          // report a framing/parity error. Ignore that and unrelated noise
          // until two clean, consecutive preamble characters precede a reply
          // delimiter; errors after the delimiter invalidate the frame.
          if (b.err) { preambleRun = 0; continue; }
          if (b.data == 0xFF) {
            // Use the byte's receive timestamp, not main-loop service time:
            // a valid reply may have been buffered while the display drew.
            // Negative elapsed time means it arrived before S_TX was polled.
            const int32_t elapsedUs = (int32_t)(b.us - replyWaitStartUs);
            if (!sawPreambleByte && elapsedUs > (int32_t)(replyLimitMs * 1000u)) {
              preambleRun = 0;
              continue;
            }
            sawPreambleByte = true;
            if (preambleRun < 2) ++preambleRun;
            continue;
          }
          const uint8_t type = b.data & 0x07;
          if (preambleRun < 2 || (type != FT_ACK && type != FT_BACK)) {
            preambleRun = 0;
            continue;
          }
          sawDelimiter = true;
          state = S_RX;
        }
        if (b.err) { finish(UART_ERROR); break; }
        if (rxLen < RX_MAX) rx[rxLen++] = b.data;
        else { finish(BAD_FRAME); break; }
        if (tryParse()) break;
      }
      if (state == S_DONE) break;
      uint32_t limit = (state == S_WAIT) ? replyLimitMs : GAP_TIMEOUT_MS;
      // Ignore noise while waiting without allowing it to extend the normal
      // reply timeout. A clean preamble byte may be the start of a valid reply
      // near that deadline, so allow acquisition to finish, but impose an
      // absolute cap rather than resetting the clock for every noisy byte.
      if (state == S_WAIT && sawPreambleByte) limit += ACQUIRE_TIMEOUT_MS;
      const uint32_t referenceMs = state == S_WAIT ? replyWaitStartMs : markMs;
      if ((uint32_t)(millis() - referenceMs) > limit) finish(TIMEOUT);
      if (state != S_DONE) return PENDING;
      break;
    }

    case S_DONE:
      break;
  }

  out = reply;
  state = S_IDLE;
  return result;
}

Address pollingAddress(uint8_t p) {
  Address a;
  a.longForm = false;
  a.poll = p & 0x3F;
  return a;
}

Address uniqueAddress(const Identity &id) {
  Address a;
  a.longForm = true;
  a.unique[0] = id.expandedType[0];
  a.unique[1] = id.expandedType[1];
  a.unique[2] = id.deviceId[0];
  a.unique[3] = id.deviceId[1];
  a.unique[4] = id.deviceId[2];
  return a;
}

bool parseIdentity(const Reply &r, Identity &id) {
  // Command 0 payload: 254, mfr, device type, preamble count, universal rev,
  // device rev, software rev, hardware rev/signalling, flags, device id (3).
  if (r.len < 12) { id.valid = false; return false; }
  id.manufacturer  = r.data[1];
  id.deviceType    = r.data[2];
  id.preambleCount = r.data[3];
  id.universalRev  = r.data[4];
  id.deviceRev     = r.data[5];
  id.softwareRev   = r.data[6];
  id.deviceId[0]   = r.data[9];
  id.deviceId[1]   = r.data[10];
  id.deviceId[2]   = r.data[11];
  // Expanded device type for the long address: HART 6+ sends it at bytes 1..2,
  // which for a HART 5 device is simply {manufacturer, device type}.
  id.expandedType[0] = r.data[1];
  id.expandedType[1] = r.data[2];
  id.valid = true;
  return true;
}

Stats stats() { return st; }
void clearStats() { st = Stats{}; }

}  // namespace frame
}  // namespace hart
