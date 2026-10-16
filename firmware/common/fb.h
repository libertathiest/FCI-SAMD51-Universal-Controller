// Frame-buffer layer over an Adafruit_ILI9341 (320 x 240, RGB565, 150 KB of RAM).
// All Adafruit_GFX drawing (text, shapes) goes to RAM, so a screen never shows half-drawn.
// push() sends only the changed 8-row bands, each as one window write; with dmaBegin() the pixel
// data goes out by transmit-only DMA at the full SPI rate (measured 23.8 Mbit/s at 24 MHz,
// against 9.8 Mbit/s for the library's writePixels()).
#pragma once
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#ifndef FB_HOST                       // FB_HOST: PC preview build (tools/host), no DMA hardware
#include <SPI.h>
#include <Adafruit_ZeroDMA.h>
#endif

class Fb : public Adafruit_GFX {
 public:
  static constexpr int16_t FW = 320, FH = 240, BAND = 8, NB = FH / BAND;
  Fb(Adafruit_ILI9341 &t) : Adafruit_GFX(FW, FH), tft(t) { clearDirty(); }
  // Allocate the 150 KB buffer (call once at start-up, not from a static constructor).
  // The display's own memory is unknown at power-up, so every band starts dirty: the first frame sends it all.
  bool init() {
    if (!buf) {
      buf = (uint16_t *)malloc((size_t)FW * FH * 2);
      if (buf) memset(buf, 0, (size_t)FW * FH * 2);
    }
    for (int b = 0; b < NB; b++) { dx0[b] = 0; dx1[b] = FW - 1; }
    return buf != nullptr;
  }
  bool ok() const { return buf != nullptr; }
  static uint16_t color565(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }

#ifndef FB_HOST
  // Transmit-only DMA: the library's own SPI DMA also moves a received byte for every byte sent,
  // which caps it near 11 Mbit/s. Call after tft.begin() (needs SPI up). Returns false: stay on writePixels().
  bool dmaBegin() {
    if (dma.allocate() != DMA_STATUS_OK) return false;
    dma.setTrigger(SPI.getDMAC_ID_TX());
    dma.setAction(DMA_TRIGGER_ACTON_BEAT);
    for (int i = 0; i < BAND; i++) {
      d[i] = dma.addDescriptor(buf, (void *)SPI.getDataRegister(), 2, DMA_BEAT_SIZE_BYTE, true, false);
      if (!d[i]) return false;
    }
    dma.setCallback(dmaDone);
    sc = (volatile Sercom *)((uint32_t)SPI.getDataRegister() & ~0x3FFu);   // SERCOM instances are 1 KB apart
    useDma = dmaReady = true;
    return true;
  }
  bool dmaOn() const { return useDma; }
  void dmaEnable(bool on) { useDma = on && dmaReady; }

#else
  bool dmaBegin() { return false; }
  bool dmaOn() const { return false; }
  void dmaEnable(bool) {}
  const uint16_t *pixels() const { return buf; }      // big-endian RGB565, for screenshots
#endif

