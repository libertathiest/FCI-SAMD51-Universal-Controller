// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// UART for the HART modem: 1200 baud, 8 data bits, odd parity, 1 stop
// bit, with RTS turnaround.
//
// Rev A has no spare SERCOM -- PA00/PA01 mux only to SERCOM1 (RS-232) and PB23
// only to SERCOM1/SERCOM5 (RS-485) -- so HART is bit-banged on the three spare
// pins of J6 instead: J6-3 RTS, J6-4 transmit, J6-5 receive. Controller TX
// feeds the modem's TXD input; controller RX reads the modem's RXD output.
// TC1 ticks at 16x the bit rate
// (19.2 kHz) and the ISR runs both directions.  See
// docs/design-notes/2026-11-05_hart-evaluator.md.
// Dedicated HART_HW_UART bench build instead borrows SERCOM1 while RS-232 is
// inactive: PA00 TX -> modem TXD, PA01 RX <- modem RXD. Exchange brown/green.
//
// This layer moves bytes only.  Preamble, framing, addressing and checksum
// belong to the frame layer above it.
#pragma once
#include <stdint.h>

namespace hart {

constexpr uint32_t BAUD = 1200;
constexpr uint8_t OVERSAMPLE = 16;
constexpr uint16_t TX_MAX = 288;        // longest HART frame plus a long preamble

// err bits on a received byte
constexpr uint8_t ERR_PARITY  = 1 << 0;
constexpr uint8_t ERR_FRAMING = 1 << 1;

struct Byte { uint8_t data; uint8_t err; uint32_t us; };
struct Stats { uint32_t rxBytes, txBytes, parity, framing, lost, falseStart; };

void begin();                           // claim TC1 and the three pins, start listening
void end();                             // stop, release TX; keep RTS driven high (receive)

// Queue a whole frame.  Asserts RTS, lets the modem carrier settle, clocks the
// bytes out back to back, then releases RTS.  Receive is muted until the last
// stop bit has gone out, so we never hear our own carrier.
// False if a transmission is still running or len > TX_MAX.
bool send(const uint8_t *data, uint16_t len);
bool txBusy();

bool read(Byte &b);                     // oldest unread byte, false if none
void flushRx();                         // drop anything buffered (call before a new request)
bool carrier();                         // HART board: actual CD; ordinary Rev A: UART receive activity
#ifdef HART_BOARD
struct ModemSignals { bool cdHigh, rxdHigh, txdHigh, rtsLow; uint32_t rxEdges; };
ModemSignals modemSignals();             // HW build reads physical TXD; software build uses TXD latch; RTS uses latch
// Per-request bench evidence, captured by TC1 independently of display/main-loop work.
struct ModemTiming {
  uint32_t txStartedUs, txFinishedUs, firstCarrierUs, firstByteUs;
  uint32_t maxTxTickUs, maxRxTickUs, carrierTicks, rxEdges, rxBytes, carrierDrops;
  // Data-end is sampled at TX-complete; byte times are UART receive-complete.
  uint32_t txDataFinishedUs, lastByteUs, priorLastByteUs;
};
ModemTiming modemTiming();
#endif
#ifdef HART_HW_UART
// Separate capture of modem RXD while we transmit, for the AD5700 DUPLEX=B
// self-test. These bytes never enter the field-reply ring or its statistics.
constexpr uint16_t TX_ECHO_MAX = TX_MAX + 16;
struct TxEcho {
  uint16_t count, dropped, parity, framing, overrun, cdBytes;
  uint8_t data[TX_ECHO_MAX], err[TX_ECHO_MAX]; // err: parity=1, framing=2, overrun=4
};
void txEcho(TxEcho &out);                 // snapshot after txBusy() becomes false
#endif
uint32_t carrierCount();                 // HART board: rising CD events while receiving (zero on other boards)

// Bench aid: hold RTS asserted with the data line idle, so the modem emits a
// steady 1200 Hz mark tone instead of 105 ms bursts every 406 ms. A constant
// tone can be followed with a probe from the modem's HART OUT, through the
// coupling, onto the loop and back into HART IN — and if it is strong at the
// modem but weak across the sense resistor, the coupling is the problem rather
// than the meter. Receive is dead while this is on, by definition.
void holdCarrier(bool on);
bool carrierHeld();

Stats stats();
void clearStats();

}  // namespace hart
