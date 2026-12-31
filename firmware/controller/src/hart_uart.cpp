// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#include "hart_uart.h"
#include <Arduino.h>
#ifdef HART_HW_UART
#if !defined(HART_BOARD) || defined(TFT_ON_J6)
#error "Hardware HART UART is restricted to the dedicated J7-display HART board"
#endif
#include "wiring_private.h"
#endif

// Software-UART pins for the existing bench cable. Port group 0 = PORTA, 1 = PORTB.
//   J6-3 PB23 -> modem RTS input, active low (UG-382 J3-5)
//   J6-4 PA01 -> modem TXD input (UG-382 J3-4): controller transmit
//   J6-5 PA00 <- modem RXD output (UG-382 J3-3): controller receive
// Swapped in firmware at the user's request instead of rewiring the cable.
// PA01 has external pull-up R29; PA00 uses the internal RX pull-up in begin().
// Use signal labels: older cable-sheet connector numbering is reversed.
// HART_HW_UART exchanges PA00/PA01 and requires exchanging brown/green at the modem.
#define RX_GRP 0
#ifdef HART_HW_UART
#define RX_BIT 1          // PA01 / SERCOM1.1: modem RXD; external pull-up R29
#else
#define RX_BIT 0          // PA00, J6-5
#endif
#define TX_GRP 0
#ifdef HART_HW_UART
#define TX_BIT 0          // PA00 / SERCOM1.0: modem TXD
#else
#define TX_BIT 1          // PA01, J6-4
#endif
#define RTS_GRP 1
#define RTS_BIT 23
#ifdef HART_BOARD
#define CD_GRP 0
#define CD_BIT 10         // PA10: J6-8 MISO; display SDO disconnected on this bench unit
#endif

