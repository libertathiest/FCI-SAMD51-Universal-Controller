// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Service & bring-up: debug and test pages for board bring-up and field service.
//
//   Turn: choose a page    Push: open    Panel button: back to this list
//
// Pages: inputs and supplies, serial LED (led_test.cpp), serial ports, I2C and clock, 4-20 mA calibration (3 points),
// 24 V calibration (2 points), audio (audio_test.cpp), display test, system.
#include "app.h"
#include "ui.h"
#include "robust.h"
#include "audio_test.h"
#include "led_test.h"
#include <Wire.h>

namespace {

// ================================================================ shared
ui::Field F[12];
void setField(ui::Field &f, int16_t x, int16_t y, uint8_t size, uint8_t width) {
  f.x = x; f.y = y; f.size = size; f.width = width; f.colour = ui::FG; f.font = ui::FNT_SMALL; ui::fieldReset(f);   // font: the System page sets FNT_TEXTB on shared fields
}
void fieldsAt(uint8_t n, int16_t x, int16_t y0, int16_t dy, uint8_t size, uint8_t width) {
  for (uint8_t i = 0; i < n; i++) setField(F[i], x, y0 + i * dy, size, width);
}
void labels(const char *const *L, uint8_t n, int16_t x, int16_t y0, int16_t dy, uint16_t colour = ui::DIM) {
  for (uint8_t i = 0; i < n; i++) ui::label(x, y0 + i * dy, L[i], 1, colour);
}
uint32_t tick = 0;
bool every(uint16_t ms) { if (millis() - tick < ms) return false; tick = millis(); return true; }

// ================================================================ 1. inputs and supplies
int16_t lastTurn = 0;
const char *const IN_L[] = { "Knob", "Last turn", "Knob button", "Panel button", "Relay NO / NC",
                             "Relay state", "USB present", "24 V input", "Loop sense", "Loop current", "RTC temp" };
void inputsEnter() {
  ui::header("Inputs", "LIVE", ui::OK);
  labels(IN_L, 11, 8, 34, 15, ui::OK);      // left column: green, bright
  fieldsAt(11, 120, 34, 15, 1, 30);
  ui::status("Turn, press, apply 24 V / USB / loop");
}
void inputsLoop() {
  if (!every(100)) return;
  char b[40];
  snprintf(b, sizeof b, "%ld quarter-steps", (long)board::encoderRaw()); ui::field(F[0], b);
  snprintf(b, sizeof b, "%+d (acceleration x1 / x2 / x4 / x8)", lastTurn); ui::field(F[1], b);
  ui::field(F[2], board::knobDown() ? "DOWN" : "up", board::knobDown() ? ui::OK : ui::FG);
  ui::field(F[3], board::panelDown() ? "DOWN" : "up", board::panelDown() ? ui::OK : ui::FG);
  bool no = digitalRead(PIN_RELAY_NO), nc = digitalRead(PIN_RELAY_NC);
  snprintf(b, sizeof b, "NO %s   NC %s", no ? "open" : "CLOSED", nc ? "open" : "CLOSED"); ui::field(F[4], b);
  ui::field(F[5], (nc && !no) ? "HI" : (no && !nc) ? "LO" : "unknown (cable?)");
  ui::field(F[6], board::usbPresent() ? "yes" : "no");
  snprintf(b, sizeof b, "%.2f V%s%s", board::vin(), board::vinCalValid() ? " (cal)" : "", board::supply24() ? "" : "  (below 18 V)"); ui::field(F[7], b);
  snprintf(b, sizeof b, "%.4f V", board::loopVolts()); ui::field(F[8], b);
  snprintf(b, sizeof b, "%.3f mA %s", board::loopmA(), board::settings().calValid ? "(calibrated)" : "(nominal 150 ohm)");
  ui::field(F[9], b);
  snprintf(b, sizeof b, "%.2f C", board::rtcTempC()); ui::field(F[10], b);
}
void inputsInput(board::Event e) { if (e.type == board::EV_TURN) lastTurn = e.delta; }

// ================================================================ 2. serial LED: led_test.cpp

// ================================================================ 3. serial ports
const uint32_t BAUDS[] = { 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200 };
uint8_t baudIdx = 3; bool on485 = false;
uint32_t rxCount = 0, txCount = 0;
char hexLine[4][52]; uint8_t hexRow = 0, hexCol = 0;
HardwareSerial &port() { return on485 ? (HardwareSerial &)Serial2 : (HardwareSerial &)Serial1; }

void serialOpen() {
  Serial1.end(); Serial2.end();
  digitalWrite(PIN_RS485_DE, LOW);
  port().begin(BAUDS[baudIdx]);
  rxCount = txCount = 0; hexRow = hexCol = 0;
  for (auto &l : hexLine) l[0] = 0;
  char b[40];
  snprintf(b, sizeof b, "%s  %lu 8N1", on485 ? "RS-485 (J11)" : "RS-232 (RJ12 J5 / M12)", (unsigned long)BAUDS[baudIdx]);
  ui::field(F[0], b, ui::OK);
}
void serialEnter() {
  ui::header("Serial ports", "MONITOR", ui::OK);
  fieldsAt(3, 8, 34, 16, 1, 50);
  for (uint8_t i = 0; i < 4; i++) setField(F[3 + i], 8, 96 + i * 14, 1, 50);
  ui::label(8, 82, "Last bytes received (hex):");
  ui::label(8, 160, "Turn: baud   Push: RS-232 / RS-485   Hold: send \"FCI TEST\"", 1, ui::DIM);
  ui::label(8, 174, "RS-485 hears its own transmission (self-echo).", 1, ui::DIM);
  ui::label(8, 188, "RS-232 loopback: jumper RJ12 pins 2-3 (or M12 TX-RX).", 1, ui::DIM);
  serialOpen();
  ui::status("Panel button: back");
}
void serialLoop() {
  HardwareSerial &p = port();
  while (p.available()) {
    uint8_t c = p.read(); rxCount++;
    board::flash(false, true, false, 20);
    if (hexCol >= 16) { hexRow = (hexRow + 1) & 3; hexCol = 0; hexLine[hexRow][0] = 0; }
    char h[4]; snprintf(h, sizeof h, "%02X ", c); strcat(hexLine[hexRow], h); hexCol++;
  }
  if (!every(150)) return;
  char b[48];
  snprintf(b, sizeof b, "RX %lu bytes   TX %lu bytes", (unsigned long)rxCount, (unsigned long)txCount); ui::field(F[1], b);
  snprintf(b, sizeof b, "USB present: %s", board::usbPresent() ? "yes" : "no"); ui::field(F[2], b, ui::DIM);
  for (uint8_t i = 0; i < 4; i++) ui::field(F[3 + i], hexLine[(hexRow + 1 + i) & 3]);
}
void serialInput(board::Event e) {
  if (e.type == board::EV_TURN) { baudIdx = constrain(baudIdx + (e.delta > 0 ? 1 : -1), 0, 7); serialOpen(); }
  if (e.type == board::EV_PRESS) { on485 = !on485; serialOpen(); }
  if (e.type == board::EV_LONG) {
    const char msg[] = "FCI TEST\r\n";
    if (on485) { digitalWrite(PIN_RS485_DE, HIGH); delayMicroseconds(50); }
    port().write(msg); port().flush();
    if (on485) digitalWrite(PIN_RS485_DE, LOW);
    txCount += sizeof msg - 1;
    board::flash(false, false, true, 60);
  }
}
void serialLeave() { Serial1.end(); Serial2.end(); digitalWrite(PIN_RS485_DE, LOW); }

// ================================================================ 4. I2C and clock
uint8_t editField = 0;               // 0 = not editing, 1..5 = year..minute
board::Time editT;
void clockShowEdit() {
  char b[40];
  snprintf(b, sizeof b, "%04u-%02u-%02u %02u:%02u", editT.year, editT.mon, editT.day, editT.h, editT.m);
  ui::field(F[3], b, ui::WARN);
  const char *const N[] = { "", "year", "month", "day", "hour", "minute" };
  snprintf(b, sizeof b, "Setting the %s: turn, push for next", N[editField]); ui::field(F[4], b, ui::WARN);
}
void clockEnter() {
  ui::header("I2C & clock", "", 0);
  fieldsAt(5, 8, 36, 22, 1, 50);
  F[2].size = 2; F[3].size = 2; F[3].y = 100; F[4].y = 124;
  char b[60] = "", h[8]; uint8_t n = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) { snprintf(h, sizeof h, "0x%02X ", a); strcat(b, h); n++; }
  }
  if (!n) strcpy(b, "nothing found");
  ui::field(F[0], b);
  Wire.beginTransmission(0x68); bool rtcOk = Wire.endTransmission() == 0;
  Wire.beginTransmission(0x2E); bool potOk = Wire.endTransmission() == 0;
  snprintf(b, sizeof b, "DS3231 RTC 0x68: %s    TPL0401 level 0x2E: %s", rtcOk ? "OK" : "MISSING", potOk ? "OK" : "MISSING");
  ui::field(F[1], b, rtcOk && potOk ? ui::OK : ui::BAD);
  editField = 0;
  ui::status("Push: set the clock    Panel button: back");
}
void clockLoop() {
  if (editField || !every(250)) return;
  board::Time t = board::now();
  char b[40];
  if (t.valid) snprintf(b, sizeof b, "%04u-%02u-%02u %02u:%02u:%02u", t.year, t.mon, t.day, t.h, t.m, t.s);
  else strcpy(b, "clock not set");
  ui::field(F[3], b, ui::FG);
  snprintf(b, sizeof b, "RTC temperature %.2f C", board::rtcTempC()); ui::field(F[4], b, ui::DIM);
}
void clockInput(board::Event e) {
  if (e.type == board::EV_PRESS) {
    if (editField == 0) {
      editT = board::now();
      if (!editT.valid || editT.year < 2026) editT = { 12, 0, 0, 1, 1, 2026, true };
      editField = 1;
    } else if (++editField > 5) {
      editT.s = 0;
      bool ok = board::setTime(editT);
      ui::status(ok ? "Clock set" : "Clock write FAILED", ok ? ui::OK : ui::BAD);
      editField = 0; ui::fieldReset(F[3]); ui::fieldReset(F[4]); return;
    }
    clockShowEdit();
  }
  if (e.type == board::EV_TURN && editField) {
    int d = e.delta > 0 ? 1 : -1;
    switch (editField) {
      case 1: editT.year = constrain(editT.year + d, 2026, 2099); break;
      case 2: editT.mon = (editT.mon + 11 + d) % 12 + 1; break;
      case 3: editT.day = (editT.day + 30 + d) % 31 + 1; break;
      case 4: editT.h = (editT.h + 24 + d) % 24; break;
      case 5: editT.m = (editT.m + 60 + d) % 60; break;
    }
    clockShowEdit();
  }
}

