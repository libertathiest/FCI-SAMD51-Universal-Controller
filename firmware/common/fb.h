// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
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
    d = dma.addDescriptor(buf, (void *)SPI.getDataRegister(), 2, DMA_BEAT_SIZE_BYTE, true, false);
    if (!d) return false;
    dma.setCallback(dmaDone);
    sc = (volatile Sercom *)((uint32_t)SPI.getDataRegister() & ~0x3FFu);   // SERCOM instances are 1 KB apart
    useDma = dmaReady = true;
    return true;
  }
  // Exclusive ownership of the top 192 rows during Mandelbrot. The two
  // staging strips reuse framebuffer storage. Drain before UI/other SPI work.
  static constexpr int stripH=6;
  uint16_t *strip(int slot){return buf+slot*FW*stripH;}
  void restoreScene(){mark(0,0,FW-1,191);}
  // Alien Math borrows the RAM behind the caption after flushing it.
  void refreshCaption(){mark(0,192,FW-1,219);}
  bool stripActive()const{return inFlight && busyFlag();}
  uint32_t stripStart()const{return started;}
  void launchStrip(int slot,int y){
    pendingSlot=slot;pendingY=y;
    tft.startWrite();tft.setAddrWindow(0,y,FW,stripH);
    if(useDma){
      dma.changeDescriptor(d,(void*)strip(slot),nullptr,FW*stripH*2);
      busyFlag()=true;timing()=true;started=micros();
      if(dma.startJob()==DMA_STATUS_OK){inFlight=true;return;}
      busyFlag()=false;timing()=false;useDma=false;dmaFails++;
    }
    tft.writePixels(strip(slot),FW*stripH,true,true);
    tft.endWrite();
  }
  uint32_t drainStrip(){
    if(!inFlight)return 0;
    inFlight=false;
    while(busyFlag()||!sc->SPI.INTFLAG.bit.TXC){
      if(uint32_t(micros()-started)>DMA_TIMEOUT_US){
        dma.abort();timing()=false;busyFlag()=false;
        useDma=false;dmaFails++;tft.endWrite();
        launchStrip(pendingSlot,pendingY);return 0;
      }
    }
    timing()=false;tft.endWrite();
    return finished()-started;
  }
  bool dmaOn() const { return useDma; }
  void dmaEnable(bool on) { useDma = on && dmaReady; }
  uint16_t dmaFailures() const { return dmaFails; }   // DMA jobs that timed out (each one switched DMA off)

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
    const int start = cursor;
    for (int n = 0; n < NB && bands < maxBands; n++) {
      int b = (start + n) % NB;
      if (dx0[b] > dx1[b]) continue;
      cursor = (b + 1) % NB; bands++;
      int16_t x = dx0[b], w = dx1[b] - x + 1, y = b * BAND;
      tft.startWrite();
      tft.setAddrWindow(x, y, w, BAND);
      if (useDma && !sendDma(x, y, w)) {               // DMA never finished: drop to writePixels() and resend this band
        tft.endWrite();
        useDma = false; dmaFails++;
        tft.startWrite();
        tft.setAddrWindow(x, y, w, BAND);
      }
      if (useDma) {}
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
  DmacDescriptor *d = nullptr;
  volatile Sercom *sc = nullptr;
  bool useDma = false;
  int cursor = 0;
  static volatile bool &busyFlag() { static volatile bool b = false; return b; }
  bool inFlight=false;
  int pendingSlot=0,pendingY=0;
  uint32_t started=0;
  static volatile bool &timing(){static volatile bool on=false;return on;}
  static volatile uint32_t &finished(){static volatile uint32_t us=0;return us;}
  static void dmaDone(Adafruit_ZeroDMA *) {
    if(timing())finished()=micros();
    busyFlag() = false;
  }
  bool dmaReady = false;

  // Pixel data of one band (window already set, CS low): one job for a full-width band, else one job per row.
  // Single jobs only, never chained descriptors (2026-12-24): the SAMD51 errata say a chained channel can fetch a wrong
  // descriptor when another channel is enabled, and the audio enables its own about 333 times a second.
  // Returns false if a job did not finish in DMA_TIMEOUT_US (callback lost, channel stopped):
  // it is aborted and the caller resends the band without DMA, so the UI never hangs here.
  static constexpr uint32_t DMA_TIMEOUT_US = 20000;   // a full band takes about 1.7 ms
  uint16_t dmaFails = 0;
  bool sendRun(const uint16_t *p, uint32_t pixels) {
    dma.changeDescriptor(d, (void *)p, (void *)SPI.getDataRegister(), pixels * 2);
    busyFlag() = true;
    if (dma.startJob() != DMA_STATUS_OK) { busyFlag() = false; return false; }
    const uint32_t t0 = micros();
    while (busyFlag())
      if (micros() - t0 > DMA_TIMEOUT_US) { dma.abort(); busyFlag() = false; return false; }
    return true;
  }
  bool sendDma(int16_t x, int16_t y, int16_t w) {
    bool ok = true;
    if (w == FW) ok = sendRun(buf + y * FW, (uint32_t)FW * BAND);
    else for (int r = 0; r < BAND && ok; r++) ok = sendRun(buf + (y + r) * FW + x, w);
    const uint32_t t0 = micros();
    while (!sc->SPI.INTFLAG.bit.TXC)                    // last byte fully shifted out before CS goes high
      if (micros() - t0 > DMA_TIMEOUT_US) { ok = false; break; }
    return ok;
  }
#else
  bool useDma = false;
  int cursor = 0;
  bool sendDma(int16_t, int16_t, int16_t) { return true; }
  uint16_t dmaFails = 0;
#endif
  Adafruit_ILI9341 &tft;
  uint16_t *buf = nullptr;
  int16_t dx0[NB], dx1[NB];
  void clearDirty() { for (int b = 0; b < NB; b++) { dx0[b] = FW; dx1[b] = -1; } }
  void mark(int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
    for (int b = y0 / BAND; b <= y1 / BAND; b++) { if (x0 < dx0[b]) dx0[b] = x0; if (x1 > dx1[b]) dx1[b] = x1; }
  }
};
