// PC preview of the RS-485 tester screens: the real ui.cpp + fb.h + app_rs485.cpp with a fake bus that "receives" PROFIBUS-like frames.
#include "app.h"
#include "ui.h"
#include "rs485_rx.h"
#include <deque>
#include <assert.h>
#include <string>
#include <stdio.h>
#include <string.h>

uint32_t g_ms = 0, g_us = 0;
uint32_t millis() { return g_ms; }
uint32_t micros() { return g_us; }

static const App &app = appHart;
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

#include "../src/app_hart.cpp"
int main(int argc, char **argv) {
  std::string dir = argc > 1 ? argv[1] : ".";
  auto shot = [&](const char *name) { step(100); snap((dir+"/"+name+".bmp").c_str()); };
  auto back = [&]() { app.input({board::EV_PANEL,0,0,0}); };
  ui::begin(); app.enter(); assert(app.atTop()); shot("hart_home");
  for(int i=0;i<8;++i) {
    assert(homeSelection==i); press(); assert(!app.atTop());
    char name[32]; snprintf(name,sizeof name,"hart_page_%d",i); shot(name);
    if(i==3) {
      for(int j=0;j<5;++j) { press(); assert(screen==CONFIG_DETAIL); back(); assert(screen==CONFIG); turn(1); }
    }
    back(); assert(app.atTop()); assert(homeSelection==i); turn(1);
  }
  assert(homeSelection==7); app.leave(); app.enter(); assert(homeSelection==0);
  puts("HART navigation, all pages, nested back, bounds and re-entry passed.");
}
