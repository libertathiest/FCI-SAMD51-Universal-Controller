// PC preview of the FS10 screens: the real ui.cpp + fb.h + app_fs10.cpp against a small simulated FS10.
#include "app.h"
#include "ui.h"
#include <string>
#include <deque>
#include <stdio.h>

uint32_t g_ms = 0;
uint32_t millis() { return g_ms; }

// ---- a small FS10 behind Serial1 (the commands the real FS10 answers)
struct Fs10Serial : HardwareSerial {
  struct Item { int id; float v; };
  Item items[13] = { {107, 0.0f}, {108, 100.0f}, {112, 50.0f}, {113, 2.0f}, {114, 1}, {115, 1}, {116, 0}, {117, 0}, {119, 2}, {49, 1}, {32, 12345}, {227, 1.5f}, {238, 74.5f} };
  float bank0[13]; bool level2 = false; std::string line; std::deque<uint8_t> rx; std::string pending; uint32_t lastByte = 0;
  Fs10Serial() { for (int i = 0; i < 13; i++) bank0[i] = items[i].v; }
  int find(int id) { for (int i = 0; i < 13; i++) if (items[i].id == id) return i; return -1; }
  void reply(const char *s) { pending += s; pending += "\r\n"; }
  void handle(std::string c) {
    for (auto &ch : c) ch = toupper(ch);
    if (c.empty() || c[0] != '*') return;
    char out[48];
    if (c.compare(1, 4, "MEAS") == 0) {
      snprintf(out, sizeof out, "227>%.6E", 1.5f); reply(out);
      float t = g_ms / 1000.0f; snprintf(out, sizeof out, "232>%.6E", items[0].v + (items[1].v - items[0].v) * (0.45f + 0.25f * sinf(t / 5))); reply(out);
      snprintf(out, sizeof out, "238>%.6E", 74.5f); reply(out);
    } else if (c.compare(1, 6, "PASSWD") == 0) level2 = c.find("19113") != std::string::npos;
    else if (c.compare(1, 4, "EXIT") == 0) { if (level2) for (int i = 0; i < 13; i++) bank0[i] = items[i].v; level2 = false; }
    else if (c.compare(1, 3, "RCL") == 0) { for (int i = 0; i < 13; i++) items[i].v = bank0[i]; }
    else if (isdigit((unsigned char)c[1])) {
      size_t colon = c.find(':');
      int bank = colon == std::string::npos ? -1 : atoi(c.c_str() + 1);
      int id = atoi(c.c_str() + (colon == std::string::npos ? 1 : colon + 1)), i = find(id); size_t eq = c.find('=');
      if (id == 81 && eq == std::string::npos) {
        if (bank < 0) reply("081=LOW POWER");
        else { snprintf(out, sizeof out, "%d:081=STORED BANK %d", bank, bank); reply(out); }
        return;
      }
      if (eq != std::string::npos) { if (level2 && i >= 0) items[i].v = strtof(c.c_str() + eq + 1, nullptr); }
      else if (i >= 0) { snprintf(out, sizeof out, "%03d>%.6E", id, items[i].v); reply(out); }
    }
  }
  int available() override { return (int)rx.size(); }
  int read() override { if (rx.empty()) return -1; int c = rx.front(); rx.pop_front(); return c; }
  size_t write(uint8_t c) override { if (c == '\r' || c == '\n') { if (!line.empty()) { handle(line); line.clear(); } } else line += (char)c; return 1; }
  using Print::write;
  void tick() { if (!pending.empty() && g_ms != lastByte) { rx.push_back((uint8_t)pending[0]); pending.erase(0, 1); lastByte = g_ms; } }
};
struct UsbSerial : HardwareSerial { size_t write(uint8_t) override { return 1; } using Print::write; };
static Fs10Serial fs10; static UsbSerial usb;
HardwareSerial &Serial1 = fs10;
HardwareSerial &Serial = usb;

static const App &app = appFs10;
static void step(uint32_t ms) { for (uint32_t i = 0; i < ms; i++) { g_ms++; fs10.tick(); app.loop(); if (i % 5 == 0) ui::flush(); } }
static void turn(int clicks, int rate = 3) { board::Event f = { board::EV_FINE, (int16_t)clicks, (int16_t)clicks, (int16_t)rate }; app.input(f); board::Event e = { board::EV_TURN, (int16_t)clicks, (int16_t)clicks, (int16_t)rate }; app.input(e); step(30); }
static void press() { board::Event e = { board::EV_PRESS, 0, 0, 0 }; app.input(e); step(30); }
static void panel() { board::Event e = { board::EV_PANEL, 0, 0, 0 }; app.input(e); step(30); }
static void select(int idx) { turn(-10); if (idx) turn(idx); }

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
  g_pinLevel[PIN_RELAY_NC] = 1; g_pinLevel[PIN_RELAY_NO] = 0;           // relay state HI
  ui::begin(); ui::flushAll();
  app.enter(); step(4000); S("fs10_01_monitor");
  turn(1); step(300); S("fs10_02_menu");
  select(1); press(); step(5000); S("fs10_03_step1_min");
  turn(25, 3); S("fs10_04_step1_set");
  press(); S("fs10_05_step2_max"); press(); S("fs10_06_step3_relay"); turn(4); press(); S("fs10_07_step4_sep");
  turn(3); press(); S("fs10_08_review");
  press(); step(300); S("fs10_09_writing"); step(6000); S("fs10_10_result");
  press(); step(300); select(2); press(); step(5000); S("fs10_11_advanced_list");
  turn(1); press(); S("fs10_12_edit"); turn(6); S("fs10_13_edit_changed"); press(); S("fs10_14_confirm");
  panel(); panel(); panel(); turn(1); press(); step(2500); S("fs10_15_banks");
  press(); S("fs10_16_bank_actions"); press(); S("fs10_17_recall_confirm");
  panel(); turn(1); press(); S("fs10_18_save_confirm");
  return 0;
}
