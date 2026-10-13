// Display speed benchmark: times the operations the controller's screens use, at several SPI speeds.
// Results are printed on USB serial and shown on the screen when it finishes.
#include <Arduino.h>
#include <stdarg.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include "../../../common/fb.h"

static const uint8_t PIN_TFT_CS = 53, PIN_TFT_DC = 10, PIN_TFT_RST = 9, PIN_TFT_LED = 2;
static Adafruit_ILI9341 hw(PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);
static Adafruit_ILI9341 &tft = hw;
static Fb *fb;

static void text(int16_t x, int16_t y, const char *s, uint8_t size, uint16_t fg, uint16_t bg) {
  tft.setTextSize(size); tft.setTextColor(fg, bg); tft.setCursor(x, y); tft.print(s);
}

struct Result { const char *name; uint32_t us; };
static Result res[32]; static uint32_t draw_us[32]; static int nres = 0;
static char report[4000]; static size_t rlen = 0;
static void rp(const char *fmt, ...) { va_list a; va_start(a, fmt); rlen += vsnprintf(report + rlen, sizeof report - rlen, fmt, a); va_end(a); }
template <typename F> static void bench(const char *name, F f) {
  tft.fillScreen(0);                        // same starting point every time
  uint32_t t = micros(); f(); uint32_t d = micros() - t;
  res[nres++] = { name, d };
}

static void ftext(int16_t x, int16_t y, const char *str, uint8_t size, uint16_t fg, uint16_t bg) {
  fb->setTextSize(size); fb->setTextColor(fg, bg); fb->setCursor(x, y); fb->print(str);
}
template <typename F> static void fbench(const char *name, F f) {
  fb->fillScreen(0); fb->push();
  uint32_t t0 = micros(); f(); uint32_t t1 = micros(); fb->push(); uint32_t t2 = micros();
  res[nres] = { name, t2 - t0 }; draw_us[nres] = t1 - t0; nres++;
}

static uint8_t rawbuf[20000];
static void rawSpi() {                       // display deselected (CS high): pure SPI throughput
  pinMode(PIN_TFT_CS, OUTPUT); digitalWrite(PIN_TFT_CS, HIGH);
  static const uint32_t rates[] = { 4000000, 8000000, 12000000, 16000000, 24000000 };
  for (uint32_t hz : rates) {
    SPI.begin();
    SPI.beginTransaction(SPISettings(hz, MSBFIRST, SPI_MODE0));
    uint32_t t0 = micros(); SPI.transfer(rawbuf, sizeof rawbuf); uint32_t d1 = micros() - t0;
    t0 = micros(); for (size_t i = 0; i < 2000; i++) SPI.transfer(rawbuf[i]); uint32_t d2 = micros() - t0;
    SPI.endTransaction();
    rp("  RAW SPI req %2lu MHz: block %7.2f Mbit/s   byte-loop %6.2f Mbit/s\n", (unsigned long)(hz / 1000000),
       sizeof rawbuf * 8.0f / d1, 2000 * 8.0f / d2);
  }
}

