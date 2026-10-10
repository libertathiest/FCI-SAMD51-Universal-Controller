#include "ui.h"
#include "board.h"
#include "app.h"
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>

namespace ui {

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

void begin() {
  panel.begin(24000000);
  panel.setRotation(1);            // landscape
  if (!tft.init()) board::led(true, false, false);   // no RAM for the frame buffer: red LED, blank screen
  tft.dmaBegin();                  // transmit-only DMA; without it the buffer still works, 2.4x slower
  tft.setTextWrap(false);
  clear();
  flushAll();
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
  char buf[54];
  snprintf(buf, sizeof buf, "%-52.52s", s);
  text(4, STATUS_Y + 4, buf, 1, colour, BG);
}

void info() {
  char buf[54], tm[40];
  board::Time t = board::now();
  if (t.valid) snprintf(tm, sizeof tm, "%04u-%02u-%02u %02u:%02u:%02u", t.year, t.mon, t.day, t.h, t.m, t.s);
  else strcpy(tm, "clock not set");
  snprintf(buf, sizeof buf, "FW %s", FW_VERSION);
  text(4, INFO_Y + 4, buf, 1, DIM, BG);
  int16_t x = W - 4 - (int16_t)strlen(tm) * 6;
  text(x, INFO_Y + 4, tm, 1, DIM, BG);
}

void label(int16_t x, int16_t y, const char *s, uint8_t size, uint16_t colour) {
  text(x, y, s, size, colour, BG);
}

void fieldReset(Field &f) { f.shown[0] = '\x01'; f.shown[1] = 0; }

void field(Field &f, const char *s, uint16_t colour) {
  if (colour == f.colour && strncmp(f.shown, s, sizeof f.shown) == 0) return;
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
  else text(20, y + 7, m.items[i], 2, on ? FG : DIM, on ? sel : PANEL);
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

bool menuTurn(Menu &m, int16_t delta) {
  int16_t s = constrain((int16_t)m.selected + (delta > 0 ? 1 : -1), 0, (int16_t)m.count - 1);  // menus: one row per detent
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
  int16_t x = (W - (int16_t)strlen(s) * 12) / 2;
  text(x > 20 ? x : 20, y + 14, s, 2, BG, colour);
}

}  // namespace ui
