// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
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
  tft.setFont(f); tft.setTextSize(1);                      // an earlier size-2/3 built-in text must not scale these fonts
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
#ifdef FB_HOST
  if (textWidth(f, buf) > w) fprintf(stderr, "CUT: \"%s\" (font %d, %d px > box %d at x %d)\n", buf, (int)f, (int)textWidth(f, buf), (int)w, (int)x);
#endif
  while (n > 2 && textWidth(f, buf) > w) {                  // too wide: shorten and mark it
    n--; buf[n] = 0;
    if (n > 2) { buf[n - 1] = '.'; buf[n - 2] = '.'; }
  }
  int16_t bx, by; uint16_t bw, bh;
  char ref[sizeof buf];                                     // place the text as if every digit were a 0: a changing number stays put
  for (size_t i = 0; i < sizeof buf; i++) ref[i] = buf[i] >= '0' && buf[i] <= '9' ? '0' : buf[i];   // (0 and 8 are a pixel taller than 1 and 7)
  tft.setFont(gfxFor(f)); tft.setTextSize(1);
  tft.getTextBounds(ref, 0, 0, &bx, &by, &bw, &bh);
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
// Two panel controllers are in use (2026-11-25).  The start-up reads the controller's ID and picks the list:
//  - ILI9341: the original panels.
//  - Sitronix ST7789-type, ID 81 81 B3 (registers DA/DB/DC), the batch bought Nov 2026.  It ignores the ILI9341 ID
//    command D3, and the ILI9341 power/VCOM/gamma values give a speckled, rotated picture.  Verified on the board:
//    this list, colour inversion OFF, same rotation as the ILI9341 panels.
// Anything that is not an exact 81 81 B3 gets the ILI9341 list, so existing units behave exactly as before.
static const uint8_t PROGMEM initSt7789[] = {
  0x01, 0x80,                                  // software reset, 150 ms
  0x11, 0x80,                                  // sleep out, 150 ms
  0x13, 0,                                     // normal display mode
  0x36, 1, 0x00,                               // MADCTL (setRotation rewrites it)
  0xB6, 2, 0x0A, 0x82,
  0xB0, 2, 0x00, 0xE0,                         // RAM control
  0x3A, 1, 0x55,                               // 16-bit colour
  0xB2, 5, 0x0C, 0x0C, 0x00, 0x33, 0x33,       // porch
  0xB7, 1, 0x35,                               // gate control
  0xBB, 1, 0x28,                               // VCOM
  0xC0, 1, 0x0C,
  0xC2, 2, 0x01, 0xFF,
  0xC3, 1, 0x10,
  0xC4, 1, 0x20,
  0xC6, 1, 0x0F,                               // 60 Hz
  0xD0, 2, 0xA4, 0xA1,                         // power control
  0xE0, 14, 0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x32, 0x44, 0x42, 0x06, 0x0E, 0x12, 0x14, 0x17,
  0xE1, 14, 0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x31, 0x54, 0x47, 0x0E, 0x1C, 0x17, 0x1B, 0x1E,
  0x20, 0,                                     // inversion OFF (checked on the board: ON looks like a negative)
  0x2A, 4, 0x00, 0x00, 0x00, 0xEF,
  0x2B, 4, 0x00, 0x00, 0x01, 0x3F,
  0x00                                         // end (no DISPON here)
};
static const uint8_t PROGMEM initIli9341[] = {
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

uint8_t panelId[3] = { 0, 0, 0 };              // DA, DB, DC as read at start-up (J-Link: nm firmware.elf | grep panelId)
bool panelSt7789 = false;

#if defined(TFT_FORCE_ST7789) && defined(TFT_ON_J6)
#error "The dedicated HART board uses J7 display wiring, not the J6-display wildcard."
#endif
#ifndef TFT_FORCE_ST7789
// Read one ID register at the slow clock (reads are rated to ~6 MHz).  DA/DB/DC answer without a dummy cycle
// on both controller families.
static uint8_t readId(uint8_t cmd) {
  panel.startWrite(); panel.SPI_DC_LOW(); panel.spiWrite(cmd); panel.SPI_DC_HIGH();
  uint8_t v = panel.spiRead();
  panel.endWrite();
  return v;
}

static void detectPanel() {
  panel.initSPI(2000000);                      // hardware reset
  panel.sendCommand(0x01); delay(150);         // software reset
  panelId[0] = readId(0xDA); panelId[1] = readId(0xDB); panelId[2] = readId(0xDC);
  panelSt7789 = panelId[0] == 0x81 && panelId[1] == 0x81 && panelId[2] == 0xB3;
}

#endif

static void panelBegin() {
#ifdef TFT_FORCE_ST7789
  // HART bench board: the display return wire is broken. Never read an ID.
  // Leave panelId zero: no ID was measured; this is an explicit panel selection.
  panelSt7789 = true;
#else
  detectPanel();
#endif
  panel.initSPI(TFT_SPI_HZ);           // hardware reset and SPI at full speed
  const uint8_t *a = panelSt7789 ? initSt7789 : initIli9341;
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
#if defined(HART_BOARD) || defined(TFT_ROTATE_180)
  panel.setRotation(1);            // dedicated HART board: 180 degrees from the universal orientation
#else
  panel.setRotation(3);            // landscape, turned 180 degrees from rotation 1
#endif
#ifndef FB_HOST
  if (panelSt7789) {               // ST7789 panel: rotation 3 (MADCTL E8) shows a mirror image; flip MX (checked on the board)
    uint8_t m = 0xE8 ^ 0x40;
#if defined(HART_BOARD) || defined(TFT_ROTATE_180)
    m ^= 0xC0;                    // reverse both axes: 0xA8 -> 0x68; preserve landscape and colour order
#endif
    panel.sendCommand(0x36, &m, 1);
  }
#endif
  // 2026-12-02: newlib allocates its float-printing state (_mp, Bigints) on the first %f/%g. Do that here,
  // before the 150 KB frame buffer takes the heap, so it lands low in RAM and not in the stack's space above the
  // buffer (Save settings hard-faulted in _dtoa_r with _mp inside the stack).
  { char w[48]; snprintf(w, sizeof w, "%.7g %.9f %.3f", 3.4e38, 123456789.123456789, -2.976); (void)w; }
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
    if (strlen(mode) == 1) {                                 // a single letter (T): larger badge, size-2 text
      tft.fillRoundRect(W - 30, 2, 26, 22, 4, modeColour);
      text(W - 30 + 8, 6, mode, 2, BG, modeColour);
    } else {
      int16_t mw = strlen(mode) * 6 + 8;
      tft.fillRoundRect(W - mw - 4, 5, mw, 16, 3, modeColour);
      text(W - mw, 9, mode, 1, BG, modeColour);
    }
  }
}

