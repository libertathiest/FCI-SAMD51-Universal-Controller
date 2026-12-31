// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// FCI SAMD51 Universal Controller - board services shared by every application:
// LEDs, buzzer, supply/USB/loop sensing, encoder and buttons, RTC, settings.
#pragma once
#include "flow_chain.h"
#include <Arduino.h>
#include "pitot_math.h"

namespace board {

uint32_t freeRam();         // bytes between the heap end and the stack (heap holes not counted)

// ---------------------------------------------------------------- setup / loop
void begin();
void service();            // call every loop: beeps, encoder, buttons, sensing

// ---------------------------------------------------------------- status LED (one WS2812B)
// Colours are full-scale 0..255 and are scaled to the LED's working brightness (LED_LEVEL in board.cpp) when sent.
// Layers, top first: flash (a colour for a few ms), knob pulse (the base colour, or white, swells on every knob click and decays), base colour.
struct Rgb { uint8_t r, g, b; };
namespace col {                                       // palette: tune the colours of every event here
constexpr Rgb OFF = {0, 0, 0}, RED = {255, 0, 0}, GREEN = {0, 255, 0}, BLUE = {0, 0, 255}, WHITE = {255, 255, 255};
constexpr Rgb AMBER = {255, 110, 0}, VIOLET = {150, 0, 255}, CYAN = {0, 200, 255};
}
void led(Rgb c);                                      // steady base colour
void led(bool r, bool g, bool b);                     // same with on/off channels (older call sites)
void flash(Rgb c, uint16_t ms);                       // brief colour over the base: activity, events
void flash(bool r, bool g, bool b, uint16_t ms);
void rainbow(uint32_t ms);                            // power-up colour test: call with the time since start; ends with led(col::OFF)
// The knob pulse is automatic: every EV_TURN click pulses the LED.
constexpr uint8_t LED_COUNT = 1;
void ledRaw(int8_t i, Rgb c, uint8_t level);          // LED test only: LED i (-1 = all) at this level; the layers above wait until
void ledRawEnd();                                     // this is called, which also turns the LED off

// ---------------------------------------------------------------- buzzer (non-blocking)
void beep(uint16_t hz, uint16_t ms);
void beep2(uint16_t hz1, uint16_t hz2, uint16_t ms, uint16_t gapMs);  // two tones
void bootChirp();          // blocking, used once at start-up

// ---------------------------------------------------------------- sensing
float vin();               // 24 V input, volts (filtered, calibrated when a 24 V calibration is stored)
float vinRaw();            // same, before calibration (ideal 11 : 1 divider)
bool vinCalValid();        // a 24 V calibration is stored
bool supply24();           // VIN high enough to run an FS10 (> 18 V)
bool usbPresent();         // USB cable powered (VUSB divider on USB_PRESENT)
float loopVolts();         // raw voltage on PB08 (loop current x 150 ohm, buffered)
float loopmA();            // calibrated 4-20 mA loop current (filtered)
float loopVoltsNow();      // fresh, unfiltered sense voltage (for the RTT response log)

// ---------------------------------------------------------------- input events
enum EventType : uint8_t {
  EV_NONE,
  EV_TURN,       // knob turned: delta = detents, accelerated, + = clockwise
  EV_PRESS,      // knob pushed and released
  EV_LONG,       // knob held 0.7 s
  EV_PANEL,      // panel button pushed and released
  EV_SELECT,     // knob AND panel button held together 1 s: back to product select
  EV_FINE,       // one per physical click (half a detent): for number editors only; clicks/delta/rate as EV_TURN
};
// EV_TURN: clicks = exact signed detents (menus move one row per click); rate = smoothed detents per second;
// delta = clicks x a boost (1, 2, 4, 8) from the speed, for editors that want a gentle acceleration.
struct Event { EventType type; int16_t delta; int16_t clicks; int16_t rate; };
Event nextEvent();         // pop one event; type EV_NONE if empty
int32_t encoderRaw();      // raw quarter-step count (service screen)
bool knobDown();
bool panelDown();

// ---------------------------------------------------------------- RTC (DS3231)
struct Time { uint8_t h, m, s, day, mon; uint16_t year; bool valid; };
Time now();                // cached, refreshed once a second by service()
bool setTime(const Time &t);
float rtcTempC();          // DS3231 die temperature

// ---------------------------------------------------------------- persistent settings (flash)
struct Settings {
  uint32_t magic;
  uint8_t product;                 // index into the product list, 0xFF = none chosen
  bool calValid;
  float calVolts[3];               // PB08 volts measured at 4, 12 and 20 mA
  uint32_t vinCalMagic;            // == VIN_CAL_MAGIC when vinScale / vinOffset are valid (new field: old flash reads as invalid)
  float vinScale, vinOffset;       // 24 V input = raw x vinScale + vinOffset (2-point calibration)
  // ---- added later (older records lack them and keep the defaults set in loadSettings())
  uint8_t genWave, genTitle, genLevel, genPad;   // generator: waveform, title row, TPL0401 level 0..127
  float genFreq;                   // generator: frequency, Hz
  uint32_t genUseSec;              // generator: total seconds of output ON, ever (2026-11-22; older records read 0)
  uint16_t unitSerial;             // FCI unit serial number, set once on Service > Unit serial (2026-11-25; 0 = not set)
  uint16_t unitPad;
  pitot::Site pitot;               // Pitot check: the last site entered (2026-12-30; its own magic number says whether it is valid)
  flowchain::Ledger chain;
};
constexpr uint32_t VIN_CAL_MAGIC = 0x24CA1B01;
constexpr float VIN_DEFAULT_SCALE = 0.988f;   // an uncalibrated board: measured on the first board (ADC reference about 1.2 % low), 24 V divider 11:1
// The unit's serial number as printed: UNIT_SERIAL_PREFIX + 4 digits, or "not set".
constexpr const char *UNIT_SERIAL_PREFIX = "SAMD51-";
void unitSerialText(char *b, unsigned n);
Settings &settings();
void saveSettings();

}  // namespace board