// ================================================================ 5. 4-20 mA calibration (3 points)
// Apply 4, 12 and 20 mA from a calibrator to the loop input (J10 pin 3, green),
// push at each point. The firmware stores the sense voltage at each point and
// maps between them piecewise-linearly (board::loopmA()).
const float CAL_MA[3] = { 4.0f, 12.0f, 20.0f };
uint8_t calStep = 0; float calNew[3];
bool calSaved = false, calFailed = false;
constexpr float CAL_WINDOW = 1.0f;              // mA: a reading this far from the step's current is refused (wrong setting or lead)

// 2026-11-19 (user): big, plain instructions - "Set the calibrator to 4 mA", the live reading under it, the three
// points as a row of ticks. Same colours as before.
void calProgress() {
  for (int i = 0; i < 3; i++) {
    char b[16]; snprintf(b, sizeof b, "%.0f mA", CAL_MA[i]);
    uint16_t c = (calSaved || i < calStep) ? ui::OK : i == calStep ? ui::WARN : ui::DIM;
    ui::put(ui::FNT_BOLD, 12 + i * 100, 168, 96, 22, b, c, ui::AL_LEFT, ui::BG);   // green = done, orange = now, grey = to come
  }
}
void calPrompt() {
  char b[48];
  ui::tft.fillRect(0, 30, 320, 92, ui::BG);
  if (calSaved) {
    ui::put(ui::FNT_BIG, 12, 34, 296, 30, "Calibration saved", ui::OK, ui::AL_LEFT, ui::BG);
    ui::put(ui::FNT_TEXTB, 12, 70, 296, 18, "Check: set 20 mA again;", ui::FG, ui::AL_LEFT, ui::BG);
    ui::put(ui::FNT_TEXTB, 12, 90, 296, 18, "it should read 20.000 mA below.", ui::FG, ui::AL_LEFT, ui::BG);
  } else if (calFailed) {
    ui::put(ui::FNT_BIG, 12, 34, 296, 30, "NOT saved", ui::BAD, ui::AL_LEFT, ui::BG);
    ui::put(ui::FNT_TEXTB, 12, 70, 296, 18, "The three points did not make sense.", ui::FG, ui::AL_LEFT, ui::BG);
    ui::put(ui::FNT_TEXTB, 12, 90, 296, 18, "Push to start again at 4 mA.", ui::FG, ui::AL_LEFT, ui::BG);
  } else {
    ui::put(ui::FNT_BOLD, 12, 32, 296, 22, "Set the calibrator to", ui::FG, ui::AL_LEFT, ui::BG);
    snprintf(b, sizeof b, "%.3f mA", CAL_MA[calStep]);
    ui::put(ui::FNT_HUGE, 12, 56, 296, 40, b, ui::WARN, ui::AL_LEFT, ui::BG);
    ui::put(ui::FNT_TEXTB, 12, 100, 296, 18, "to what it reads, then push.", ui::FG, ui::AL_LEFT, ui::BG);
  }
  snprintf(b, sizeof b, calSaved ? "DONE" : "STEP %u/3", calStep + 1);
  ui::header("4-20 mA calibration", b, ui::FG, ui::WARN);
  calProgress();
}
void calEnter() {
  calStep = 0; calSaved = false; calFailed = false;
  ui::clear();
  calPrompt();
  ui::put(ui::FNT_SMALL, 12, 194, 296, 9, board::settings().calValid ? "Calibrated now.  Hold the knob to clear it."
                                                                      : "Not calibrated yet (nominal 150 ohm in use).", ui::DIM, ui::AL_LEFT, ui::BG);
  ui::status("Calibrator to M12: + green, - brown");
}
void calLoop() {
  if (!every(200)) return;
  char b[40];
  float ma = board::loopmA();
  snprintf(b, sizeof b, "Reads %.3f mA", ma);
  uint16_t c = ui::FG;
  if (!calSaved && !calFailed && calStep < 3) c = ma < 1.0f ? ui::BAD : fabsf(ma - CAL_MA[calStep]) <= CAL_WINDOW ? ui::OK : ui::WARN;
  ui::put(ui::FNT_BIG, 12, 124, 296, 34, b, c, ui::AL_LEFT, ui::BG);
}
void calInput(board::Event e) {
  board::Settings &s = board::settings();
  if (e.type == board::EV_LONG) {
    s.calValid = false; board::saveSettings();
    ui::put(ui::FNT_SMALL, 12, 194, 296, 9, "Not calibrated yet (nominal 150 ohm in use).", ui::DIM, ui::AL_LEFT, ui::BG);
    ui::status("Calibration cleared", ui::WARN); board::beep(600, 150);
    calStep = 0; calSaved = calFailed = false; calPrompt(); return;
  }
  if (e.type != board::EV_PRESS) return;
  if (calSaved || calFailed) { calStep = 0; calSaved = calFailed = false; calPrompt(); return; }   // push: do it again
  float ma = board::loopmA();
  if (ma < 1.0f) { board::beep(300, 200); ui::status("No current: check the leads", ui::BAD); return; }
  if (fabsf(ma - CAL_MA[calStep]) > CAL_WINDOW) {
    char b[48]; snprintf(b, sizeof b, "Reads %.2f mA: is it set to %.0f mA?", ma, CAL_MA[calStep]);
    board::beep(300, 200); ui::status(b, ui::BAD); return;
  }
  calNew[calStep] = board::loopVolts();
  board::beep(1800, 50);
  ui::status("Calibrator to M12: + green, - brown");
  if (++calStep < 3) { calPrompt(); return; }
  // sanity: rising, sensible spacing (nominal 1.2 V per 8 mA)
  bool ok = calNew[1] - calNew[0] > 0.6f && calNew[2] - calNew[1] > 0.6f &&
            calNew[0] > 0.3f && calNew[2] < 3.3f;
  calStep = 2;
  if (ok) {
    for (int i = 0; i < 3; i++) s.calVolts[i] = calNew[i];
    s.calValid = true; board::saveSettings();
    calSaved = true;
    ui::put(ui::FNT_SMALL, 12, 194, 296, 9, "Calibrated now.  Hold the knob to clear it.", ui::DIM, ui::AL_LEFT, ui::BG);
    board::beep2(1200, 1800, 80, 40);
  } else {
    calFailed = true; calStep = 0;
    board::beep(300, 300);
  }
  calPrompt();
}

