// PC preview of the real screens: runs ui.cpp + fb.h + app_st51.cpp against the simulated meter and saves
// the framebuffer as BMP files. Build and run with tools/host/preview.sh.
#include "app.h"
#include "ui.h"
#include "st51_meter_model.h"
#include <string>
#include <deque>
#include <stdio.h>
using namespace st51sim;

uint32_t g_ms = 0;
uint32_t millis() { return g_ms; }

// ---- Serial1 = the meter's RS-232 line, 960 bytes per second, with a switch to cut the wire
struct MeterSerial : HardwareSerial {
  Meter *meter = nullptr; std::deque<uint8_t> rx; bool deaf = false;
  int available() override { return (int)rx.size(); }
  int read() override { if (rx.empty()) return -1; int c = rx.front(); rx.pop_front(); return c; }
  size_t write(uint8_t c) override { if (meter && !deaf) meter->feed((char)c, g_ms); return 1; }
  using Print::write;
  void tick() { char b; if (meter && !deaf && meter->take(&b, 1, g_ms)) rx.push_back((uint8_t)b); else if (deaf) { char d[4]; meter->take(d, 4, g_ms); } }
};
struct UsbSerial : HardwareSerial { std::string out; size_t write(uint8_t c) override { out += (char)c; return 1; } using Print::write; };
static MeterSerial meterSerial; static UsbSerial usbSerial;
HardwareSerial &Serial1 = meterSerial;
HardwareSerial &Serial = usbSerial;

