// PC preview stand-in for the I2C bus (the generator writes the TPL0401 volume pot through it).
#pragma once
#include <stdint.h>
struct TwoWireStub {
  void beginTransmission(uint8_t) {}
  size_t write(uint8_t) { return 1; }
  uint8_t endTransmission() { return 0; }
};
static TwoWireStub Wire;