// ================================================================ 5b. 24 V calibration (1 point, scale)
// Set the supply to a voltage in the working range (about 20 to 28 V), measure it with a voltmeter at J10 pin 1 (24 V)
// and pin 2 (COM), turn the knob until "Your meter" shows what the VOLTMETER reads (not the board), push once.
// The firmware stores scale = meter / board: 24 V input = raw x scale (board::vin()).  The error on this board is
// proportional (the ADC reference), so one point is enough; the stored offset stays 0.
// 2026-11-19 (user): facelift to match the 4-20 page - plain steps, the voltmeter value big, the board's reading
// under it (green when the two agree), a saved / check screen.
bool vDone = false, vTouched = false, vBad = false;
float vMeter = 24.0f;
constexpr float V_AGREE = 0.05f;                // V: board and voltmeter this close = "agree" (green)
void vcalStored() {
  char b[64];
  board::Settings &s = board::settings();
  if (board::vinCalValid()) snprintf(b, sizeof b, "Calibrated now (x %.4f).", s.vinScale);
  else snprintf(b, sizeof b, "Not calibrated yet (default x %.3f in use).", board::VIN_DEFAULT_SCALE);
  ui::put(ui::FNT_SMALL, 12, 194, 296, 9, b, ui::DIM, ui::AL_LEFT, ui::BG);
}
void vcalPrompt() {
  ui::tft.fillRect(0, 30, 320, 60, ui::BG);
  if (vDone) {
    ui::put(ui::FNT_BIG, 12, 34, 296, 30, "Calibration saved", ui::OK, ui::AL_LEFT, ui::BG);
    ui::put(ui::FNT_TEXTB, 12, 68, 296, 18, "Check: Board should now match.", ui::FG, ui::AL_LEFT, ui::BG);
  } else if (vBad) {
    ui::put(ui::FNT_BIG, 12, 34, 296, 30, "NOT saved", ui::BAD, ui::AL_LEFT, ui::BG);
    ui::put(ui::FNT_TEXTB, 12, 68, 296, 18, "More than 10 % off: check leads.", ui::FG, ui::AL_LEFT, ui::BG);
  } else {
    ui::put(ui::FNT_TEXTB, 12, 34, 296, 18, "Supply 20-28 V. Voltmeter on J10:", ui::FG, ui::AL_LEFT, ui::BG);
    ui::put(ui::FNT_TEXTB, 12, 54, 296, 18, "pin 1 (+), pin 2 (-). Turn the knob", ui::FG, ui::AL_LEFT, ui::BG);
    ui::put(ui::FNT_TEXTB, 12, 72, 296, 18, "to what it reads, then push.", ui::FG, ui::AL_LEFT, ui::BG);
  }
  ui::header("24 V calibration", vDone ? "DONE" : "1-POINT", ui::FG, ui::WARN);
}
void vcalEnter() {
  vDone = vTouched = vBad = false; vMeter = roundf(board::vin() * 100.0f) / 100.0f;
  ui::clear();
  vcalPrompt();
  ui::put(ui::FNT_TEXTB, 12, 94, 140, 18, "Your voltmeter", ui::DIM, ui::AL_LEFT, ui::BG);
  vcalStored();
  ui::status("Turn: set   Push: save   Hold: clear");
}
void vcalLoop() {
  if (!every(200)) return;
  float v = board::vin();
  if (!vTouched) vMeter = roundf(v * 100.0f) / 100.0f;     // follows the board until the knob is turned
  char b[40];
  // the voltmeter value: grey while it only follows the board, orange once set by hand, green when saved
  snprintf(b, sizeof b, "%.2f V", vMeter);
  ui::put(ui::FNT_HUGE, 12, 112, 296, 40, b, vDone ? ui::OK : vTouched ? ui::WARN : ui::DIM, ui::AL_LEFT, ui::BG);
  // the board's own (corrected) reading, as the monitor shows it: green when it agrees with the voltmeter
  snprintf(b, sizeof b, "Board reads %.2f V", v);
  bool agree = vTouched && fabsf(v - vMeter) <= V_AGREE;
  ui::put(ui::FNT_BOLD, 12, 158, 296, 26, b, agree || vDone ? ui::OK : ui::FG, ui::AL_LEFT, ui::BG);
}
void vcalInput(board::Event e) {
  board::Settings &s = board::settings();
  if (e.type == board::EV_FINE) {
    if (vDone || vBad) { vDone = vBad = false; vcalPrompt(); }
    if (!vTouched) ui::status("Turn: set   Push: save   Hold: clear");
    vTouched = true;
    vMeter = constrain(vMeter + 0.01f * e.clicks, 5.0f, 60.0f);
    return;
  }
  if (e.type == board::EV_LONG) {
    s.vinCalMagic = 0; board::saveSettings();
    vcalStored(); ui::status("24 V calibration cleared", ui::WARN); board::beep(600, 150);
    vDone = vTouched = vBad = false; vcalPrompt(); return;
  }
  if (e.type != board::EV_PRESS) return;
  if (vDone || vBad) { vDone = vTouched = vBad = false; vcalPrompt(); return; }   // push: do it again
  if (!vTouched) {                // an untouched value just follows the board, which would record "the board is right"
    board::beep(300, 150); ui::status("Turn the knob to your voltmeter first", ui::WARN);
    return;
  }
  float raw = board::vinRaw(), scale = raw > 1.0f ? vMeter / raw : 0;
  if (scale > 0.9f && scale < 1.1f) {
    s.vinScale = scale; s.vinOffset = 0; s.vinCalMagic = board::VIN_CAL_MAGIC; board::saveSettings();
    vDone = true; vcalStored();
    board::beep2(1200, 1800, 80, 40);
  } else {
    vBad = true;
    board::beep(300, 300);
  }
  ui::status("Turn: set   Push: save   Hold: clear");
  vcalPrompt();
}