namespace {

constexpr uint32_t TICK_HZ = hart::BAUD * hart::OVERSAMPLE;   // 19 200 Hz
constexpr uint8_t OS = hart::OVERSAMPLE;
constexpr uint8_t HALF = OS / 2;

// RTS brackets the UART data. Ordinary firmware retains the historical eight
// bit times on each side; a dedicated bench build can select a shorter value
// to compare carrier timing without changing production behavior.
#ifdef HART_BENCH_RTS_BITS
static_assert(HART_BENCH_RTS_BITS >= 1 && HART_BENCH_RTS_BITS <= 8,
              "Bench RTS timing must be between 1 and 8 bit times");
constexpr uint16_t RTS_BITS = HART_BENCH_RTS_BITS;
#else
constexpr uint16_t RTS_BITS = 8;
#endif
constexpr uint16_t WARMUP_TICKS = RTS_BITS * OS;
constexpr uint16_t TAIL_TICKS   = RTS_BITS * OS;

#ifdef HART_BOARD
inline bool cdPin() { return PORT->Group[CD_GRP].IN.reg & (1ul << CD_BIT); }
volatile uint32_t cdBursts = 0;
volatile bool cdWasHigh = false;
volatile uint32_t rxdEdges = 0;
volatile bool rxdWasHigh = true;
volatile hart::ModemTiming timing{};
uint32_t lastTickUs = 0;
#endif
inline bool rxPin() { return PORT->Group[RX_GRP].IN.reg & (1ul << RX_BIT); }
inline void txPin(bool high) {
  if (high) PORT->Group[TX_GRP].OUTSET.reg = 1ul << TX_BIT;
  else      PORT->Group[TX_GRP].OUTCLR.reg = 1ul << TX_BIT;
}
inline void rts(bool assert) {           // active low
  if (assert) PORT->Group[RTS_GRP].OUTCLR.reg = 1ul << RTS_BIT;
  else        PORT->Group[RTS_GRP].OUTSET.reg = 1ul << RTS_BIT;
}

// ---------------------------------------------------------------- receive
enum RxState : uint8_t { R_IDLE, R_START, R_DATA, R_PARITY, R_STOP };
volatile RxState rxState = R_IDLE;
volatile uint8_t rxPhase = 0, rxBitNo = 0, rxShift = 0, rxOnes = 0, rxErr = 0;

constexpr uint8_t RING = 64;             // one HART reply fits with room to spare
volatile hart::Byte ring[RING];
volatile uint8_t ringHead = 0, ringTail = 0;

// ---------------------------------------------------------------- transmit
enum TxState : uint8_t { T_IDLE, T_WARMUP, T_SENDING, T_TAIL };
volatile TxState txState = T_IDLE;
uint8_t txBuf[hart::TX_MAX];
volatile uint16_t txLen = 0, txIndex = 0;
volatile uint16_t txWait = 0;
volatile uint8_t txPhase = 0, txBitNo = 0;
volatile uint16_t txFrame = 0;           // 11 bits: start, 8 data LSB first, parity, stop

volatile hart::Stats st{};
volatile bool held = false;        // RTS actually parked on
volatile bool wantHeld = false;    // what the user asked for; applied once TX goes idle
#ifdef HART_HW_UART
// Serial1 is inactive in this dedicated board's HART mode. Its normal PA16/17
// routing is saved and disconnected, then restored on exit; no variant or
// other instrument driver changes are needed. TC1 polls the hardware byte
// registers every 52 us; the USART independently clocks every data/parity bit.
uint8_t savedRsPinCfg[2], savedRsMux;
uint32_t savedRsDir;
bool hardwareActive = false;
volatile hart::TxEcho echo{};
void discardHardwareRx() {
  while (SERCOM1->USART.INTFLAG.bit.RXC) (void)SERCOM1->USART.DATA.reg;
  SERCOM1->USART.STATUS.reg = SERCOM_USART_STATUS_PERR | SERCOM_USART_STATUS_FERR | SERCOM_USART_STATUS_BUFOVF;
  SERCOM1->USART.INTFLAG.reg = SERCOM_USART_INTFLAG_ERROR;
}
void captureTxEcho() {
  while (SERCOM1->USART.INTFLAG.bit.RXC) {
    const uint16_t status = SERCOM1->USART.STATUS.reg;
    const uint8_t data = SERCOM1->USART.DATA.reg;
    const uint16_t errors = status & (SERCOM_USART_STATUS_PERR | SERCOM_USART_STATUS_FERR | SERCOM_USART_STATUS_BUFOVF);
    if (errors) SERCOM1->USART.STATUS.reg = errors;
    uint8_t err = 0;
    if (status & SERCOM_USART_STATUS_PERR) { ++echo.parity; err |= 1; }
    if (status & SERCOM_USART_STATUS_FERR) { ++echo.framing; err |= 2; }
    if (status & SERCOM_USART_STATUS_BUFOVF) { ++echo.overrun; err |= 4; }
    if (cdPin()) ++echo.cdBytes;
    if (echo.count < hart::TX_ECHO_MAX) {
      echo.data[echo.count] = data;
      echo.err[echo.count] = err;
      ++echo.count;
    } else ++echo.dropped;
  }
  if (SERCOM1->USART.INTFLAG.bit.ERROR) SERCOM1->USART.INTFLAG.reg = SERCOM_USART_INTFLAG_ERROR;
}
#endif

// Build the 11-bit frame for one byte, LSB first, odd parity.
uint16_t frameFor(uint8_t b) {
  uint8_t ones = __builtin_popcount(b);
  uint8_t parity = (ones & 1) ? 0 : 1;   // odd parity: make the total odd
  uint16_t f = 0;
  f |= 0u << 0;                          // start bit, low
  f |= (uint16_t)b << 1;                 // data
  f |= (uint16_t)parity << 9;
  f |= 1u << 10;                         // stop bit, high
  return f;
}

void push(uint8_t data, uint8_t err) {
  uint8_t next = (uint8_t)((ringHead + 1) % RING);
  if (next == ringTail) { st.lost++; return; }
  ring[ringHead].data = data;
  ring[ringHead].err = err;
  ring[ringHead].us = micros();
#ifdef HART_BOARD
  if (!timing.firstByteUs) timing.firstByteUs = ring[ringHead].us;
  timing.lastByteUs = ring[ringHead].us;
  ++timing.rxBytes;
#endif
  ringHead = next;
  st.rxBytes++;
  if (err & hart::ERR_PARITY) st.parity++;
  if (err & hart::ERR_FRAMING) st.framing++;
}

void serviceTx() {
  switch (txState) {
    case T_IDLE:
      if (wantHeld && !held) { txPin(true); rts(true); held = true; }   // safe point to key up
      return;
    case T_WARMUP:
      if (--txWait == 0) {
        txState = T_SENDING;
        txIndex = 0;
#ifdef HART_HW_UART
        SERCOM1->USART.INTFLAG.reg = SERCOM_USART_INTFLAG_TXC;
        SERCOM1->USART.DATA.reg = txBuf[txIndex++];
        ++st.txBytes;
#else
        txFrame = frameFor(txBuf[0]);
        txBitNo = 0;
        txPhase = 0;
        txPin(txFrame & 1);              // start bit goes out now
#endif
      }
      return;
    case T_SENDING:
#ifdef HART_HW_UART
      if (txIndex < txLen && SERCOM1->USART.INTFLAG.bit.DRE) {
        SERCOM1->USART.DATA.reg = txBuf[txIndex++];
        ++st.txBytes;
      }
      // TXC, not DRE: keep the carrier up through the final parity/stop bits.
      if (txIndex == txLen && SERCOM1->USART.INTFLAG.bit.TXC) {
#ifdef HART_BOARD
        timing.txDataFinishedUs = micros();
#endif
        txWait = TAIL_TICKS;
        txState = T_TAIL;
      }
      return;
#else
      if (++txPhase < OS) return;
      txPhase = 0;
      if (++txBitNo < 11) { txPin((txFrame >> txBitNo) & 1); return; }
      st.txBytes++;
      if (++txIndex < txLen) {           // straight into the next start bit
        txFrame = frameFor(txBuf[txIndex]);
        txBitNo = 0;
        txPin(txFrame & 1);
        return;
      }
      txPin(true);                       // line idles high
#ifdef HART_BOARD
      timing.txDataFinishedUs = micros();
#endif
      txWait = TAIL_TICKS;
      txState = T_TAIL;
      return;
#endif
    case T_TAIL:
      if (--txWait == 0) {
        rts(false); txState = T_IDLE;
#ifdef HART_BOARD
        timing.txFinishedUs = micros();
#endif
      }
      return;
  }
}

void serviceRx() {
#ifdef HART_HW_UART
  while (SERCOM1->USART.INTFLAG.bit.RXC) {
    const uint16_t status = SERCOM1->USART.STATUS.reg;
    const uint8_t data = SERCOM1->USART.DATA.reg;
    const uint16_t errors = status & (SERCOM_USART_STATUS_PERR | SERCOM_USART_STATUS_FERR | SERCOM_USART_STATUS_BUFOVF);
    if (errors) SERCOM1->USART.STATUS.reg = errors;
    if (!cdPin()) continue;
    uint8_t err = 0;
    if (status & SERCOM_USART_STATUS_PERR) err |= hart::ERR_PARITY;
    if (status & SERCOM_USART_STATUS_FERR) err |= hart::ERR_FRAMING;
    if (status & SERCOM_USART_STATUS_BUFOVF) { ++st.lost; err |= hart::ERR_FRAMING; }
    push(data, err);
  }
  if (SERCOM1->USART.INTFLAG.bit.ERROR) SERCOM1->USART.INTFLAG.reg = SERCOM_USART_INTFLAG_ERROR;
#else
#ifdef HART_BOARD
  if (!cdPin()) { rxState = R_IDLE; return; } // no valid analog carrier: ignore RXD noise
#endif
  bool bit = rxPin();
  switch (rxState) {
    case R_IDLE:
      if (!bit) { rxState = R_START; rxPhase = 0; }
      return;
    case R_START:
      if (++rxPhase < HALF) return;
      if (bit) { rxState = R_IDLE; st.falseStart++; return; }   // noise, not a start bit
      rxPhase = 0; rxBitNo = 0; rxShift = 0; rxOnes = 0; rxErr = 0;
      rxState = R_DATA;
      return;
    case R_DATA:
      if (++rxPhase < OS) return;
      rxPhase = 0;
      rxShift >>= 1;
      if (bit) { rxShift |= 0x80; rxOnes++; }
      if (++rxBitNo >= 8) rxState = R_PARITY;
      return;
    case R_PARITY:
      if (++rxPhase < OS) return;
      rxPhase = 0;
      if (bit) rxOnes++;
      if ((rxOnes & 1) == 0) rxErr |= hart::ERR_PARITY;         // odd parity expected
      rxState = R_STOP;
      return;
    case R_STOP:
      if (++rxPhase < OS) return;
      if (!bit) rxErr |= hart::ERR_FRAMING;
      push(rxShift, rxErr);
      rxState = R_IDLE;
      return;
  }
#endif
}

}  // namespace

