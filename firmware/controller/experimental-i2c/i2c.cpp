#include "i2c.h"
#include <Wire.h>

namespace i2c {

namespace {

Sercom *hw = nullptr;
uint32_t nFaults = 0, nRecoveries = 0;

constexpr uint32_t START_US = 3000;       // address phase: 9 clocks even at 10 kHz take 1 ms
constexpr uint32_t BYTE_US = 3000;        // per data byte, includes a device stretching the clock
constexpr uint32_t CLOCK_HZ = 400000;

uint32_t t0;
inline void mark() { t0 = micros(); }
inline bool late(uint32_t limit) { return micros() - t0 > limit; }

// ---- line levels (read straight from the port; INEN makes the pad readable while the SERCOM owns it)
struct Line { PortGroup *g; uint32_t mask; uint8_t pin; };
Line sda, scl;

Line lineOf(uint8_t arduinoPin) {
  const PinDescription &d = g_APinDescription[arduinoPin];
  PortGroup *g = &PORT->Group[d.ulPort];
  g->PINCFG[d.ulPin].bit.INEN = 1;
  return { g, 1ul << d.ulPin, arduinoPin };
}
inline bool high(const Line &l) { return (l.g->IN.reg & l.mask) != 0; }

bool waitSysop() {
  mark();
  while (hw->I2CM.SYNCBUSY.bit.SYSOP) if (late(1000)) return false;
  return true;
}
void sendStop() { hw->I2CM.CTRLB.bit.CMD = 3; waitSysop(); }

// Free a stuck bus: release the peripheral, clock SCL until the device lets go of SDA, send STOP.
void recoverBus() {
  nRecoveries++;
  Wire.end();
  pinMode(sda.pin, INPUT); pinMode(scl.pin, INPUT);
  delayMicroseconds(20);
  for (uint8_t i = 0; i < 9 && !high(sda); i++) {
    pinMode(scl.pin, OUTPUT); digitalWrite(scl.pin, LOW); delayMicroseconds(10);
    pinMode(scl.pin, INPUT);  delayMicroseconds(10);
  }
  if (high(scl)) {                                          // STOP: SDA low -> high while SCL high
    pinMode(sda.pin, OUTPUT); digitalWrite(sda.pin, LOW); delayMicroseconds(10);
    pinMode(sda.pin, INPUT);  delayMicroseconds(10);
  }
  Wire.begin();
  Wire.setClock(CLOCK_HZ);
  sda = lineOf(sda.pin); scl = lineOf(scl.pin);
}

// Bus must be idle and both lines high before we start; try one recovery if not.
Result checkBus() {
  for (uint8_t attempt = 0; attempt < 2; attempt++) {
    bool ok = high(sda) && high(scl);
    uint8_t state = hw->I2CM.STATUS.bit.BUSSTATE;           // 1 = idle
    if (ok && state == 1) return OK;
    if (ok && state != 1) {                                 // lines fine, state machine confused: force idle
      hw->I2CM.STATUS.bit.BUSSTATE = 1; waitSysop();
      if (hw->I2CM.STATUS.bit.BUSSTATE == 1) return OK;
    }
    if (attempt == 0) recoverBus();
    else return !high(sda) ? SDA_STUCK : !high(scl) ? SCL_STUCK : BUS_ERROR;
  }
  return BUS_ERROR;
}

Result fault(Result r) {                                    // real fault: count it, stop, free the bus
  nFaults++;
  hw->I2CM.CTRLB.bit.CMD = 3;                               // best-effort STOP, no waiting on it
  recoverBus();
  return r;
}

bool waitFlag(uint8_t mask, uint32_t limit) {
  mark();
  while (!(hw->I2CM.INTFLAG.reg & mask)) if (late(limit)) return false;
  return true;
}

Result xfer(uint8_t addr, const uint8_t *w, uint8_t wn, uint8_t *r, uint8_t rn) {
  if (!hw) return TIMEOUT;
  Result c = checkBus();
  if (c != OK) { nFaults++; return c; }
  hw->I2CM.STATUS.reg = SERCOM_I2CM_STATUS_BUSERR | SERCOM_I2CM_STATUS_ARBLOST | SERCOM_I2CM_STATUS_LOWTOUT;
  hw->I2CM.INTFLAG.reg = SERCOM_I2CM_INTFLAG_MB | SERCOM_I2CM_INTFLAG_SB | SERCOM_I2CM_INTFLAG_ERROR;

  if (wn > 0 || rn == 0) {                                  // write phase (also a bare address probe)
    hw->I2CM.ADDR.reg = (uint32_t)addr << 1;
    if (!waitFlag(SERCOM_I2CM_INTFLAG_MB, START_US)) return fault(TIMEOUT);
    if (hw->I2CM.STATUS.reg & (SERCOM_I2CM_STATUS_BUSERR | SERCOM_I2CM_STATUS_ARBLOST)) return fault(BUS_ERROR);
    if (hw->I2CM.STATUS.bit.RXNACK) { sendStop(); return NACK_ADDR; }
    for (uint8_t i = 0; i < wn; i++) {
      hw->I2CM.DATA.reg = w[i];
      if (!waitFlag(SERCOM_I2CM_INTFLAG_MB, BYTE_US)) return fault(TIMEOUT);
      if (hw->I2CM.STATUS.reg & (SERCOM_I2CM_STATUS_BUSERR | SERCOM_I2CM_STATUS_ARBLOST)) return fault(BUS_ERROR);
      if (hw->I2CM.STATUS.bit.RXNACK) { sendStop(); return NACK_DATA; }
    }
    if (rn == 0) { sendStop(); return OK; }
  }

  hw->I2CM.ADDR.reg = ((uint32_t)addr << 1) | 1;            // read phase (repeated start if we wrote first)
  if (!waitFlag(SERCOM_I2CM_INTFLAG_SB | SERCOM_I2CM_INTFLAG_MB, START_US)) return fault(TIMEOUT);
  if (!hw->I2CM.INTFLAG.bit.SB) {                           // MB without SB: address NACKed or bus error
    if (hw->I2CM.STATUS.reg & (SERCOM_I2CM_STATUS_BUSERR | SERCOM_I2CM_STATUS_ARBLOST)) return fault(BUS_ERROR);
    sendStop(); return NACK_ADDR;
  }
  for (uint8_t i = 0; i < rn; i++) {
    r[i] = hw->I2CM.DATA.reg;                               // byte i is in; reading clears SB
    if (i < rn - 1) {
      hw->I2CM.CTRLB.bit.ACKACT = 0;                        // ACK, clock the next byte
      hw->I2CM.CTRLB.bit.CMD = 2;
      if (!waitSysop()) return fault(TIMEOUT);
      if (!waitFlag(SERCOM_I2CM_INTFLAG_SB, BYTE_US)) return fault(TIMEOUT);
    } else {
      hw->I2CM.CTRLB.bit.ACKACT = 1;                        // NACK the last byte, then STOP
      sendStop();
    }
  }
  return OK;
}

}  // namespace

void begin() {
  Wire.begin();
  Wire.setClock(CLOCK_HZ);
  static Sercom *const insts[] = SERCOM_INSTS;
  int8_t idx = PERIPH_WIRE.getSercomIndex();
  hw = (idx >= 0 && idx < (int8_t)(sizeof insts / sizeof insts[0])) ? insts[idx] : nullptr;
  sda = lineOf(PIN_WIRE_SDA); scl = lineOf(PIN_WIRE_SCL);
}

Result write(uint8_t addr, const uint8_t *data, uint8_t n) { return xfer(addr, data, n, nullptr, 0); }
Result read(uint8_t addr, uint8_t *data, uint8_t n) { return xfer(addr, nullptr, 0, data, n); }
Result writeRead(uint8_t addr, const uint8_t *w, uint8_t wn, uint8_t *r, uint8_t rn) { return xfer(addr, w, wn, r, rn); }
Result probe(uint8_t addr) { return xfer(addr, nullptr, 0, nullptr, 0); }

bool failed(Result r) { return r >= TIMEOUT; }

const char *text(Result r) {
  switch (r) {
    case OK:        return "ok";
    case NACK_ADDR: return "no answer";
    case NACK_DATA: return "refused data";
    case TIMEOUT:   return "bus timed out";
    case BUS_ERROR: return "bus error";
    case SDA_STUCK: return "SDA stuck low";
    case SCL_STUCK: return "SCL stuck low";
  }
  return "?";
}

Result scan(uint8_t *found, uint8_t maxFound, uint8_t *count) {
  *count = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Result r = probe(a);
    if (r == OK) { if (*count < maxFound) found[(*count)++] = a; }
    else if (failed(r)) return r;                           // bus fault: stop, do not hammer a broken bus
  }
  return OK;
}

uint32_t faults() { return nFaults; }
uint32_t recoveries() { return nRecoveries; }

}  // namespace i2c