void status(const char *s, uint16_t colour) {
  // Sans Bold 9 pt, like the info line, in its own colour. 2026-11-19 (user: lines ran off the screen): a line that is
  // too wide first loses its extra spaces, then goes to the narrower Sans 9 pt; only then is it cut (marked "..").
  tft.fillRect(0, STATUS_Y, W, INFO_Y - 1 - STATUS_Y, BG);     // the GFX font does not paint its background
  char buf[72]; size_t n = 0;
  for (const char *p = s; *p && n + 1 < sizeof buf; p++) {
    if (*p == ' ' && n >= 2 && buf[n - 1] == ' ' && buf[n - 2] == ' ') continue;   // at most two spaces in a row
    buf[n++] = *p;
  }
  buf[n] = 0;
  const int16_t maxW = W - 6;
  const GFXfont *font = &FreeSansBold9pt7b;
  if (textWidth(FNT_TEXTB, buf) > maxW) {
    for (size_t i = 0, j = 0;; i++) {                            // squeeze every run of spaces to one
      if (buf[i] == ' ' && j && buf[j - 1] == ' ') continue;
      buf[j++] = buf[i];
      if (!buf[i]) break;
    }
    if (textWidth(FNT_TEXTB, buf) > maxW) font = &FreeSans9pt7b;
  }
  Font f = font == &FreeSans9pt7b ? FNT_TEXT : FNT_TEXTB;
#ifdef FB_HOST
  if (textWidth(f, buf) > maxW) fprintf(stderr, "CUT status: \"%s\" (%d px > %d)\n", buf, (int)textWidth(f, buf), (int)maxW);
#endif
  for (n = strlen(buf); n > 3 && textWidth(f, buf) > maxW; ) { buf[--n] = 0; buf[n - 1] = '.'; buf[n - 2] = '.'; }
  ftext(font, 3, STATUS_Y, W, INFO_Y - 1 - STATUS_Y, buf, colour, false);
}

static char infoBox[24];                 // text of the optional right-hand box on the info line ("" = none)
static uint16_t infoClockCol = FG, infoRightCol = 0xC679, infoBoxCol = 0x18E6;

void infoColours(uint16_t clock, uint16_t right, uint16_t box) {
  infoClockCol = clock; infoRightCol = right; infoBoxCol = box; info();
}

void infoRight(const char *s) {
  if (!s) s = "";
  if (strncmp(infoBox, s, sizeof infoBox) == 0) return;
  strncpy(infoBox, s, sizeof infoBox - 1); infoBox[sizeof infoBox - 1] = 0;
  info();
}

void info() {
  char tm[40];
  board::Time t = board::now();
  if (t.valid) snprintf(tm, sizeof tm, "%04u-%02u-%02u %02u:%02u:%02u", t.year, t.mon, t.day, t.h, t.m, t.s);
  else strcpy(tm, "clock not set");
  // Sans Bold 9 pt, white, centred (the GFX font does not paint its background, so clear first)
  tft.fillRect(0, INFO_Y, W, H - INFO_Y, BG);
  tft.setFont(&FreeSansBold9pt7b); tft.setTextSize(1);
  int16_t bx, by; uint16_t bw, bh;
  tft.getTextBounds(tm, 0, 0, &bx, &by, &bw, &bh);
  tft.setFont(nullptr);
  if (!infoBox[0]) {
    ftext(&FreeSansBold9pt7b, (W - (int16_t)bw) / 2, INFO_Y, bw, H - INFO_Y, tm, FG, false);
    return;
  }
  // 2026-11-22: clock in a rounded box at the left, infoBox in its own box at the right (Generator: total use time),
  // each text in its own colour (infoColours)
  const int16_t bh2 = H - INFO_Y - 2, clockW = (int16_t)bw + 10;
  tft.fillRoundRect(2, INFO_Y + 1, clockW, bh2, 5, infoBoxCol);
  ftext(&FreeSansBold9pt7b, 7, INFO_Y, bw, H - INFO_Y, tm, infoClockCol, false);
  const int16_t tw = textWidth(FNT_TEXTB, infoBox), boxW = tw + 12, boxX = W - boxW - 2;
  tft.fillRoundRect(boxX, INFO_Y + 1, boxW, bh2, 5, infoBoxCol);
  ftext(&FreeSansBold9pt7b, boxX + 6, INFO_Y, tw, H - INFO_Y, infoBox, infoRightCol, false);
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
