// PC preview of the RS-485 tester screens: the real ui.cpp + fb.h + app_rs485.cpp with a fake bus that "receives" PROFIBUS-like frames.
#include "app.h"
#include "ui.h"
#include "rs485_rx.h"
#include <deque>
#include <vector>
#include <assert.h>
#include <string>
#include <stdio.h>
#include <string.h>

uint32_t g_ms = 0, g_us = 0;
uint32_t millis() { return g_ms; }
uint32_t micros() { return g_us; }

namespace rs485 {                                   // stand-in receiver
static std::deque<Byte> q; static Stats st; static uint32_t baud = 9600;
const char *formatName(Format f) { static const char *const N[] = { "8N1", "8E1", "8O1" }; return N[f]; }
static Format format;
static std::vector<uint8_t> sent;
void begin(uint32_t b, Format f) { format = f; baud = b; q.clear(); }
static TxState tx = TX_IDLE;
static int sends = 0, mode = 0;
static bool echoRequested = false;
void end() { tx = TX_IDLE; }
void poll() {}
TxState txState() { return tx; }
bool send(const uint8_t *data, uint8_t len, bool echo) {
  if (mode == 5) return false;
  sent.assign(data, data + len);
  ++sends; echoRequested = echo;
  tx = mode == 4 ? TX_TIMEOUT : TX_DONE;
  if (mode == 0 || mode == 2 || mode == 3) {
    for (uint8_t i = 0; i < len; ++i) q.push_back({(uint8_t)(data[i] ^ (mode == 2 && i == 2 ? 1 : 0)), (uint8_t)(mode == 3 ? 1 : 0), g_us});
  }
  return true;
}
bool read(Byte &b) { if (q.empty()) return false; b = q.front(); q.pop_front(); st.bytes++; if (b.err) st.parity++; return true; }
Stats stats() { return st; }
void clearStats() { st = Stats(); }
static void feed(std::initializer_list<uint8_t> bytes, uint8_t errAt = 255) {      // one frame, then an idle gap
  uint32_t i = 0;
  for (uint8_t v : bytes) { Byte b = { v, (uint8_t)(i == errAt ? 1 : 0), g_us }; q.push_back(b); g_us += 11000000u / baud; i++; }          // one character time (11 bits) between bytes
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

#include "../src/app_rs485.cpp"

int main(int argc, char **argv) {
  std::string dir = argc > 1 ? argv[1] : ".";
  auto S = [&](const char *n) { step(150); snap((dir + "/" + n + ".bmp").c_str()); };
  auto hold = [&]() { app.input({board::EV_LONG, 0, 0, 0}); step(30); };
  auto back = [&]() { app.input({board::EV_PANEL, 0, 0, 0}); step(30); };
  ui::begin(); ui::flushAll(); app.enter(); S("menu");
  assert(app.atTop()); assert(rs485::sends == 0);
  turn(1); press(); press(); assert(!app.atTop()); S("monitor");
  rs485::feed({0x55, 0xAA, 0x46, 0x43, 0x49}); step(100); S("traffic");
  hold(); assert(rs485::stats().bytes == 0); back();
  turn(1); press(); S("port"); turn(1); press(); turn(1); back();
  turn(1); press(); press(); turn(1); assert(rs485::sends == 0);
  hold(); assert(rs485::sends == 1 && !rs485::echoRequested); S("tx"); back();
  turn(1); press(); S("self_ready"); hold(); assert(rs485::echoRequested); step(2100); S("self_pass"); assert(strncmp(result, "PASS", 4) == 0);
  // Exercise timeout, corrupt data, receive errors and UART timeout.
  for (int mode = 1; mode <= 4; ++mode) {
    rs485::mode = mode; hold(); step(2100);
    char name[32]; snprintf(name, sizeof name, "self_failure_%d", mode); S(name); assert(strncmp(result, mode == 4 ? "TX timeout" : "FAIL", mode == 4 ? 10 : 4) == 0);
  }
  back(); turn(1); press(); rs485::mode = 0; hold(); assert(!rs485::echoRequested); step(2100); S("external_pass"); assert(strncmp(result, "PASS", 4) == 0);
  hold(); back(); back(); assert(app.atTop()); app.leave(); assert(rs485::txState() == rs485::TX_IDLE);
  app.enter(); menuSel = 0;
  const auto oldBaud = baudIdx, oldFmt = fmt;
  int before = rs485::sends; press(); S("st80_ready");
  assert(page == PAGE_ST80 && rs485::baud == 9600 && rs485::format == rs485::F_8E1);
  turn(1); step(1500); assert(rs485::sends == before);
  const uint8_t check[] = "123456789"; assert(modbusCrc(check, 9) == 0x4B37);
  auto start = [&]() { rs485::mode = 1; press(); assert(mbPending); press(); assert(!mbCycle); };
  auto reply = [&](std::vector<uint8_t> v, bool corrupt = false, bool uartError = false, bool gap = false) {
    uint16_t crc = modbusCrc(v.data(), v.size());
    v.push_back(crc & 255); v.push_back(crc >> 8);
    if (corrupt) v.back() ^= 1;
    for (unsigned i = 0; i < v.size(); ++i) {
      if (gap && i == 4) g_us += 5000;
      rs485::q.push_back({v[i], (uint8_t)(uartError && i == 2), g_us}); g_us += 1146;
    }
    step(10);
  };
  start();
  const std::vector<uint8_t> expected = {1,3,0x10,4,0,2,129,10};
  assert(rs485::sent == expected && !rs485::echoRequested);
  before = rs485::sends; press(); assert(rs485::sends == before);
  auto valid = mbValid; reply({1,3,4,0x3f,0x80,0,0});
  assert(!mbPending && mbValid == valid + 1); S("st80_pass");
  step(2000); assert(rs485::sends == before);
  start(); reply({1,0x83,2}); assert(strstr(mbStatus,"exception")); S("st80_exception");
  start(); auto bad = mbCrcBad; reply({1,3,4,0,0,0,0},true); assert(mbCrcBad == bad + 1);
  start(); reply({2,3,4,0,0,0,0}); assert(strstr(mbStatus,"Wrong slave"));
  start(); reply({1,4,4,0,0,0,0}); assert(strstr(mbStatus,"Unexpected"));
  start(); reply({1,3,2,0,0}); assert(strstr(mbStatus,"Unexpected"));
  valid = mbValid;
  start(); reply({1,3,4,0,0,0,0},false,true); assert(mbValid == valid);
  start(); reply({1,3,4,0,0,0,0},false,false,true); assert(mbValid == valid);
  start(); reply(std::vector<uint8_t>(40,0)); assert(mbValid == valid && !mbPending);
  start(); rs485::st.lost++; reply({1,3,4,0,0,0,0}); assert(mbValid == valid);
  start(); step(1100); assert(!mbPending && strstr(mbStatus,"Timeout")); S("st80_timeout");
  rs485::mode = 5; before = rs485::sends; press(); assert(!mbPending && rs485::sends == before && strstr(mbStatus,"busy"));
  press(); // stop the remaining cycle after the busy-bus attempt
  rs485::mode = 4; press(); assert(!mbPending && strstr(mbStatus,"TX timeout"));
  start(); back(); assert(!mbPending && baudIdx == oldBaud && fmt == oldFmt);
  press(); start(); app.leave(); assert(!mbPending && baudIdx == oldBaud && fmt == oldFmt);
  puts("ST80: request CRC, port, single-shot, reply validation, exceptions, errors, timeout, busy, exit passed.");
  puts("Navigation, explicit TX, echo modes, failure paths and exit checks passed.");
}
