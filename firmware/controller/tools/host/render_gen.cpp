// PC preview of the Generator screens: the real ui.cpp + fb.h + app_generator.cpp, with a stand-in for the waveform engine.
#include "app.h"
#include "ui.h"
#include "gen_engine.h"
#include <string>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

uint32_t g_ms = 0;
uint32_t millis() { return g_ms; }

namespace gen {                                   // stand-in engine: remembers what the screen asked for
static bool on = false; static float hz = 0;
void begin() {} void shutdown() { on = false; } void setWave(Wave) {} void setFreq(float f) { hz = f; }
void start() { on = true; } void stop() { on = false; } bool running() { return on; }
const char *waveName(Wave) { return "SINE"; }
}
namespace board {                                  // settings kept in RAM
void led(Rgb) {}
static Settings s;
Settings &settings() { return s; }
void saveSettings() {}
}

static const App &app = appGenerator;
static void step(uint32_t ms) { for (uint32_t i = 0; i < ms; i++) { g_ms++; app.loop(); if (i % 5 == 0) ui::flush(); } }
static void turn(int clicks) {
  board::Event f = { board::EV_FINE, (int16_t)clicks, (int16_t)clicks, 3 }; app.input(f);
  board::Event e = { board::EV_TURN, (int16_t)clicks, (int16_t)clicks, 3 }; app.input(e); step(30);
}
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
  app.enter(); step(200); S("gen_1_fork");
  turn(1); turn(1); step(100); S("gen_2_fork_chosen");
  assert(!gen::running());
  press(); assert(!gen::running());
  float previousHz = gen::hz;
  turn(1); assert(gen::hz == previousHz); // short press selects volume
  app.input({board::EV_LONG,0,0,0});
  turn(1); assert(gen::hz != previousHz && !gen::running());
  auto panel = [&]() { app.input({board::EV_PANEL,0,0,0}); step(100); };
  panel(); assert(gen::running()); S("gen_3_on");
  turn(-1); step(100); S("gen_4_on_other_fork");
  press(); step(100); S("gen_5_volume");
  for (int i = 0; i < 30; i++) turn(1);
  step(100); S("gen_6_volume_up");
  press(); assert(gen::running());
  app.input({board::EV_SELECT,0,0,0}); app.input({board::EV_LONG,0,0,0});
  previousHz = gen::hz; turn(1);
  assert(gen::hz != previousHz && gen::running()); // long press selects frequency while playing
  press(); previousHz = gen::hz; turn(1);
  assert(gen::hz == previousHz && gen::running());
  press(); previousHz = gen::hz; turn(1);
  assert(gen::hz != previousHz && gen::running()); // short press exits volume
  press(); previousHz = gen::hz; turn(1);
  assert(gen::hz == previousHz && gen::running()); // next short press returns to volume
  step(10000); assert(gen::running());
  panel(); assert(!gen::running()); S("gen_7_stopped");
  press(); turn(1); assert(!gen::running());
  panel(); assert(gen::running()); panel(); assert(!gen::running());
  assert(app.atTop && !app.atTop());
  app.input({board::EV_LONG,0,0,0});
  previousHz = gen::hz;
  app.input({board::EV_FINE,1,1,3});
  assert(fabsf(gen::hz - previousHz - 0.1f) < 0.001f);
  previousHz = gen::hz;
  app.input({board::EV_TURN,1,1,3}); assert(gen::hz == previousHz); // no double counting
  app.input({board::EV_FINE,8,1,50}); assert(fabsf(gen::hz - previousHz - 80.0f) < 0.001f);
  app.input({board::EV_FINE,32767,4095,50}); assert(gen::hz == gen::MAX_HZ);
  S("gen_continuous_max");
  app.input({board::EV_FINE,-32767,-4095,50}); assert(gen::hz == gen::MIN_HZ);
  S("gen_continuous_min");
  app.input({board::EV_LONG,0,0,0}); // continuous -> fixed, without needing a turn
  assert(gen::hz > gen::MIN_HZ);
  previousHz = gen::hz;
  app.input({board::EV_FINE,1,1,3}); assert(gen::hz == previousHz);
  app.input({board::EV_LONG,0,0,0}); // fixed -> continuous
  app.input({board::EV_FINE,-32767,-4095,50}); assert(gen::hz == gen::MIN_HZ);
  app.leave(); assert(!gen::running());
  app.enter(); assert(gen::hz == gen::MIN_HZ && !gen::running());
  turn(1); assert(gen::hz != gen::MIN_HZ); // choosing preset exits custom frequency
  app.leave();
  puts("PASS: panel latch, knob independence, persistent output, short-press volume, long-press frequency, stop and restart");
  for (unsigned i = 0; i < 10; ++i) {
    board::settings().genTitle = i; app.enter(); step(100);
    char name[32]; snprintf(name, sizeof name, "preset_%u", i); S(name); app.leave();
  }
  return 0;
}