static const App &app = appSt51;
static void step(uint32_t ms) { for (uint32_t i = 0; i < ms; i++) { g_ms++; meterSerial.tick(); app.loop(); if (i % 5 == 0) ui::flush(); } }
static void snap(const char *name);
static std::string frameDir; static int frameNo = 0;       // set (second argument) to record the Z set-up as animation frames
static void frame(int hold = 1) { if (frameDir.empty()) return; for (int i = 0; i < hold; i++) { char n[64]; snprintf(n, sizeof n, "/f%03d.bmp", frameNo++); snap((frameDir + n).c_str()); } }
static void turn(int clicks, int rate = 3) {
  if (!frameDir.empty() && clicks != 0) {            // one click at a time so the spin can be seen
    int n = clicks < 0 ? -clicks : clicks, every = n > 12 ? n / 12 : 1;
    for (int i = 0; i < n; i++) { board::Event f = { board::EV_FINE, (int16_t)(clicks < 0 ? -1 : 1), (int16_t)(clicks < 0 ? -1 : 1), (int16_t)rate }; app.input(f); board::Event e = { board::EV_TURN, (int16_t)(clicks < 0 ? -1 : 1), (int16_t)(clicks < 0 ? -1 : 1), (int16_t)rate }; app.input(e); step(30); if (i % every == 0 || i == n - 1) frame(); }
    return;
  }
  board::Event f = { board::EV_FINE, (int16_t)(clicks * 1), (int16_t)clicks, (int16_t)rate }; app.input(f);
  board::Event e = { board::EV_TURN, (int16_t)(clicks * 1), (int16_t)clicks, (int16_t)rate }; app.input(e); step(30);
}
static void press() { board::Event e = { board::EV_PRESS, 0, 0, 0 }; app.input(e); step(30); }
static void panel() { board::Event e = { board::EV_PANEL, 0, 0, 0 }; app.input(e); step(30); }
static void select(int idx) { turn(-10); if (idx) turn(idx); }
static void hold() { board::Event e = { board::EV_LONG, 0, 0, 0 }; app.input(e); step(30); }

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
  Config cfg; Meter meter(cfg); meterSerial.meter = &meter;
  ui::begin(); ui::flushAll();
  app.enter(); step(1800); S("st51_01_menu");

  select(0); press(); step(4500); S("st51_02_live");
  panel(); step(1500);
  select(1); press(); step(14000); S("st51_03_dump_view");
  turn(9); S("st51_04_dump_scrolled");
  panel(); step(800);

  // Flow set-up (Z): the flow recorded on a real ST75 (password 639, warning, metric units list, change questions)
  if (argc > 2) frameDir = argv[2];
  select(2); press(); step(2000); S("st51_05_z_password"); frame(6);
  press(); step(1500); S("st51_06_z_warning"); frame(6);
  step(5000); S("st51_07_z_english_metric"); frame(6);
  turn(1); press(); step(2000); S("st51_08_z_units_list"); frame(6);
  turn(6); S("st51_09_z_units_choose"); frame(6); press(); step(2000); S("st51_10_z_cmin_question"); frame(6);
  press(); step(2000); S("st51_11_z_max_flow_info"); frame(6);
  press(); step(2000); S("st51_12_z_cmax_question"); frame(6);
  turn(-1); press(); step(2000); S("st51_13_z_enter_value"); frame(6);
  press(); step(2000); S("st51_14_z_cmintemp_question"); frame(6);
  press(); step(2000); press(); step(2000); S("st51_15_z_percent_of_range"); frame(6);
  press(); step(2000); S("st51_16_z_finished"); frame(8);
  press(); step(1500); frameDir.clear();

  // meter info and more commands
  select(3); press(); step(3500); S("st51_17_info"); panel(); step(500);
  select(4); press(); S("st51_18_more"); turn(4); press(); S("st51_19_warm_confirm"); panel(); panel(); step(300);

  // Panel pressed while Meter info is still reading: it must still come back to the menu
  select(3); press(); step(200); panel(); step(5000); S("st51_17b_info_back_early");
  select(4); press(); step(300); turn(6); press(); step(150); panel(); step(5000); S("st51_17c_cal_back_early"); panel(); step(300);      // from the More list back to the main menu
  // saved dumps: the dump run above saved a file; More commands > #
  select(4); press(); step(300); turn(7); press(); step(500); S("st51_19a_saved_dumps"); panel(); step(300); panel(); step(300);
  // calibration data (read only): More commands > C
  select(4); press(); step(300); turn(6); press(); step(2500); S("st51_19b_cal_data"); turn(8); S("st51_19c_cal_data_scrolled"); panel(); step(300); panel(); step(300);

  // meter in HART / Modbus mode
  app.leave(); meter.reset(false); meterSerial.rx.clear(); app.enter(); step(5000); S("st51_20_mode_ask");
  // switch it to RS-232 saying it was in HART, work, then leave it in HART again (the simulated meter must go silent = HART)
  press(); step(3000); S("st51_20b_menu_after_switch");
  printf("check: meter in RS-232 letter menu after the switch: %s\n", meter.state() == Meter::S_LETTER ? "ok" : "FAIL");
  panel(); step(600); S("st51_20c_leave_mode_screen");
  press(); step(3500); S("st51_20d_left_in_hart");
  printf("check: meter back in HART (silent) after Leave in HART: %s\n", meter.state() == Meter::S_SILENT ? "ok" : "FAIL");
  // the Meter mode entry under More commands, with the meter in RS-232 again
  app.leave(); meter.reset(true); meterSerial.rx.clear(); app.enter(); step(2500);
  select(4); press(); step(300); turn(5); S("st51_20e_more_with_meter_mode"); press(); step(500); S("st51_20f_meter_mode_screen");
  turn(-1); press(); step(3500);
  printf("check: Meter mode > Back to Modbus: meter silent: %s\n", meter.state() == Meter::S_SILENT ? "ok" : "FAIL");
  // no meter at all
  app.leave(); meterSerial.deaf = true; app.enter(); step(6000); S("st51_21_no_link");
  // meter stuck on "ESC 04 @@@" until it is powered off
  app.leave(); meterSerial.deaf = false; meterSerial.rx.clear(); meter.reset(true); meter.stick(); app.enter(); step(3000); S("st51_22_meter_stuck");
  printf("USB serial output so far: %zu bytes\n", usbSerial.out.size());
  return 0;
}