extern "C" void TC1_Handler() {
  if (!TC1->COUNT16.INTFLAG.bit.MC0) return;
  TC1->COUNT16.INTFLAG.reg = TC_INTFLAG_MC0;
#ifdef HART_BOARD
  const uint32_t tickUs = micros();
  const uint32_t interval = tickUs - lastTickUs;
  if (lastTickUs) {
    if (txState != T_IDLE && interval > timing.maxTxTickUs) timing.maxTxTickUs = interval;
    if (txState == T_IDLE && cdPin() && interval > timing.maxRxTickUs) timing.maxRxTickUs = interval;
  }
  lastTickUs = tickUs;
  const bool rawRx = rxPin();
  if (rawRx != rxdWasHigh) { ++rxdEdges; if (txState == T_IDLE) ++timing.rxEdges; }
  rxdWasHigh = rawRx;
#endif
  if (held) {
    rxState = R_IDLE;
#ifdef HART_HW_UART
    discardHardwareRx();
#endif
    return;
  }   // carrier parked on for the bench: no traffic either way
#ifdef HART_BOARD
  const bool cdHigh = cdPin() && txState == T_IDLE;
  if (cdHigh) {
    ++timing.carrierTicks;
    if (!timing.firstCarrierUs) timing.firstCarrierUs = tickUs;
  }
  if (!cdHigh && cdWasHigh) ++timing.carrierDrops;
  if (cdHigh && !cdWasHigh) ++cdBursts;
  cdWasHigh = cdHigh;
#endif
  // note: while wantHeld is set but the last frame is still going out, the
  // normal path below runs to completion and then keys up at T_IDLE.
#ifdef HART_HW_UART
  // Drain before the state transition so the final TX tick's bytes remain in
  // the self-test capture, rather than being mistaken for a field reply.
  if (txState != T_IDLE) captureTxEcho();
#endif
  serviceTx();
  if (txState == T_IDLE) serviceRx();    // deaf while our own carrier is up
  else {
    rxState = R_IDLE;
  }
}

