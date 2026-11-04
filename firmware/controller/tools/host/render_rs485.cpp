// PC preview of the RS-485 tester screens: the real ui.cpp + fb.h + app_rs485.cpp with a fake bus that "receives" PROFIBUS-like frames.
#include "app.h"
#include "ui.h"
#include "rs485_rx.h"
#include <deque>
#include <cassert>
#include <string>
#include <stdio.h>
#include <string.h>

uint32_t g_ms = 0, g_us = 0;
uint32_t millis() { return g_ms; }
uint32_t micros() { return g_us; }

namespace rs485 {                                   // stand-in receiver
static std::deque<Byte> q; static Stats st; static uint32_t baud = 9600;
const char *formatName(Format f) { static const char *const N[] = { "8N1", "8E1", "8O1" }; return N[f]; }
void begin(uint32_t b, Format) { baud = b; q.clear(); }
void end() {}
void poll() {}
TxState txState() { return TX_IDLE; }
bool send(const uint8_t *, uint8_t, bool) { return false; }
bool read(Byte &b) { if (q.empty()) return false; b = q.front(); q.pop_front(); return true; }
Stats stats() { return st; }
void clearStats() { st = Stats(); }
static void feed(std::initializer_list<uint8_t> bytes, uint8_t errAt = 255) {      // one frame, then an idle gap
  uint32_t i = 0;
  for (uint8_t v : bytes) { Byte b = { v, (uint8_t)(i == errAt ? 1 : 0), g_us }; q.push_back(b); st.bytes++; if (i == errAt) st.parity++; g_us += 11000000u / baud; i++; }          // one character time (11 bits) between bytes
  g_us += 40000000u / baud;                               // then an idle gap of about 40 bit times
}
}

static const App &app = appRs485;
static void step(uint32_t ms) { for (uint32_t i = 0; i < ms; i++) { g_ms++; g_us += 1000; app.loop(); if (i % 5 == 0) ui::flush(); } }
static void turn(int c) { board::Event e = { board::EV_TURN, (int16_t)c, (int16_t)c, 3 }; app.input(e); step(30); }
static void press() { board::Event e = { board::EV_PRESS, 0, 0, 0 }; app.input(e); step(30); }

static void snap(const char *name) {
  FILE *f = fopen(name, "wb"); if (!f) return;
  const int W = 320, H = 240; uint8_t hdr[54] = { 'B', 'M' };
  uint32_t size = 54 + W * H * 3; memcpy(hdr + 2, &size, 4); hdr[10] = 54; hdr[14] = 40; int32_t w = W, h = H; memcpy(hdr + 18, &w, 4); memcpy(hdr + 22, &h, 4); hdr[26] = 1; hdr[28] = 24;
  fwrite(hdr, 1, 54, f);
  const uint16_t *px = ui::tft.pixels();
  for (int y = H - 1; y >= 0; y--) for (int x = 0; x < W; x++) {
    uint16_t c = __builtin_bswap16(px[y * W + x]);
    uint8_t r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31, o[3] = { (uint8_t)(b << 3 | b >> 2), (uint8_t)(g << 2 | g >> 4), (uint8_t)(r << 3 | r >> 2) };
    fwrite(o, 1, 3, f);
  }
  fclose(f);
}

int main(int argc, char **argv) {
  std::string dir = argc > 1 ? argv[1] : ".";
  auto S = [&](const char *n) { snap((dir + "/" + n + ".bmp").c_str()); };
  ui::begin(); ui::flushAll();
  app.enter(); assert(app.atTop()); step(100); S("modbus_menu");
  press(); assert(!app.atTop()); step(100); S("modbus_st80");
  board::Event back = { board::EV_PANEL, 0, 0, 0 }; app.input(back);
  assert(app.atTop()); turn(1); press(); assert(!app.atTop()); step(100); S("rs485_diagnostics");
  press(); step(300); S("rs485_1_idle");
  for (int i = 0; i < 7; i++) turn(1);                                   // 9600 -> 187500
  press(); turn(1); step(100);                                          // format 8E1
  rs485::feed({ 0xDC, 0x02, 0x01 }); step(40);                          // token
  rs485::feed({ 0x10, 0x05, 0x02, 0x49, 0x56, 0x16 }); step(40);        // SD1 request
  rs485::feed({ 0xE5 }); step(40);                                      // short ack
  rs485::feed({ 0x68, 0x0B, 0x0B, 0x68, 0x05, 0x02, 0x08, 0x3C, 0x3E, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x43, 0x16 }); step(40);   // SD2
  rs485::feed({ 0xDC, 0x03, 0x02 }, 1); step(40);                       // token with a parity error
  rs485::feed({ 0x10, 0x07, 0x02, 0x49, 0x58, 0x16 }); step(1200);
  S("rs485_2_traffic");
  // the submenu and each test screen, reached the way the panel and knob reach them
  auto panel = [] { board::Event e = { board::EV_PANEL, 0, 0, 0 }; app.input(e); step(30); };
  panel(); step(100); S("rs485_3_menu");
  turn(1); press(); step(100); S("rs485_4_port");                        // Port settings / pins
  panel(); step(60); turn(1); press(); step(60); S("rs485_5_tx");        // TX 0x55 burst
  panel(); step(60); turn(1); press(); step(60); S("rs485_6_self");      // Local self-echo
  panel(); panel(); assert(app.atTop());
  return 0;
}
