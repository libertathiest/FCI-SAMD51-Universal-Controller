// Stub of the display driver for the PC preview: only what fb.h and ui.cpp call.
#pragma once
#include "Arduino.h"
#include <Adafruit_GFX.h>
#define ILI9341_BLACK 0x0000
#define ILI9341_BLUE 0x001F
#define ILI9341_RED 0xF800
#define ILI9341_GREEN 0x07E0
#define ILI9341_CYAN 0x07FF
#define ILI9341_MAGENTA 0xF81F
#define ILI9341_YELLOW 0xFFE0
#define ILI9341_WHITE 0xFFFF
class Adafruit_ILI9341 {
 public:
  Adafruit_ILI9341(int8_t, int8_t, int8_t) {}
  void begin(uint32_t = 0) {}
  void setRotation(uint8_t) {}
  void startWrite() {}
  void endWrite() {}
  void setAddrWindow(int16_t, int16_t, int16_t, int16_t) {}
  void writePixels(uint16_t *, uint32_t, bool = true, bool = false) {}
};
