// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// HART frame layer: builds master requests, parses slave replies, and runs one
// transaction at a time without blocking.  Sits on hart_uart.cpp (1200 8-O-1).
//
// Frame on the wire:
//   preamble (5..20 x 0xFF) | delimiter | address (1 or 5) | [expansion]
//   | command | byte count | [data] | checksum
// The checksum is an XOR of every byte from the delimiter through the last data
// byte.  A reply's first two data bytes are the response code and the field
// device status; this layer strips them into Reply and hands back the rest.
//
// We are a SECONDARY master -- that is the convention for a handheld, and it
// keeps us out of the way of a DCS sitting on the same loop as primary.
#pragma once
#include <stdint.h>

namespace hart {
namespace frame {

constexpr uint8_t MASTER_PRIMARY   = 0x80;
constexpr uint8_t MASTER_SECONDARY = 0x00;

constexpr uint8_t PREAMBLE_MIN = 5, PREAMBLE_MAX = 20;
// What we SEND once connected: the device's own request is a minimum, and more preambles are always allowed.
// 2026-11-09, first ST80 session: it asks for 5, and at 5 it answered 11 of 133 frames, several of those with
// "parity + checksum error" status (0xC0 / 0xC8) - it was hearing our frames, damaged.  More preambles give
// its modem longer to lock onto our carrier before the delimiter.
constexpr uint8_t PREAMBLE_SEND = 20;
constexpr uint8_t MAX_DATA = 200;          // longest payload we will accept or send

// Frame type, delimiter bits 0..2
constexpr uint8_t FT_BACK = 1;             // burst-mode reply
constexpr uint8_t FT_STX  = 2;             // master to slave
constexpr uint8_t FT_ACK  = 6;             // slave to master

struct Address {
  bool longForm = false;
  uint8_t poll = 0;                        // short frame, 0..63
  uint8_t unique[5] = {0, 0, 0, 0, 0};     // long frame: device type (2) + device ID (3)
};

enum Result : uint8_t {
  PENDING,          // transaction still running
  OK,
  TIMEOUT,          // no reply, or the reply stopped mid-frame
  BAD_CHECKSUM,
  BAD_FRAME,        // delimiter or length was invalid
  UART_ERROR,       // parity or framing error on a received byte
  NOT_RUNNING,      // begin() has not been called
  REMOTE_COMM_ERROR, // valid ACK reports a communications error (reply is populated)
  UNEXPECTED_REPLY, // ACK is not for this request, or is a burst message
};

struct Reply {
  uint8_t cmd = 0;
  uint8_t respCode = 0;                    // 0 = success; bit 7 set means a comms error summary
  uint8_t devStatus = 0;                   // field device status
  uint8_t len = 0;                         // payload length, status bytes already removed
  uint8_t data[MAX_DATA] = {};
  bool commError() const { return respCode & 0x80; }
};

// A HART command 0 reply, the first thing we ask any meter.  Needed to build a
// long-frame address for everything after it.
struct Identity {
  uint8_t expandedType[2] = {0, 0};
  uint8_t manufacturer = 0;
  uint8_t deviceType = 0;
  uint8_t preambleCount = PREAMBLE_MIN;    // preambles THIS device wants from us
  uint8_t universalRev = 0, deviceRev = 0, softwareRev = 0;
  uint8_t deviceId[3] = {0, 0, 0};
  bool valid = false;
};

void begin(uint8_t masterBit = MASTER_SECONDARY);
void end();
bool running();

void setPreamble(uint8_t count);           // clamped to 5..20; command 0 tells us the right value
uint8_t preamble();

// Accept a transaction. Transmission begins after a nonblocking quiet period.
// False if one is already running, the payload is too long, or begin() has not
// been called. Poll until it stops returning PENDING.
bool request(const Address &a, uint8_t cmd, const uint8_t *data = nullptr, uint8_t len = 0);
Result poll(Reply &out);
bool busy();
void cancel();

// Convenience: the short-frame address every meter answers to out of the box.
Address pollingAddress(uint8_t poll = 0);
// Build the long-frame address from a command 0 reply.
Address uniqueAddress(const Identity &id);
// Parse a command 0 / command 11 reply.  False if it is not 12+ bytes.
bool parseIdentity(const Reply &r, Identity &id);

struct Stats { uint32_t sent, replies, timeouts, checksum, framing; };
Stats stats();
void clearStats();

}  // namespace frame
}  // namespace hart
