// Minimal Arduino shim so the real UI code (ui.cpp, fb.h, app_st51.cpp) and Adafruit_GFX build on a PC.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#ifndef ARDUINO
#define ARDUINO 100
#endif
class __FlashStringHelper;
class String { public: const char *c_str() const { return ""; } size_t length() const { return 0; } };
#define PROGMEM
#define F(x) x
#define SERIAL_8N1 0
#ifndef constrain
#define constrain(a, lo, hi) ((a) < (lo) ? (lo) : ((a) > (hi) ? (hi) : (a)))
#endif
#ifndef min
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif
#ifndef max
#define max(a, b) (((a) > (b)) ? (a) : (b))
#endif
#define radians(deg) ((deg) * 0.017453292519943295)
#define degrees(rad) ((rad) * 57.29577951308232)
typedef bool boolean;
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define HIGH 1
#define LOW 0
extern int g_pinLevel[64];
inline int digitalRead(uint8_t p) { return g_pinLevel[p & 63]; }
inline void pinMode(uint8_t, uint8_t) {}
inline void digitalWrite(uint8_t, uint8_t) {}
inline long lroundf_(float v) { return (long)(v + (v < 0 ? -0.5f : 0.5f)); }
uint32_t millis();
uint32_t micros();
inline void delay(uint32_t) {}

class Print {
 public:
  virtual ~Print() {}
  virtual size_t write(uint8_t) = 0;
  virtual size_t write(const uint8_t *b, size_t n) { size_t r = 0; while (n--) r += write(*b++); return r; }
  size_t write(const char *s) { return write((const uint8_t *)s, strlen(s)); }
  size_t print(const char *s) { return write(s); }
  size_t print(char c) { return write((uint8_t)c); }
  size_t print(int v) { char b[16]; snprintf(b, sizeof b, "%d", v); return write(b); }
  size_t print(unsigned v) { char b[16]; snprintf(b, sizeof b, "%u", v); return write(b); }
  size_t print(long v) { char b[24]; snprintf(b, sizeof b, "%ld", v); return write(b); }
  size_t print(unsigned long v) { char b[24]; snprintf(b, sizeof b, "%lu", v); return write(b); }
  size_t print(double v, int digits = 2) { char b[32]; snprintf(b, sizeof b, "%.*f", digits, v); return write(b); }
  size_t println() { return write("\r\n"); }
  size_t println(const char *s) { size_t n = write(s); return n + println(); }
  size_t println(int v) { size_t n = print(v); return n + println(); }
};

class HardwareSerial : public Print {
 public:
  virtual int available() { return 0; }
  virtual int read() { return -1; }
  virtual size_t write(uint8_t) { return 1; }
  using Print::write;
  void begin(unsigned long, int = 0) {}
  void end() {}
  int availableForWrite() { return 64; }
};
extern HardwareSerial &Serial;
extern HardwareSerial &Serial1;