static void run(uint32_t hz) {
  nres = 0;
  tft.begin(hz);
  tft.setRotation(1); tft.setTextWrap(false);
  bench("fillScreen",              [] { tft.fillScreen(0x001F); });
  bench("fillRect 300x66",         [] { tft.fillRect(10, 170, 300, 66, 0x07E0); });
  bench("fillRect 8x8 x100",       [] { for (int i = 0; i < 100; i++) tft.fillRect(i * 3, 100, 8, 8, i); });
  bench("text size1 x52 chars",    [] { text(4, 210, "Turn: choose  Push: open  Panel: products          ", 1, 0xFFFF, 0); });
  bench("text size2 x12 chars",    [] { text(10, 40, "FLOW  42.5 %", 2, 0xFFFF, 0); });
  bench("text size3 x8 chars",     [] { text(10, 80, "7.16 mA ", 3, 0xFFFF, 0); });
  bench("menu row (round+text)",   [] { tft.fillRoundRect(8, 60, 304, 29, 5, 0x041F); text(20, 67, "FS10 monitor", 2, 0xFFFF, 0x041F); });
  bench("hline x100",              [] { for (int i = 0; i < 100; i++) tft.drawFastHLine(0, i, 300, 0xFFFF); });
  bench("vline x300 (trend)",      [] { for (int x = 0; x < 300; x++) tft.drawFastVLine(x, 30, 100, x & 0xFFFF); });
  bench("FS10-like full screen",   [] {
    tft.fillScreen(0);
    tft.fillRect(0, 0, 320, 26, 0x041F); text(6, 6, "FS10", 2, 0xFFFF, 0x041F);
    for (int i = 0; i < 4; i++) { text(8, 126 + i * 22, "TEMP", 1, 0x8410, 0); text(166, 126 + i * 22, "SW PT", 1, 0x8410, 0); }
    char b[16]; for (int i = 0; i < 4; i++) { snprintf(b, sizeof b, "%7.2f", 12.3f * i); text(60, 124 + i * 22, b, 2, 0xFFFF, 0); text(220, 124 + i * 22, b, 2, 0xFFFF, 0); }
    tft.drawRect(200, 34, 112, 78, 0x8410); text(8, 40, " 42 %", 3, 0xFFFF, 0);
  });
  // --- the same operations through the frame buffer: draw into RAM, then flush the changed bands
  fb->fillScreen(0); fb->push();
  int fbStart = nres;
  fbench("FB text size1 x52",   [&] { ftext(4, 210, "Turn: choose  Push: open  Panel: products          ", 1, 0xFFFF, 0); });
  fbench("FB text size2 x12",   [&] { ftext(10, 40, "FLOW  42.5 %", 2, 0xFFFF, 0); });
  fbench("FB text size3 x8",    [&] { ftext(10, 80, "7.16 mA ", 3, 0xFFFF, 0); });
  fbench("FB menu row",         [&] { fb->fillRoundRect(8, 60, 304, 29, 5, 0x041F); ftext(20, 67, "FS10 monitor", 2, 0xFFFF, 0x041F); });
  fbench("FB fillRect 300x66",  [&] { fb->fillRect(10, 170, 300, 66, 0x07E0); });
  fbench("FB vline x300 trend", [&] { for (int x = 0; x < 300; x++) fb->drawFastVLine(x, 30, 100, x & 0xFFFF); });
  fbench("FB FS10 full screen", [&] {
    fb->fillScreen(0);
    fb->fillRect(0, 0, 320, 26, 0x041F); ftext(6, 6, "FS10", 2, 0xFFFF, 0x041F);
    for (int i = 0; i < 4; i++) { ftext(8, 126 + i * 22, "TEMP", 1, 0x8410, 0); ftext(166, 126 + i * 22, "SW PT", 1, 0x8410, 0); }
    char b[16]; for (int i = 0; i < 4; i++) { snprintf(b, sizeof b, "%7.2f", 12.3f * i); ftext(60, 124 + i * 22, b, 2, 0xFFFF, 0); ftext(220, 124 + i * 22, b, 2, 0xFFFF, 0); }
    fb->drawRect(200, 34, 112, 78, 0x8410); ftext(8, 40, " 42 %", 3, 0xFFFF, 0);
  });
  // --- raw push shapes: how fast does a window write really go?
  auto shape = [](const char *name, int16_t x, int16_t y, int16_t w, int16_t h) {
    fb->fillScreen(0); fb->push();
    fb->fillRect(x, y, w, h, 0xF81F);
    uint32_t t0 = micros(); uint32_t px = fb->push(); uint32_t dt = micros() - t0;
    rp("  PUSH %-20s %6lu px (sent) %8.2f ms  = %5.2f Mbit/s\n", name, (unsigned long)px, dt / 1000.0f, px * 16.0f / dt);
  };
  fb->dmaEnable(false);
  rp("  -- writePixels (library) --\n");
  shape("full 320x240", 0, 0, 320, 240);
  shape("300 x 66", 10, 170, 300, 66);
  shape("144 x 16 (text2)", 10, 40, 144, 16);
  shape("48 x 8 (small)", 10, 40, 48, 8);
  if (fb->dmaBegin()) {
    rp("  -- TX-only DMA --\n");
    shape("full 320x240", 0, 0, 320, 240);
    shape("300 x 66", 10, 170, 300, 66);
    shape("144 x 16 (text2)", 10, 40, 144, 16);
    shape("48 x 8 (small)", 10, 40, 48, 8);
  } else rp("  DMA setup failed\n");
  // --- leave a test picture on the screen, sent through the DMA path
  fb->dmaEnable(true);
  fb->fillScreen(0);
  { const uint16_t c[] = { 0xF800, 0x07E0, 0x001F, 0xFFFF, 0xFFE0, 0x07FF, 0xF81F, 0x8410 };
    for (int i = 0; i < 8; i++) fb->fillRect(i * 40, 30, 40, 70, c[i]); }
  fb->fillRect(0, 0, 320, 26, 0x041F); ftext(6, 6, "DMA TEST PICTURE", 2, 0xFFFF, 0x041F);
  fb->drawRect(0, 0, 320, 240, 0xFFFF); fb->drawRect(1, 1, 318, 238, 0xFFFF);
  ftext(10, 110, "Colour bars above: red green blue white", 1, 0xFFFF, 0);
  ftext(10, 122, "yellow cyan magenta grey. Frame on all 4 edges.", 1, 0xFFFF, 0);
  ftext(10, 140, "12.34 mA", 3, 0xFFE0, 0); ftext(10, 170, "Text size 2: FLOW 42.5 %", 2, 0x07E0, 0);
  for (int x = 0; x < 300; x++) fb->drawFastVLine(10 + x, 200 + (x % 30 < 15 ? 0 : 10), 20, 0x07FF);
  fb->push();
  rp("SPI %lu MHz\n", (unsigned long)(hz / 1000000));
  for (int i = 0; i < nres; i++) { if (draw_us[i]) rp("  %-24s %8.2f ms  (draw %.2f)\n", res[i].name, res[i].us / 1000.0f, draw_us[i] / 1000.0f); else rp("  %-24s %8.2f ms\n", res[i].name, res[i].us / 1000.0f); }
}

void setup() {
  pinMode(PIN_TFT_LED, OUTPUT); digitalWrite(PIN_TFT_LED, HIGH);
  Serial.begin(115200);
  uint32_t t0 = millis(); while (!Serial && millis() - t0 < 4000) {}
    fb = new Fb(hw); fb->init(); if (!fb->ok()) { Serial.println("no RAM for frame buffer"); }
  static const uint32_t speeds[] = { 24000000 };
  for (uint32_t hz : speeds) run(hz);
}
void loop() {                                // print the full report again and again so a reader can catch it
  Serial.print("=== REPORT ===\n"); Serial.print(report); Serial.print("=== END ===\n");
  delay(2000);
}