  // Only pixels that really change are marked, so redrawing an unchanged scene sends nothing to the display.
  void drawPixel(int16_t x, int16_t y, uint16_t c) override {
    if (!buf || (uint16_t)x >= FW || (uint16_t)y >= FH) return;
    const uint16_t v = __builtin_bswap16(c);            // stored big-endian: ready for the display
    if (buf[y * FW + x] == v) return;
    buf[y * FW + x] = v;
    mark(x, y, x, y);
  }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) override {
    if (!buf || w <= 0 || h <= 0) return;
    int16_t x1 = x + w - 1, y1 = y + h - 1;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x1 >= FW) x1 = FW - 1;
    if (y1 >= FH) y1 = FH - 1;
    if (x > x1 || y > y1) return;
    uint16_t s = __builtin_bswap16(c);
    for (int16_t yy = y; yy <= y1; yy++) {               // mark only the span of this row that changed
      uint16_t *p = buf + yy * FW + x;
      int16_t first = -1, last = -1;
      for (int16_t xx = x; xx <= x1; xx++, p++) {
        if (*p == s) continue;
        *p = s;
        if (first < 0) first = xx;
        last = xx;
      }
      if (first >= 0) mark(first, yy, last, yy);
    }
  }
  void fillScreen(uint16_t c) override { fillRect(0, 0, FW, FH, c); }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t c) override { fillRect(x, y, w, 1, c); }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t c) override { fillRect(x, y, 1, h, c); }

  // True if something changed and has not been sent yet.
  bool pending() const { for (int b = 0; b < NB; b++) if (dx0[b] <= dx1[b]) return true; return false; }

  // Send changed bands, at most maxBands of them (each 8 rows, about 1.7 ms with DMA) so one call
  // never blocks for long; the next call carries on where this one stopped. Returns pixels sent.
  uint32_t push(int maxBands = NB) {
    uint32_t sent = 0;
    int bands = 0;
    for (int n = 0; n < NB && bands < maxBands; n++) {
      int b = (cursor + n) % NB;
      if (dx0[b] > dx1[b]) continue;
      cursor = (b + 1) % NB; bands++;
      int16_t x = dx0[b], w = dx1[b] - x + 1, y = b * BAND;
      tft.startWrite();
      tft.setAddrWindow(x, y, w, BAND);
      if (useDma) sendDma(x, y, w);
      else if (w == FW) tft.writePixels(buf + y * FW, (uint32_t)FW * BAND, true, true);
      else for (int r = 0; r < BAND; r++) tft.writePixels(buf + (y + r) * FW + x, w, true, true);
      tft.endWrite();
      sent += (uint32_t)w * BAND;
      dx0[b] = FW; dx1[b] = -1;
    }
    return sent;
  }

 private:
#ifndef FB_HOST
  Adafruit_ZeroDMA dma;
  DmacDescriptor *d[BAND] = {};
  volatile Sercom *sc = nullptr;
  bool useDma = false;
  int cursor = 0;
  static volatile bool &busyFlag() { static volatile bool b = false; return b; }
  static void dmaDone(Adafruit_ZeroDMA *) { busyFlag() = false; }
  bool dmaReady = false;

  // Pixel data of one band (window already set, CS low): one descriptor per row, chained.
  void sendDma(int16_t x, int16_t y, int16_t w) {
    void *dst = (void *)SPI.getDataRegister();
    int k;
    if (w == FW) { dma.changeDescriptor(d[0], buf + y * FW, dst, (uint32_t)FW * BAND * 2); k = 1; }
    else { for (int r = 0; r < BAND; r++) dma.changeDescriptor(d[r], buf + (y + r) * FW + x, dst, (uint32_t)w * 2); k = BAND; }
    for (int j = 0; j < k - 1; j++) d[j]->DESCADDR.reg = (uint32_t)d[j + 1];
    d[k - 1]->DESCADDR.reg = 0;
    busyFlag() = true;
    dma.startJob();
    while (busyFlag()) {}
    while (!sc->SPI.INTFLAG.bit.TXC) {}                 // last byte fully shifted out before CS goes high
    for (int j = 0; j < BAND - 1; j++) d[j]->DESCADDR.reg = (uint32_t)d[j + 1];   // restore the chain
  }
#else
  bool useDma = false;
  int cursor = 0;
  void sendDma(int16_t, int16_t, int16_t) {}
#endif
  Adafruit_ILI9341 &tft;
  uint16_t *buf = nullptr;
  int16_t dx0[NB], dx1[NB];
  void clearDirty() { for (int b = 0; b < NB; b++) { dx0[b] = FW; dx1[b] = -1; } }
  void mark(int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
    for (int b = y0 / BAND; b <= y1 / BAND; b++) { if (x0 < dx0[b]) dx0[b] = x0; if (x1 > dx1[b]) dx1[b] = x1; }
  }
};