namespace hart {

void begin() {
#ifdef HART_HW_UART
  if (hardwareActive) return;
#endif
#ifdef TFT_ON_J6
  return;   // J6 drives the display in this build (env fci_uc_tft_j6)
#endif
#ifdef HART_BOARD
  // Claim the freed MISO pad as GPIO after the write-only display has initialized.
  // Leave it as an input even after HART exits: display DMA only transmits on MOSI/SCK.
  PORT->Group[CD_GRP].OUTCLR.reg = 1ul << CD_BIT;
  PORT->Group[CD_GRP].DIRCLR.reg = 1ul << CD_BIT;
  PORT->Group[CD_GRP].PINCFG[CD_BIT].reg = PORT_PINCFG_INEN | PORT_PINCFG_PULLEN;
  cdBursts = 0; cdWasHigh = false;
#endif
  // Pins.  RX is an input with the pull enabled and OUT high, i.e. pulled up:
  // PA00 has no external pull-up, so an unplugged modem reads idle instead of
  // floating.  TX and RTS are outputs idling in their inactive state.
  PORT->Group[RX_GRP].OUTSET.reg = 1ul << RX_BIT;                 // pull direction = up
  PORT->Group[RX_GRP].PINCFG[RX_BIT].reg = PORT_PINCFG_INEN | PORT_PINCFG_PULLEN;
  PORT->Group[RX_GRP].DIRCLR.reg = 1ul << RX_BIT;
  PORT->Group[TX_GRP].DIRSET.reg = 1ul << TX_BIT;
  txPin(true);
  PORT->Group[RTS_GRP].DIRSET.reg = 1ul << RTS_BIT;
  rts(false);
#ifdef HART_HW_UART
  // Do not let the old RS-232 pins mirror the HART UART.
  savedRsPinCfg[0] = PORT->Group[0].PINCFG[16].reg;
  savedRsPinCfg[1] = PORT->Group[0].PINCFG[17].reg;
  savedRsMux = PORT->Group[0].PMUX[8].reg;
  savedRsDir = PORT->Group[0].DIR.reg & ((1ul << 16) | (1ul << 17));
  PORT->Group[0].PINCFG[16].bit.PMUXEN = 0;
  PORT->Group[0].PINCFG[17].bit.PMUXEN = 0;
  PORT->Group[0].DIRCLR.reg = (1ul << 16) | (1ul << 17);
  sercom1.initUART(UART_INT_CLOCK, SAMPLE_RATE_x16, BAUD);
  // TC1 owns servicing this USART; the Serial1 ISR must not consume its bytes.
  SERCOM1->USART.INTENCLR.reg = 0xFF;
  NVIC_DisableIRQ(SERCOM1_0_IRQn); NVIC_DisableIRQ(SERCOM1_1_IRQn);
  NVIC_DisableIRQ(SERCOM1_2_IRQn); NVIC_DisableIRQ(SERCOM1_3_IRQn);
  sercom1.initFrame(UART_CHAR_SIZE_8_BITS, LSB_FIRST, SERCOM_ODD_PARITY, SERCOM_STOP_BIT_1);
  sercom1.initPads(UART_TX_PAD_0, SERCOM_RX_PAD_1);
  pinPeripheral(19, PIO_SERCOM_ALT); // PA00, mux D
  pinPeripheral(20, PIO_SERCOM_ALT); // PA01, mux D
  PORT->Group[TX_GRP].PINCFG[TX_BIT].bit.INEN = 1; // observe the actual peripheral TX pin
  sercom1.enableUART();
  discardHardwareRx();
  hardwareActive = true;
#endif
#ifdef HART_BOARD
  rxdEdges = 0; rxdWasHigh = rxPin();
  const_cast<ModemTiming &>(timing) = ModemTiming{};
  lastTickUs = 0;
#endif

  rxState = R_IDLE; txState = T_IDLE;
  ringHead = ringTail = 0;

  // TC1 free-running at 16x the bit rate.  TC0 belongs to tone(), TC2 to the
  // generator, TC3 to the buzzer PWM mapping.
  GCLK->PCHCTRL[TC1_GCLK_ID].reg = GCLK_PCHCTRL_GEN_GCLK0_Val | (1 << GCLK_PCHCTRL_CHEN_Pos);   // 120 MHz
  TC1->COUNT16.CTRLA.reg &= ~TC_CTRLA_ENABLE;
  while (TC1->COUNT16.SYNCBUSY.bit.ENABLE) {}
  TC1->COUNT16.CTRLA.reg = TC_CTRLA_SWRST;
  while (TC1->COUNT16.SYNCBUSY.bit.SWRST) {}
  TC1->COUNT16.CTRLA.reg = TC_CTRLA_MODE_COUNT16 | TC_CTRLA_PRESCALER_DIV1;
  TC1->COUNT16.WAVE.reg = TC_WAVE_WAVEGEN_MFRQ;
  TC1->COUNT16.CC[0].reg = (uint16_t)(F_CPU / TICK_HZ - 1);
  while (TC1->COUNT16.SYNCBUSY.bit.CC0) {}
  TC1->COUNT16.INTENSET.reg = TC_INTENSET_MC0;
  NVIC_SetPriority(TC1_IRQn, 2);         // above the generator, below nothing else that matters
  NVIC_ClearPendingIRQ(TC1_IRQn);
  NVIC_EnableIRQ(TC1_IRQn);
  TC1->COUNT16.CTRLA.reg |= TC_CTRLA_ENABLE;
  while (TC1->COUNT16.SYNCBUSY.bit.ENABLE) {}
}

void end() {
#ifdef HART_HW_UART
  if (!hardwareActive) return;
#endif
#ifdef TFT_ON_J6
  return;   // J6 drives the display in this build (env fci_uc_tft_j6)
#endif
  held = false; wantHeld = false;
  NVIC_DisableIRQ(TC1_IRQn);
  TC1->COUNT16.CTRLA.reg &= ~TC_CTRLA_ENABLE;
  while (TC1->COUNT16.SYNCBUSY.bit.ENABLE) {}
  rts(false);
  PORT->Group[TX_GRP].DIRCLR.reg = 1ul << TX_BIT;
#ifdef HART_HW_UART
  sercom1.resetUART();
  PORT->Group[0].PINCFG[0].bit.PMUXEN = 0;
  PORT->Group[0].PINCFG[1].bit.PMUXEN = 0;
  PORT->Group[0].PMUX[8].reg = savedRsMux;
  PORT->Group[0].PINCFG[16].reg = savedRsPinCfg[0];
  PORT->Group[0].PINCFG[17].reg = savedRsPinCfg[1];
  PORT->Group[0].DIRCLR.reg = ((1ul << 16) | (1ul << 17)) & ~savedRsDir;
  PORT->Group[0].DIRSET.reg = savedRsDir;
  hardwareActive = false;
#endif
  // Keep the modem in receive mode after leaving HART. Releasing RTS to an
  // input lets the attached board pull this active-low signal low and key
  // the transmitter continuously. Set the high latch before driving it.
  PORT->Group[RTS_GRP].DIRSET.reg = 1ul << RTS_BIT;
  txState = T_IDLE;
  rxState = R_IDLE;
}

bool send(const uint8_t *data, uint16_t len) {
#ifdef TFT_ON_J6
  return false;   // J6 drives the display in this build (env fci_uc_tft_j6)
#endif
  if (len == 0 || len > TX_MAX) return false;
  if (txState != T_IDLE || wantHeld) return false;
  for (uint16_t i = 0; i < len; ++i) txBuf[i] = data[i];
  txLen = len;
  NVIC_DisableIRQ(TC1_IRQn);
#ifdef HART_HW_UART
  echo.count = echo.dropped = echo.parity = echo.framing = echo.overrun = echo.cdBytes = 0;
#endif
#ifdef HART_BOARD
  const uint32_t priorLastByteUs = timing.lastByteUs;
  const_cast<ModemTiming &>(timing) = ModemTiming{};
  timing.txStartedUs = micros();
  timing.priorLastByteUs = priorLastByteUs;
#endif
  rts(true);
  txWait = WARMUP_TICKS;
  txState = T_WARMUP;
  NVIC_EnableIRQ(TC1_IRQn);
  return true;
}

bool txBusy() { return txState != T_IDLE; }

#ifdef HART_HW_UART
void txEcho(TxEcho &out) {
  NVIC_DisableIRQ(TC1_IRQn);
  out = const_cast<TxEcho &>(echo);
  NVIC_EnableIRQ(TC1_IRQn);
}
#endif

void holdCarrier(bool on) {
#ifdef TFT_ON_J6
  return;   // J6 drives the display in this build (env fci_uc_tft_j6)
#endif
  // Asked for at any moment, including mid-frame. Turning it ON latches the
  // request and the tick applies it as soon as the current frame has finished,
  // because cutting RTS into a transmission would truncate it. An earlier
  // version just refused while busy, which meant the button did nothing most of
  // the time and looked broken.
  wantHeld = on;
  if (!on) {
    held = false;
    rts(false);
    txPin(true);
  }
}
bool carrierHeld() { return wantHeld; }

bool read(Byte &b) {
  if (ringTail == ringHead) return false;
  b.data = ring[ringTail].data;
  b.err = ring[ringTail].err;
  b.us = ring[ringTail].us;
  ringTail = (uint8_t)((ringTail + 1) % RING);
  return true;
}

void flushRx() {
  NVIC_DisableIRQ(TC1_IRQn);
#ifdef HART_HW_UART
  discardHardwareRx();
#endif
  ringTail = ringHead;
  NVIC_EnableIRQ(TC1_IRQn);
}

bool carrier() {
#ifdef HART_BOARD
  return cdPin();
#else
  return rxState != R_IDLE;
#endif
}
#ifdef HART_BOARD
ModemSignals modemSignals() {
  NVIC_DisableIRQ(TC1_IRQn);
  ModemSignals s {cdPin(), rxPin(),
#ifdef HART_HW_UART
    (PORT->Group[TX_GRP].IN.reg & (1ul << TX_BIT)) != 0,
#else
    (PORT->Group[TX_GRP].OUT.reg & (1ul << TX_BIT)) != 0,
#endif
    (PORT->Group[RTS_GRP].OUT.reg & (1ul << RTS_BIT)) == 0, rxdEdges};
  NVIC_EnableIRQ(TC1_IRQn);
  return s;
}
ModemTiming modemTiming() {
  NVIC_DisableIRQ(TC1_IRQn);
  ModemTiming s = const_cast<ModemTiming &>(timing);
  NVIC_EnableIRQ(TC1_IRQn);
  return s;
}
#endif
uint32_t carrierCount() {
#ifdef HART_BOARD
  return cdBursts; // aligned 32-bit read is atomic on the SAMD51
#else
  return 0;
#endif
}

Stats stats() {
  NVIC_DisableIRQ(TC1_IRQn);
  Stats s = const_cast<Stats &>(st);
  NVIC_EnableIRQ(TC1_IRQn);
  return s;
}

void clearStats() {
  NVIC_DisableIRQ(TC1_IRQn);
  const_cast<Stats &>(st) = Stats{};
#ifdef HART_BOARD
  cdBursts = 0; rxdEdges = 0;
#endif
  NVIC_EnableIRQ(TC1_IRQn);
}

}  // namespace hart
