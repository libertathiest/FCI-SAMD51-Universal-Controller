// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#pragma once
#include <stdint.h>

namespace rs485 {

constexpr uint32_t BAUDS[] = { 1200, 2400, 4800, 9600, 19200, 38400, 45450, 57600, 93750, 115200, 187500, 500000, 1500000 };
constexpr unsigned N_BAUDS = sizeof BAUDS / sizeof BAUDS[0];       // includes the PROFIBUS rates up to 1.5 Mbit/s
enum Format : uint8_t { F_8N1, F_8E1, F_8O1, N_FORMATS };           // PROFIBUS DP: 8E1, Modbus RTU: 8N1 (or 8E1)
const char *formatName(Format f);

struct Byte { uint8_t data; uint8_t err; uint32_t us; };            // err: bit0 parity, bit1 framing, bit2 hardware overrun
struct Stats { uint32_t bytes, parity, framing, overrun, lost; };   // lost = dropped because the software ring was full

void begin(uint32_t baud, Format f);   // (re)start listening; clears the ring, keeps the counters
// Single-shot, <=32 bytes. Caller explicitly authorizes bench transmission.
// poll() advances TX without blocking; timeout/end always release DE.
enum TxState : uint8_t { TX_IDLE, TX_BUSY, TX_DONE, TX_TIMEOUT };
bool send(const uint8_t *data, uint8_t len, bool selfEcho);
void poll();
TxState txState();
void end();                            // stop, give SERCOM5 back to Serial2
bool read(Byte &b);                    // oldest unread byte, false if none
Stats stats();
void clearStats();

}  // namespace rs485