// ================================================================ 6. audio: audio_test.cpp

// ================================================================ 7. display test
void displayEnter() {
  const uint16_t c[] = { ILI9341_RED, ILI9341_GREEN, ILI9341_BLUE, ILI9341_WHITE,
                         ILI9341_YELLOW, ILI9341_CYAN, ILI9341_MAGENTA, ILI9341_BLACK };
  for (int i = 0; i < 8; i++) ui::tft.fillRect(i * 40, 0, 40, 150, c[i]);
  for (int x = 0; x < 320; x++) ui::tft.drawFastVLine(x, 150, 50, ui::tft.color565(x * 255 / 319, x * 255 / 319, x * 255 / 319));
  ui::tft.drawRect(0, 0, 320, 240, ILI9341_WHITE);       // 1-pixel frame: every edge visible?
  ui::status("Frame on 4 edges? Smooth ramp?");
}

// ================================================================ 8. system
void systemEnter() {
  ui::header("System", "", 0);
  // Same Sans Bold 9 pt as the other menus (was the built-in 6x8 font).  Ten rows of 17 px; the chip serial
  // (32 hex digits) is too wide for one row in this font, so it takes two.
  const char *const L[] = { "Firmware", "Unit serial", "Chip serial", "", "Reset cause", "16 MHz crystal", "Settings",
                            "Free RAM", "Last crash", "Screen DMA" };
  constexpr int16_t Y0 = 30, DY = 17, LX = 8, LW = 104, VX = 114, VW = 200;
  for (uint8_t i = 0; i < 10; i++) {
    ui::put(ui::FNT_TEXTB, LX, Y0 + i * DY, LW, DY, L[i], ui::DIM, ui::AL_LEFT, ui::BG);
    ui::Field &f = F[i];
    f.x = VX; f.y = Y0 + i * DY; f.size = 1; f.width = 0; f.colour = ui::FG;
    f.font = ui::FNT_TEXTB; f.boxW = VW; f.boxH = DY; f.align = ui::AL_LEFT;
    ui::fieldReset(f);
  }
  char b[48];
  ui::field(F[0], FW_VERSION);
  board::unitSerialText(b, sizeof b); ui::field(F[1], b, board::settings().unitSerial ? ui::FG : ui::WARN);
  volatile uint32_t *w0 = (uint32_t *)0x008061FC, *w1 = (uint32_t *)0x00806010,
                    *w2 = (uint32_t *)0x00806014, *w3 = (uint32_t *)0x00806018;
  snprintf(b, sizeof b, "%08lX %08lX", *w0, *w1); ui::field(F[2], b);
  snprintf(b, sizeof b, "%08lX %08lX", *w2, *w3); ui::field(F[3], b);
  uint8_t rc = RSTC->RCAUSE.reg;
  snprintf(b, sizeof b, "%s%s%s%s%s", rc & 1 ? "power-on " : "", rc & 2 ? "brown-out " : "", rc & 0x10 ? "pin " : "",
           rc & 0x20 ? "watchdog " : "", rc & 0x40 ? "software " : "");
  ui::field(F[4], b);
  // start XOSC0 (PA14/PA15) briefly to prove the crystal oscillates
  OSCCTRL->XOSCCTRL[0].reg = OSCCTRL_XOSCCTRL_ENABLE | OSCCTRL_XOSCCTRL_XTALEN | OSCCTRL_XOSCCTRL_IPTAT(3) |
                             OSCCTRL_XOSCCTRL_IMULT(4) | OSCCTRL_XOSCCTRL_STARTUP(6);
  uint32_t t0 = micros(); bool ok = false;
  while (micros() - t0 < 100000) if (OSCCTRL->STATUS.bit.XOSCRDY0) { ok = true; break; }
  uint32_t us = micros() - t0;
  OSCCTRL->XOSCCTRL[0].reg = 0;
  if (ok) snprintf(b, sizeof b, "running after %lu us", (unsigned long)us); else strcpy(b, "NOT STARTING (X1)");
  ui::field(F[5], b, ok ? ui::OK : ui::BAD);
  board::Settings &s = board::settings();
  snprintf(b, sizeof b, "product %u, cal %s", s.product, s.calValid ? "stored" : "none");
  ui::field(F[6], b);
  snprintf(b, sizeof b, "%lu bytes (incl. frame buffer)", (unsigned long)board::freeRam()); ui::field(F[7], b);
  if (const robust::Fault *f = robust::lastFault()) {
    snprintf(b, sizeof b, "%lux  PC %08lX", (unsigned long)f->count, (unsigned long)f->pc);
    ui::field(F[8], b, ui::BAD);
  } else ui::field(F[8], "none recorded", ui::OK);
  uint16_t df = ui::tft.dmaFailures();
  snprintf(b, sizeof b, df ? "%u timeouts (CPU fallback)" : "OK", df); ui::field(F[9], b, df ? ui::BAD : ui::OK);
  ui::status("Panel button: back");
}


