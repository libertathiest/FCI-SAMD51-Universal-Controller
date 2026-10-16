// RS-485 tester, first version: LISTEN ONLY (the driver stays off, so it cannot disturb a live bus).
//
//   Turn: change the selected setting (baud rate or format)    Push: switch between baud and format
//   Hold the knob: clear the counters and the list             Panel button: back to the products
//
// Shows the bus state, byte / frame / rate counters, parity, framing and overrun error counters, and the latest frames as hex.
// A frame is a burst of bytes ended by an idle gap of 38.5 bit times (PROFIBUS needs at least 33 bit times between telegrams;
// Modbus RTU needs 3.5 characters).  Bytes with a receive error make their line orange.
// Formats: 8N1 (Modbus RTU), 8E1 (PROFIBUS DP and Modbus with parity), 8O1.  Baud rates include the PROFIBUS ones up to 1.5 Mbit/s.
// Later: decoding (PROFIBUS SD1/SD2/SD3/SD4/SC, Modbus RTU), station list, timing statistics, capture export over USB.
#include "app.h"
#include "ui.h"
#include "rs485_rx.h"
#include <stdio.h>
#include <string.h>

namespace {

constexpr uint8_t LINES = 7, SHOWN_BYTES = 12;

struct FrameLine { uint32_t n; uint16_t len; uint8_t bytes[SHOWN_BYTES]; uint8_t err; };

uint8_t baudIdx = 3, fmt = rs485::F_8N1, sel = 0;        // 9600 8N1 to start; sel 0 = baud, 1 = format
FrameLine lines[LINES];                                   // newest first
uint32_t frames = 0, gapUs = 4000, lastByteUs = 0, rate = 0, lastRateBytes = 0, lastRateMs = 0, lastRxMs = 0, lastDrawMs = 0;
FrameLine cur;
bool dirty = true, wasActive = false;

void setGap() {
  uint32_t g = (uint32_t)(38500000ULL / rs485::BAUDS[baudIdx]);
  gapUs = g < 300 ? 300 : g;
}

void startRx() {
  rs485::begin(rs485::BAUDS[baudIdx], (rs485::Format)fmt);
  setGap();
  memset(&cur, 0, sizeof cur);
}

void clearAll() {
  rs485::clearStats();
  memset(lines, 0, sizeof lines); memset(&cur, 0, sizeof cur);
  frames = 0; rate = 0; lastRateBytes = 0; dirty = true;
}

void finishFrame() {
  if (!cur.len) return;
  for (int i = LINES - 1; i > 0; i--) lines[i] = lines[i - 1];
  cur.n = ++frames;
  lines[0] = cur;
  memset(&cur, 0, sizeof cur);
  dirty = true;
}


bool caretOn() { return (millis() / 500) & 1; }          // the caret blinks at 1 Hz

void box(int16_t x, const char *title, const char *value, bool selected) {
  ui::tft.fillRoundRect(x, 29, 154, 36, 5, selected ? ui::ACCENT : ui::PANEL);
  if (selected) ui::tft.drawRoundRect(x, 29, 154, 36, 5, ui::FG);      // white frame on the selected field
  ui::label(x + 7, 33, title, 1, selected ? ui::FG : ui::DIM);
  ui::put(ui::FNT_TEXTB, x + 6, 43, 136, 21, value, ui::FG);           // Sans Bold 9 pt
}

// One traffic line as text: frame number, length, then the first bytes in hex.
void rowText(uint8_t i, char *b, size_t n) {
  const FrameLine &f = lines[i];
  int k = snprintf(b, n, "%5lu %3u ", (unsigned long)f.n, f.len);
  uint8_t m = f.len < SHOWN_BYTES ? f.len : SHOWN_BYTES;
  for (uint8_t j = 0; j < m && k < (int)n - 4; j++) k += snprintf(b + k, n - k, "%02X ", f.bytes[j]);
  if (f.len > SHOWN_BYTES) snprintf(b + k, n - k, "..");
}

// The caret sits in the traffic area, just after the newest line (where the next frame lands).
// It only blinks its own cell, which is blank space after the text, so the text is never redrawn for it.
void drawCaret() {
  char b[56] = "";
  int16_t x = 6;
  if (lines[0].len) { rowText(0, b, sizeof b); x = 6 + (int16_t)strlen(b) * 6; }
  else x = 6 + (int16_t)strlen("No traffic yet. Listening on A/B (driver off).") * 6;
  ui::tft.fillRect(x, 98, 5, 8, caretOn() ? ui::FG : ui::BG);
}

void draw() {
  lastDrawMs = millis();
  dirty = false;
  bool active = millis() - lastRxMs < 1000;
  wasActive = active;
  ui::header("RS-485 tester", "", 0);
  // state badge: big and high-contrast, so IDLE and RX read from across the bench
  ui::tft.fillRoundRect(ui::W - 74, 4, 70, 18, 4, active ? ui::OK : ui::FG);
  ui::put(ui::FNT_TEXTB, ui::W - 74, 4, 70, 18, active ? "RX" : "IDLE", ui::BG, ui::AL_CENTER);
  ui::tft.fillRect(0, 27, ui::W, ui::STATUS_Y - 27, ui::BG);

  char b[56];
  snprintf(b, sizeof b, "%lu baud", (unsigned long)rs485::BAUDS[baudIdx]);
  box(4, "BAUD", b, sel == 0);
  box(162, "FORMAT", rs485::formatName((rs485::Format)fmt), sel == 1);

  rs485::Stats s = rs485::stats();
  snprintf(b, sizeof b, "bytes %lu   frames %lu   %lu B/s", (unsigned long)s.bytes, (unsigned long)frames, (unsigned long)rate);
  ui::label(6, 70, b, 1, ui::FG);
  snprintf(b, sizeof b, "parity %lu   framing %lu   overrun %lu%s", (unsigned long)s.parity, (unsigned long)s.framing,
           (unsigned long)s.overrun, s.lost ? "   LOST" : "");
  ui::label(6, 82, b, 1, (s.parity || s.framing || s.overrun || s.lost) ? ui::WARN : ui::DIM);

  for (uint8_t i = 0; i < LINES; i++) {
    if (!lines[i].len) continue;
    rowText(i, b, sizeof b);
    ui::label(6, 98 + i * 14, b, 1, lines[i].err ? ui::WARN : (i == 0 ? ui::FG : ui::DIM));
  }
  if (!lines[0].len) ui::label(6, 98, "No traffic yet. Listening on A/B (driver off).", 1, ui::DIM);
  drawCaret();
  ui::status("Turn: change  Push: next  Hold: clear");
}

void enter() {
  clearAll();
  lastRxMs = 0; lastRateMs = millis();
  startRx();
  draw();
}

void leave() { rs485::end(); }

void run() {
  rs485::Byte b;
  while (rs485::read(b)) {
    if (cur.len && (uint32_t)(b.us - lastByteUs) > gapUs) finishFrame();
    if (cur.len < SHOWN_BYTES) cur.bytes[cur.len] = b.data;
    if (cur.len < 0xFFFF) cur.len++;
    cur.err |= b.err;
    lastByteUs = b.us;
    lastRxMs = millis();
    dirty = true;
  }
  if (cur.len && (uint32_t)(micros() - lastByteUs) > gapUs) finishFrame();    // the gap has passed: the frame is complete

  uint32_t now = millis();
  if (now - lastRateMs >= 1000) {
    uint32_t total = rs485::stats().bytes;
    rate = total - lastRateBytes; lastRateBytes = total; lastRateMs = now; dirty = true;
  }
  bool active = now - lastRxMs < 1000;
  if (active != wasActive) dirty = true;
  static bool lastCaret = false;
  if (caretOn() != lastCaret) { lastCaret = caretOn(); drawCaret(); }   // cursor blink: a few pixels, no full redraw
  if (dirty && now - lastDrawMs >= 100) draw();
}

void input(board::Event e) {
  if (e.type == board::EV_TURN) {
    int d = e.clicks > 0 ? 1 : -1;
    if (sel == 0) baudIdx = (uint8_t)(((int)baudIdx + d + (int)rs485::N_BAUDS) % (int)rs485::N_BAUDS);
    else          fmt = (uint8_t)(((int)fmt + d + rs485::N_FORMATS) % rs485::N_FORMATS);
    startRx();
    board::beep(2400, 3);
    dirty = true;
  } else if (e.type == board::EV_PRESS) {
    sel ^= 1; board::beep(1500, 30); dirty = true;
  } else if (e.type == board::EV_LONG) {
    clearAll(); board::beep(900, 60);
  }
}

}  // namespace

const App appRs485 = { "RS-485 tester", enter, leave, run, input, nullptr };
