// Service & bring-up: debug and test pages for board bring-up and field service.
//
//   Turn: choose a page    Push: open    Panel button: back to this list
//
// Pages: inputs and supplies, LEDs and buzzer, serial ports, I2C and clock,
// 4-20 mA calibration (3 points), 24 V calibration (2 points), audio output, display test, system.
#include "app.h"
#include "ui.h"
#include <Wire.h>

namespace {

// ================================================================ shared
ui::Field F[12];
void setField(ui::Field &f, int16_t x, int16_t y, uint8_t size, uint8_t width) {
  f.x = x; f.y = y; f.size = size; f.width = width; f.colour = ui::FG; ui::fieldReset(f);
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
  ui::status("Turn the knob, press buttons, apply 24 V/USB/loop");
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

// ================================================================ 2. LEDs and buzzer
uint8_t ledMode = 0;
const char *const LED_NAMES[] = { "off", "red", "green", "blue", "white" };
void ledShow() {
  board::led(ledMode == 1 || ledMode == 4, ledMode == 2 || ledMode == 4, ledMode == 3 || ledMode == 4);
  char b[24]; snprintf(b, sizeof b, "LED: %s", LED_NAMES[ledMode]); ui::field(F[0], b);
}
void ledEnter() {
  ui::header("LEDs & buzzer", "", 0);
  fieldsAt(1, 20, 60, 0, 3, 12);
  ui::label(20, 110, "Turn: LED colour", 2, ui::DIM);
  ui::label(20, 134, "Push: buzzer 1 / 2.7 / 4 kHz", 2, ui::DIM);
  ledMode = 0; ledShow();
  ui::status("Panel button: back");
}
void ledInput(board::Event e) {
  if (e.type == board::EV_TURN) { ledMode = (ledMode + (e.delta > 0 ? 1 : 4)) % 5; ledShow(); }
  if (e.type == board::EV_PRESS) { board::beep(1000, 120); delay(160); board::beep(2700, 120); delay(160); board::beep(4000, 120); }
}
void ledLeave() { board::led(false, false, false); }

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
void calPrompt() {
  char b[48];
  if (calStep < 3) {
    snprintf(b, sizeof b, "Step %u of 3: apply %.3f mA, then push", calStep + 1, CAL_MA[calStep]);
    ui::field(F[0], b, ui::WARN);
  }
}
void calEnter() {
  ui::header("4-20 mA calibration", "3-POINT", ui::WARN);
  fieldsAt(6, 8, 36, 24, 1, 50);
  F[1].size = 2; F[2].size = 2;
  calStep = 0; calPrompt();
  char b[64];
  board::Settings &s = board::settings();
  if (s.calValid) snprintf(b, sizeof b, "Stored: 4 mA %.4f V, 12 mA %.4f V, 20 mA %.4f V", s.calVolts[0], s.calVolts[1], s.calVolts[2]);
  else strcpy(b, "Stored: none (nominal 150 ohm in use)");
  ui::field(F[4], b, ui::DIM);
  ui::field(F[5], "Hold: clear the calibration (back to nominal)", ui::DIM);
  ui::status("Loop in: J10 pin 3 (green), return COM. Panel: back");
}
void calLoop() {
  if (!every(200)) return;
  char b[40];
  snprintf(b, sizeof b, "Sense  %.4f V", board::loopVolts()); ui::field(F[1], b);
  snprintf(b, sizeof b, "Reads  %.3f mA", board::loopmA());   ui::field(F[2], b);
}
void calInput(board::Event e) {
  board::Settings &s = board::settings();
  if (e.type == board::EV_LONG) {
    s.calValid = false; board::saveSettings();
    ui::field(F[4], "Stored: none (nominal 150 ohm in use)", ui::DIM);
    ui::status("Calibration cleared", ui::WARN); board::beep(600, 150);
    calStep = 0; calPrompt(); return;
  }
  if (e.type != board::EV_PRESS || calStep >= 3) return;
  calNew[calStep] = board::loopVolts();
  board::beep(1800, 50);
  char b[64]; snprintf(b, sizeof b, "Captured %.0f mA = %.4f V", CAL_MA[calStep], calNew[calStep]);
  ui::field(F[3], b, ui::OK);
  if (++calStep < 3) { calPrompt(); return; }
  // sanity: rising, sensible spacing (nominal 1.2 V per 8 mA)
  bool ok = calNew[1] - calNew[0] > 0.6f && calNew[2] - calNew[1] > 0.6f &&
            calNew[0] > 0.3f && calNew[2] < 3.3f;
  if (ok) {
    for (int i = 0; i < 3; i++) s.calVolts[i] = calNew[i];
    s.calValid = true; board::saveSettings();
    ui::field(F[0], "Calibration saved", ui::OK);
    snprintf(b, sizeof b, "Stored: 4 mA %.4f V, 12 mA %.4f V, 20 mA %.4f V", calNew[0], calNew[1], calNew[2]);
    ui::field(F[4], b, ui::DIM);
    board::beep2(1200, 1800, 80, 40);
  } else {
    ui::field(F[0], "Points out of range: NOT saved. Push to retry", ui::BAD);
    board::beep(300, 300);
    calStep = 0;
  }
}

// ================================================================ 5b. 24 V calibration (1 point, scale)
// Set the supply to a voltage in the working range (about 20 to 28 V), measure it with a voltmeter at J10 pin 1 (24 V)
// and pin 2 (COM), turn the knob until "Your meter" shows what the VOLTMETER reads (not the board), push once.
// The firmware stores scale = meter / board: 24 V input = raw x scale (board::vin()).  The error on this board is
// proportional (the ADC reference), so one point is enough; the stored offset stays 0.
bool vDone = false, vTouched = false;
float vMeter = 24.0f;
void vcalPrompt() {
  ui::field(F[0], vDone ? "Saved. Push again to redo" : "Turn to what your VOLTMETER reads, push", vDone ? ui::OK : ui::WARN);
}
void vcalStored() {
  char b[64];
  board::Settings &s = board::settings();
  if (board::vinCalValid()) snprintf(b, sizeof b, "Stored: x %.4f  %+.3f V", s.vinScale, s.vinOffset);
  else snprintf(b, sizeof b, "Stored: none (default x %.3f in use)", board::VIN_DEFAULT_SCALE);
  ui::field(F[4], b, ui::DIM);
}
void vcalEnter() {
  ui::header("24 V calibration", "1-POINT", ui::WARN);
  fieldsAt(6, 8, 36, 24, 1, 50);
  F[1].size = 2; F[2].size = 2;
  vDone = false; vTouched = false; vMeter = roundf(board::vin() * 100.0f) / 100.0f;
  vcalPrompt(); vcalStored();
  ui::field(F[5], "Hold the knob: clear (back to default)", ui::DIM);
  ui::status("Supply: J10 pin 1 (24 V), pin 2 (COM)");
}
void vcalLoop() {
  if (!every(200)) return;
  if (!vTouched) vMeter = roundf(board::vin() * 100.0f) / 100.0f;   // follows the board until the knob is turned
  char b[40];
  snprintf(b, sizeof b, "Board  %.2f V", board::vin()); ui::field(F[1], b);   // corrected value, as the monitor shows it
  snprintf(b, sizeof b, "Meter  %.2f V", vMeter);          ui::field(F[2], b, vTouched ? ui::OK : ui::DIM);
}
void vcalInput(board::Event e) {
  board::Settings &s = board::settings();
  if (e.type == board::EV_FINE) {
    vTouched = true; vDone = false;
    vMeter = constrain(vMeter + 0.01f * e.clicks, 5.0f, 60.0f);
    return;
  }
  if (e.type == board::EV_LONG) {
    s.vinCalMagic = 0; board::saveSettings();
    vcalStored(); ui::status("24 V calibration cleared", ui::WARN); board::beep(600, 150);
    vDone = false; vTouched = false; vcalPrompt(); return;
  }
  if (e.type != board::EV_PRESS) return;
  if (vDone) { vDone = false; vTouched = false; vcalPrompt(); return; }          // saved: a push starts over
  if (!vTouched) {                // an untouched "Meter" just follows the board, which would record "the board is right"
    board::beep(300, 150); ui::status("Turn the knob to your voltmeter reading first", ui::WARN);
    return;
  }
  float raw = board::vinRaw(), scale = raw > 1.0f ? vMeter / raw : 0;
  char b[64];
  if (scale > 0.9f && scale < 1.1f) {
    s.vinScale = scale; s.vinOffset = 0; s.vinCalMagic = board::VIN_CAL_MAGIC; board::saveSettings();
    snprintf(b, sizeof b, "Saved: %.2f V -> %.2f V", raw, vMeter);
    ui::field(F[3], b, ui::OK);
    vDone = true; vcalPrompt(); vcalStored();
    board::beep2(1200, 1800, 80, 40);
  } else {
    ui::field(F[3], "More than 10 % off: NOT saved", ui::BAD);
    board::beep(300, 300);
  }
}

// ================================================================ 6. audio output
uint8_t level = 32; bool toneOn = false; uint32_t lastHalf = 0; bool half = false;
void setLevel() {
  Wire.beginTransmission(0x2E); Wire.write(0x00); Wire.write(level);
  bool ok = Wire.endTransmission() == 0;
  char b[40]; snprintf(b, sizeof b, "Level %u / 127%s", level, ok ? "" : "  (pot not answering)");
  ui::field(F[1], b, ok ? ui::FG : ui::BAD);
}
void audioEnter() {
  ui::header("Audio output", "J2", ui::OK);
  fieldsAt(2, 20, 50, 30, 2, 24);
  toneOn = false; ui::field(F[0], "Tone OFF");
  setLevel();
  ui::label(20, 130, "Push: 1 kHz tone on/off   Turn: level", 1, ui::DIM);
  ui::label(20, 144, "DAC PA02 -> U2B buffer -> TPL0401 -> J2 (amplifier)", 1, ui::DIM);
  ui::status("Panel button: back");
}
void audioLoop() {
  if (!toneOn) return;
  uint32_t t = micros();
  if (t - lastHalf >= 500) { lastHalf = t; half = !half; analogWrite(PIN_AUDIO_DAC, half ? 3100 : 620); }
}
void audioInput(board::Event e) {
  if (e.type == board::EV_PRESS) { toneOn = !toneOn; if (!toneOn) analogWrite(PIN_AUDIO_DAC, 0); ui::field(F[0], toneOn ? "Tone ON  1 kHz" : "Tone OFF"); }
  if (e.type == board::EV_TURN) { level = constrain((int)level + e.delta, 0, 127); setLevel(); }
}
void audioLeave() { toneOn = false; analogWrite(PIN_AUDIO_DAC, 0); }

// ================================================================ 7. display test
void displayEnter() {
  const uint16_t c[] = { ILI9341_RED, ILI9341_GREEN, ILI9341_BLUE, ILI9341_WHITE,
                         ILI9341_YELLOW, ILI9341_CYAN, ILI9341_MAGENTA, ILI9341_BLACK };
  for (int i = 0; i < 8; i++) ui::tft.fillRect(i * 40, 0, 40, 150, c[i]);
  for (int x = 0; x < 320; x++) ui::tft.drawFastVLine(x, 150, 50, ui::tft.color565(x * 255 / 319, x * 255 / 319, x * 255 / 319));
  ui::tft.drawRect(0, 0, 320, 240, ILI9341_WHITE);       // 1-pixel frame: every edge visible?
  ui::status("Frame on all 4 edges? Smooth grey ramp?  Panel: back");
}

// ================================================================ 8. system
void systemEnter() {
  ui::header("System", "", 0);
  const char *const L[] = { "Firmware", "CPU clock", "Chip serial", "Reset cause", "16 MHz crystal", "Settings", "Free RAM" };
  labels(L, 7, 8, 40, 20);
  fieldsAt(7, 110, 40, 20, 1, 34);
  char b[48];
  ui::field(F[0], FW_VERSION);
  snprintf(b, sizeof b, "%lu MHz", (unsigned long)(F_CPU / 1000000)); ui::field(F[1], b);
  volatile uint32_t *w0 = (uint32_t *)0x008061FC, *w1 = (uint32_t *)0x00806010,
                    *w2 = (uint32_t *)0x00806014, *w3 = (uint32_t *)0x00806018;
  snprintf(b, sizeof b, "%08lX%08lX%08lX%08lX", *w0, *w1, *w2, *w3); ui::field(F[2], b);
  uint8_t rc = RSTC->RCAUSE.reg;
  snprintf(b, sizeof b, "%s%s%s%s%s", rc & 1 ? "power-on " : "", rc & 2 ? "brown-out " : "", rc & 0x10 ? "pin " : "",
           rc & 0x20 ? "watchdog " : "", rc & 0x40 ? "software " : "");
  ui::field(F[3], b);
  // start XOSC0 (PA14/PA15) briefly to prove the crystal oscillates
  OSCCTRL->XOSCCTRL[0].reg = OSCCTRL_XOSCCTRL_ENABLE | OSCCTRL_XOSCCTRL_XTALEN | OSCCTRL_XOSCCTRL_IPTAT(3) |
                             OSCCTRL_XOSCCTRL_IMULT(4) | OSCCTRL_XOSCCTRL_STARTUP(6);
  uint32_t t0 = micros(); bool ok = false;
  while (micros() - t0 < 100000) if (OSCCTRL->STATUS.bit.XOSCRDY0) { ok = true; break; }
  uint32_t us = micros() - t0;
  OSCCTRL->XOSCCTRL[0].reg = 0;
  if (ok) snprintf(b, sizeof b, "running after %lu us", (unsigned long)us); else strcpy(b, "NOT STARTING (X1, C16, C17)");
  ui::field(F[4], b, ok ? ui::OK : ui::BAD);
  board::Settings &s = board::settings();
  snprintf(b, sizeof b, "product %u, 4-20 cal %s", s.product, s.calValid ? "stored" : "none");
  ui::field(F[5], b);
  snprintf(b, sizeof b, "%lu bytes (frame buffer included)", (unsigned long)board::freeRam()); ui::field(F[6], b);
  ui::status("Panel button: back");
}

// ================================================================ page table + list
struct Page { const char *name; void (*enter)(); void (*loop)(); void (*input)(board::Event); void (*leave)(); };
void nop() {}
void nopIn(board::Event) {}
const Page PAGES[] = {
  { "Inputs & supplies",   inputsEnter,  inputsLoop, inputsInput, nop },
  { "LEDs & buzzer",       ledEnter,     nop,        ledInput,    ledLeave },
  { "Serial ports",        serialEnter,  serialLoop, serialInput, serialLeave },
  { "I2C & clock",         clockEnter,   clockLoop,  clockInput,  nop },
  { "4-20 mA calibration", calEnter,     calLoop,    calInput,    nop },
  { "24 V calibration",    vcalEnter,    vcalLoop,   vcalInput,   nop },
  { "Audio output",        audioEnter,   audioLoop,  audioInput,  audioLeave },
  { "Display test",        displayEnter, nop,        nopIn,       nop },
  { "System",              systemEnter,  nop,        nopIn,       nop },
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
  ui::status("Turn: choose  Push: open  Panel: products");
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
  if (e.type == board::EV_PANEL) { PAGES[current].leave(); showList(); return; }
  PAGES[current].input(e);
}

bool atTop() { return current < 0; }

}  // namespace

const App appService = { "Service & bring-up", enter, leave, run, input, atTop };