// ================================================================ 9. unit serial
// The FCI serial number of this unit (the chip's own 128-bit ID is not a usable serial: it does not count up).
// Set once when the unit is built; it lives in the settings flash and survives firmware updates.
uint16_t snEdit = 1; bool snTouched = false;
void snShowStored() {
  char b[32], t[40]; board::unitSerialText(b, sizeof b);
  snprintf(t, sizeof t, "Saved now:  %s", b);
  ui::put(ui::FNT_TEXTB, 12, 104, 296, 20, t, board::settings().unitSerial ? ui::OK : ui::WARN, ui::AL_LEFT, ui::BG);
}
// 2026-11-26: the number was in FNT_HUGE and the only hint was the status line; now it uses the same
// fonts as the other pages, says whether the number on screen is saved, and spells out turn / push.
void snDraw() {
  char b[20]; snprintf(b, sizeof b, "%s%04u", board::UNIT_SERIAL_PREFIX, snEdit);
  bool same = board::settings().unitSerial == snEdit;
  uint16_t c = same ? ui::OK : snTouched ? ui::WARN : ui::FG;
  ui::put(ui::FNT_BOLD, 12, 52, 296, 26, b, c, ui::AL_CENTER, ui::BG);
  ui::put(ui::FNT_TEXT, 12, 80, 296, 18, same ? "(this is the saved number)" : "(not saved yet - push to save)",
          same ? ui::DIM : ui::WARN, ui::AL_CENTER, ui::BG);
}
void snEnter() {
  ui::header("Unit serial", "", 0);
  uint16_t st = board::settings().unitSerial;
  snEdit = st ? st : 1; snTouched = false;
  ui::put(ui::FNT_TEXTB, 12, 30, 296, 20, "Serial number of this unit:", ui::DIM, ui::AL_LEFT, ui::BG);
  snDraw(); snShowStored();
  ui::put(ui::FNT_TEXT, 12, 132, 296, 18, "1. Turn the knob to change the number.", ui::FG, ui::AL_LEFT, ui::BG);
  ui::put(ui::FNT_TEXT, 12, 150, 296, 18, "    Turn faster for bigger steps.", ui::DIM, ui::AL_LEFT, ui::BG);
  ui::put(ui::FNT_TEXT, 12, 170, 296, 18, "2. Push the knob to save it.", ui::FG, ui::AL_LEFT, ui::BG);
  ui::put(ui::FNT_TEXT, 12, 190, 296, 18, "Kept through firmware updates.", ui::DIM, ui::AL_LEFT, ui::BG);
  ui::status("Turn: change   Push: save   Panel: back");
}
void snInput(board::Event e) {
  if (e.type == board::EV_TURN) {
    snEdit = (uint16_t)constrain((int32_t)snEdit + e.delta, 1L, 9999L);
    snTouched = true; snDraw();
  } else if (e.type == board::EV_PRESS) {
    if (board::settings().unitSerial == snEdit) { board::beep(300, 120); ui::status("Already saved", ui::WARN); return; }
    board::settings().unitSerial = snEdit; board::saveSettings();
    board::beep2(1200, 1800, 80, 30);
    snDraw(); snShowStored(); ui::status("Serial number saved", ui::OK);
  }
}

