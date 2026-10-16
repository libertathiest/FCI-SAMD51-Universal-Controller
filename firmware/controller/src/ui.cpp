#include "ui.h"
#include "board.h"
#include "app.h"
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>

namespace ui {

#ifndef TFT_SPI_HZ
#define TFT_SPI_HZ 60000000   // display SPI clock: 120 MHz / 2. Above the panel's rated write speed, but works on this board's display up to 100 MHz (at 200 MHz CPU); override with -DTFT_SPI_HZ=... to test
#endif
static Adafruit_ILI9341 panel(PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);
Fb tft(panel);

constexpr int FLUSH_BANDS = 8;     // bands (8 rows, ~1.7 ms each) sent per main-loop pass

static void text(int16_t x, int16_t y, const char *s, uint8_t size, uint16_t fg, uint16_t bg) {
  tft.setTextSize(size);
  tft.setTextColor(fg, bg);
  tft.setCursor(x, y);
  tft.print(s);
}

// Text in a GFX proportional font, placed inside the box (x0, y0, w, h), centred vertically and
// optionally horizontally. These fonts do not paint a background: the caller has filled the box.
static void ftext(const GFXfont *f, int16_t x0, int16_t y0, int16_t w, int16_t h, const char *s,
                  uint16_t fg, bool center) {
  int16_t bx, by; uint16_t bw, bh;
  tft.setFont(f);
  tft.getTextBounds(s, 0, 0, &bx, &by, &bw, &bh);
  int16_t x = (center ? x0 + (w - (int16_t)bw) / 2 : x0) - bx;
  int16_t y = y0 + (h - (int16_t)bh) / 2 - by;
  tft.setTextColor(fg);
  tft.setCursor(x, y);
  tft.print(s);
  tft.setFont(nullptr);
}

static const GFXfont *gfxFor(Font f) {
  switch (f) {
    case FNT_TEXT:  return &FreeSans9pt7b;
    case FNT_TEXTB: return &FreeSansBold9pt7b;
    case FNT_BOLD:  return &FreeSansBold12pt7b;
    case FNT_BIG:   return &FreeSansBold18pt7b;
    case FNT_HUGE:  return &FreeSansBold24pt7b;
    default:        return nullptr;
  }
}

int16_t textWidth(Font f, const char *s) {
  int16_t bx, by; uint16_t bw, bh;
  tft.setFont(gfxFor(f)); tft.setTextSize(1);
  tft.getTextBounds(s, 0, 0, &bx, &by, &bw, &bh);
  tft.setFont(nullptr);
  return (int16_t)bw;
}

void put(Font f, int16_t x, int16_t y, int16_t w, int16_t h, const char *s, uint16_t colour, Align a, int32_t bg) {
  if (bg >= 0) tft.fillRect(x, y, w, h, (uint16_t)bg);
  char buf[64]; strncpy(buf, s, sizeof buf - 1); buf[sizeof buf - 1] = 0;
  size_t n = strlen(buf);
  while (n > 2 && textWidth(f, buf) > w) {                  // too wide: shorten and mark it
    n--; buf[n] = 0;
    if (n > 2) { buf[n - 1] = '.'; buf[n - 2] = '.'; }
  }
  int16_t bx, by; uint16_t bw, bh;
  tft.setFont(gfxFor(f)); tft.setTextSize(1);
  tft.getTextBounds(buf, 0, 0, &bx, &by, &bw, &bh);
  int16_t cx = (a == AL_LEFT ? x : a == AL_CENTER ? x + (w - (int16_t)bw) / 2 : x + w - (int16_t)bw) - bx;
  int16_t cy = y + (h - (int16_t)bh) / 2 - by;
  tft.setTextColor(colour);
  tft.setCursor(cx, cy);
  tft.print(buf);
  tft.setFont(nullptr);
}

int wrap(Font f, int16_t x, int16_t y, int16_t w, int16_t lineH, int maxLines, const char *s, uint16_t colour, int32_t bg) {
  char line[64]; line[0] = 0; int lines = 0;
  const char *p = s;
  while (*p && lines < maxLines) {
    const char *e = p; while (*e && *e != ' ') e++;         // next word
    char word[40]; size_t wl = (size_t)(e - p); if (wl >= sizeof word) wl = sizeof word - 1;
    memcpy(word, p, wl); word[wl] = 0;
    char trial[sizeof line + 40]; snprintf(trial, sizeof trial, "%s%s%s", line, line[0] ? " " : "", word);
    if (line[0] && textWidth(f, trial) > w) {               // the word does not fit: emit the line, start a new one
      put(f, x, y + lines * lineH, w, lineH, line, colour, AL_LEFT, bg); lines++; line[0] = 0;
      if (lines >= maxLines) return lines;
      strncpy(line, word, sizeof line - 1); line[sizeof line - 1] = 0;
    } else {
      strncpy(line, trial, sizeof line - 1); line[sizeof line - 1] = 0;
    }
    p = e; while (*p == ' ') p++;
  }
  if (line[0] && lines < maxLines) { put(f, x, y + lines * lineH, w, lineH, line, colour, AL_LEFT, bg); lines++; }
  return lines;
}

#ifndef FB_HOST
// The library's begin() sends this list and then DISPLAY ON followed by a 150 ms wait, so the controller's power-up
// memory (random pixels) was visible until our first frame arrived.  Same list, but the display is switched on
// only after the first background-coloured frame is in its memory (see begin()).
static const uint8_t PROGMEM panelInit[] = {
  0xEF, 3, 0x03, 0x80, 0x02,
  0xCF, 3, 0x00, 0xC1, 0x30,
  0xED, 4, 0x64, 0x03, 0x12, 0x81,
  0xE8, 3, 0x85, 0x00, 0x78,
  0xCB, 5, 0x39, 0x2C, 0x00, 0x34, 0x02,
  0xF7, 1, 0x20,
  0xEA, 2, 0x00, 0x00,
  ILI9341_PWCTR1  , 1, 0x23,
  ILI9341_PWCTR2  , 1, 0x10,
  ILI9341_VMCTR1  , 2, 0x3e, 0x28,
  ILI9341_VMCTR2  , 1, 0x86,
  ILI9341_MADCTL  , 1, 0x48,
  ILI9341_VSCRSADD, 1, 0x00,
  ILI9341_PIXFMT  , 1, 0x55,
  ILI9341_FRMCTR1 , 2, 0x00, 0x18,
  ILI9341_DFUNCTR , 3, 0x08, 0x82, 0x27,
  0xF2, 1, 0x00,
  ILI9341_GAMMASET , 1, 0x01,
  ILI9341_GMCTRP1 , 15, 0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08,
    0x4E, 0xF1, 0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00,
  ILI9341_GMCTRN1 , 15, 0x00, 0x0E, 0x14, 0x03, 0x11, 0x07,
    0x31, 0xC1, 0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F,
  ILI9341_SLPOUT  , 0x80,                // exit sleep, 150 ms
  0x00                                   // end (no DISPON here)
};
static void panelBegin() {
  panel.initSPI(TFT_SPI_HZ);           // hardware reset and SPI
  const uint8_t *a = panelInit;
  uint8_t cmd;
  while ((cmd = pgm_read_byte(a++)) > 0) {
    uint8_t x = pgm_read_byte(a++), n = x & 0x7F;
    panel.sendCommand(cmd, a, n);
    a += n;
    if (x & 0x80) delay(150);
  }
}
#endif

void begin() {
#ifdef FB_HOST
  panel.begin(TFT_SPI_HZ);
#else
  panelBegin();                    // display stays off until the first frame is in
#endif
  panel.setRotation(3);            // landscape, turned 180 degrees from rotation 1
  if (!tft.init()) board::led(true, false, false);   // no RAM for the frame buffer: red LED, blank screen
#ifndef TFT_NO_DMA                // -DTFT_NO_DMA: draw through the library instead (test)
  tft.dmaBegin();                  // transmit-only DMA; without it the buffer still works, 2.4x slower
#endif
  tft.setTextWrap(false);
  clear();
  flushAll();
#ifndef FB_HOST
  panel.sendCommand(ILI9341_DISPON); // now the panel shows the background colour, not its power-up noise
#endif
}

void flush() { tft.push(FLUSH_BANDS); }
void flushAll() { while (tft.pending()) tft.push(); }

void clear() {
  tft.fillScreen(BG);
  tft.fillRect(0, INFO_Y, W, H - INFO_Y, BG);
  tft.drawFastHLine(0, INFO_Y - 1, W, PANEL);
  info();
}

void header(const char *title, const char *mode, uint16_t modeColour, uint16_t bar, bool centerTitle) {
  tft.fillRect(0, 0, W, HEADER_H, bar);
  ftext(&FreeSansBold12pt7b, 6, 0, W - 12, HEADER_H, title, FG, centerTitle);
  if (!centerTitle && mode && *mode) {
    int16_t mw = strlen(mode) * 6 + 8;
    tft.fillRoundRect(W - mw - 4, 5, mw, 16, 3, modeColour);
    text(W - mw, 9, mode, 1, BG, modeColour);
  }
}

void status(const char *s, uint16_t colour) {
  // same Sans Bold 9 pt as the info line, in its own colour; cut to what fits the width
  tft.fillRect(0, STATUS_Y, W, INFO_Y - 1 - STATUS_Y, BG);     // the GFX font does not paint its background
  tft.setFont(&FreeSansBold9pt7b);
  char buf[64];
  snprintf(buf, sizeof buf, "%s", s);
  int16_t bx, by; uint16_t bw, bh;
  tft.getTextBounds(buf, 0, 0, &bx, &by, &bw, &bh);
  for (size_t n = strlen(buf); bw > W - 8 && n > 0; n--) {
    buf[n - 1] = 0;
    tft.getTextBounds(buf, 0, 0, &bx, &by, &bw, &bh);
  }
  tft.setFont(nullptr);
  ftext(&FreeSansBold9pt7b, 4, STATUS_Y, W, INFO_Y - 1 - STATUS_Y, buf, colour, false);
}

void info() {
  char buf[54], tm[40];
  board::Time t = board::now();
  if (t.valid) snprintf(tm, sizeof tm, "%04u-%02u-%02u %02u:%02u:%02u", t.year, t.mon, t.day, t.h, t.m, t.s);
  else strcpy(tm, "clock not set");
  // left: firmware build stamp, same date format as the clock on the right (both fit on one line)
  static const char MONTHS[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char mon[4] = {0}; int day = 0, year = 0;
  sscanf(__DATE__, "%3s %d %d", mon, &day, &year);
  const int month = (strstr(MONTHS, mon) - MONTHS) / 3 + 1;
  snprintf(buf, sizeof buf, "%04d-%02d-%02d %.5s", year, month, day, __TIME__);
  // Sans Bold 9 pt, white: the old 6x8 grey text was too small to read at arm's length
  tft.fillRect(0, INFO_Y, W, H - INFO_Y, BG);                  // clear last second's time (the GFX font does not paint its background)
  tft.setFont(&FreeSansBold9pt7b);
  int16_t bx, by; uint16_t bw, bh;
  tft.getTextBounds(tm, 0, 0, &bx, &by, &bw, &bh);
  tft.setFont(nullptr);
  ftext(&FreeSansBold9pt7b, 4, INFO_Y, W, H - INFO_Y, buf, FG, false);
  ftext(&FreeSansBold9pt7b, W - 4 - (int16_t)bw, INFO_Y, bw, H - INFO_Y, tm, FG, false);
}

void label(int16_t x, int16_t y, const char *s, uint8_t size, uint16_t colour) {
  text(x, y, s, size, colour, BG);
}

void fieldReset(Field &f) { f.shown[0] = '\x01'; f.shown[1] = 0; }

void field(Field &f, const char *s, uint16_t colour) {
  if (colour == f.colour && strncmp(f.shown, s, sizeof f.shown) == 0) return;
  if (f.font) {                                             // nicer font: draw into the box (it clears the old text)
    put((Font)f.font, f.x, f.y, f.boxW, f.boxH, s, colour, (Align)f.align, BG);
    strncpy(f.shown, s, sizeof f.shown - 1); f.shown[sizeof f.shown - 1] = 0;
    f.colour = colour;
    return;
  }
  char buf[32];
  snprintf(buf, sizeof buf, "%-*.*s", f.width, f.width, s);   // pad to erase old text
  text(f.x, f.y, buf, f.size, colour, BG);
  strncpy(f.shown, s, sizeof f.shown - 1); f.shown[sizeof f.shown - 1] = 0;
  f.colour = colour;
}

// ---------------------------------------------------------------- menu
constexpr int16_t MENU_TOP = HEADER_H + 8, ROW_H = 34;
constexpr uint8_t VISIBLE = 5;

static void menuRow(Menu &m, uint8_t i) {
  int16_t y = MENU_TOP + (i - m.top) * ROW_H;
  bool on = i == m.selected;
  uint16_t sel = m.selColour ? m.selColour : ACCENT;
  tft.fillRoundRect(8, y, W - 16, ROW_H - 5, 5, on ? sel : PANEL);
  if (m.centered) ftext(&FreeSansBold12pt7b, 8, y, W - 16, ROW_H - 5, m.items[i], on ? FG : 0xC618, true);
  else {                                                    // data list: name left, value right (rows are "name       value")
    char left[28], right[28];
    strncpy(left, m.items[i], sizeof left - 1); left[sizeof left - 1] = 0;
    right[0] = 0;
    if (strlen(left) > 13) { strncpy(right, left + 13, sizeof right - 1); right[sizeof right - 1] = 0; left[13] = 0; }
    for (char *q = left + strlen(left); q > left && q[-1] == ' '; ) *--q = 0;
    const char *r = right; while (*r == ' ') r++;
    put(FNT_BOLD, 16, y, 150, ROW_H - 5, left, on ? FG : DIM, AL_LEFT);
    put(FNT_BOLD, 150, y, W - 150 - 16, ROW_H - 5, r, FG, AL_RIGHT);
  }
}

void menuDraw(Menu &m, bool full) {
  if (full) tft.fillRect(0, MENU_TOP, W, VISIBLE * ROW_H, BG);
  for (uint8_t i = m.top; i < m.count && i < m.top + VISIBLE; i++) menuRow(m, i);
  // scroll hints
  tft.fillRect(W - 8, MENU_TOP, 8, VISIBLE * ROW_H, BG);
  if (m.top > 0) tft.fillTriangle(W - 7, MENU_TOP + 8, W - 1, MENU_TOP + 8, W - 4, MENU_TOP + 2, DIM);
  if (m.top + VISIBLE < m.count) {
    int16_t yb = MENU_TOP + VISIBLE * ROW_H - 8;
    tft.fillTriangle(W - 7, yb, W - 1, yb, W - 4, yb + 6, DIM);
  }
}

bool menuTurn(Menu &m, int16_t delta, bool wrap) {
  int16_t n = m.count, s = (int16_t)m.selected + delta;   // delta = clicks: one row per click
  if (wrap && n > 0) s = ((s % n) + n) % n;               // roll over the top and bottom
  else            s = constrain(s, 0, n - 1);
  if (s == m.selected) return false;
  uint8_t old = m.selected;
  m.selected = s;
  if (m.selected < m.top) { m.top = m.selected; menuDraw(m, true); }
  else if (m.selected >= m.top + VISIBLE) { m.top = m.selected - VISIBLE + 1; menuDraw(m, true); }
  else { menuRow(m, old); menuRow(m, m.selected); }
  return true;
}

void banner(const char *s, uint16_t colour) {
  const int16_t y = 96, h = 44;
  tft.fillRoundRect(16, y, W - 32, h, 6, colour);
  put(FNT_BOLD, 24, y, W - 48, h, s, BG, AL_CENTER);
}

}  // namespace ui
