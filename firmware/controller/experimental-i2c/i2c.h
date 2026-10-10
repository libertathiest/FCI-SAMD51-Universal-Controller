// FCI SAMD51 Universal Controller - fail-safe I2C master.
//
// The Arduino Wire library waits for the bus with no time limit, so a missing, stuck or noisy
// device (or a bus with no pull-ups) can freeze the whole firmware. Everything here has a time
// limit, checks SDA/SCL first, tries to free a stuck bus (SCL pulses + STOP), and returns a Result
// the screens can show. A NACK ("nobody home") is a normal answer, not a failure.
#pragma once
#include <Arduino.h>

namespace i2c {

enum Result : uint8_t {
  OK,
  NACK_ADDR,       // no device answered at that address
  NACK_DATA,       // device answered, refused a data byte
  TIMEOUT,         // bus stalled (clock stretched too long, no clock)
  BUS_ERROR,       // lost arbitration or protocol error
  SDA_STUCK,       // SDA held low (and could not be freed)
  SCL_STUCK,       // SCL held low (and could not be freed)
};

void begin();                                                   // Wire.begin() + 400 kHz, finds the SERCOM
Result write(uint8_t addr, const uint8_t *data, uint8_t n);
Result read(uint8_t addr, uint8_t *data, uint8_t n);
Result writeRead(uint8_t addr, const uint8_t *w, uint8_t wn, uint8_t *r, uint8_t rn);   // repeated start
Result probe(uint8_t addr);                                     // address byte only
const char *text(Result r);                                     // "no answer", "SDA stuck low", ...
bool failed(Result r);                                          // true for real faults (not NACKs)

// Scan 1..126. Stops early on a bus fault. Returns OK (found[] / *count valid) or the fault.
Result scan(uint8_t *found, uint8_t maxFound, uint8_t *count);

uint32_t faults();                                              // bus faults seen since start (not NACKs)
uint32_t recoveries();                                          // times the bus had to be freed

}  // namespace i2c