// ================================================================ page table + list
struct Page { const char *name; void (*enter)(); void (*loop)(); void (*input)(board::Event); void (*leave)(); bool (*back)(); };   // back: optional, true = the page used the panel button itself
void nop() {}
void nopIn(board::Event) {}
const Page PAGES[] = {
  { "Inputs & supplies",   inputsEnter,  inputsLoop, inputsInput, nop },
  { "Serial LED",          led_test::enter, led_test::loop, led_test::input, led_test::leave },
  { "Serial ports",        serialEnter,  serialLoop, serialInput, serialLeave },
  { "I2C & clock",         clockEnter,   clockLoop,  clockInput,  nop },
  { "4-20 mA calibration", calEnter,     calLoop,    calInput,    nop },
  { "24 V calibration",    vcalEnter,    vcalLoop,   vcalInput,   nop },
  { "Audio",               audio_test::enter, audio_test::loop, audio_test::input, audio_test::leave, audio_test::back },
  { "Display test",        displayEnter, nop,        nopIn,       nop },
  { "System",              systemEnter,  nop,        nopIn,       nop },
  { "Unit serial",         snEnter,      nop,        snInput,     nop },
};
constexpr uint8_t N_PAGES = sizeof PAGES / sizeof PAGES[0];
const char *pageNames[N_PAGES];
ui::Menu list = { pageNames, N_PAGES, 0, 0, true, 0 };
int8_t current = -1;

void showList() {
  current = -1;
  ui::clear();
  ui::header("Service & bring-up", "", 0);
  ui::menuDraw(list, true);
  ui::status("Push: open   Panel: products");
}

void enter() {
  for (uint8_t i = 0; i < N_PAGES; i++) pageNames[i] = PAGES[i].name;
  showList();
}
void leave() { if (current >= 0) PAGES[current].leave(); current = -1; board::led(false, false, false); }
void run() { if (current >= 0) PAGES[current].loop(); }
void input(board::Event e) {
  if (current < 0) {
    if (e.type == board::EV_TURN) { if (ui::menuTurn(list, e.clicks)) board::beep(2400, 3); }
    else if (e.type == board::EV_PRESS) { current = list.selected; ui::clear(); tick = 0; PAGES[current].enter(); }
    return;
  }
  if (e.type == board::EV_PANEL) {
    if (PAGES[current].back && PAGES[current].back()) return;
    PAGES[current].leave(); showList(); return;
  }
  PAGES[current].input(e);
}

bool atTop() { return current < 0; }

}  // namespace

const App appService = { "Service & bring-up", enter, leave, run, input, atTop };
