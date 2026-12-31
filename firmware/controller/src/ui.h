// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// FCI SAMD51 Universal Controller - screen helpers (ILI9341, 320 x 240 landscape).
// Everything draws text with a background colour so fields update in place
// without clearing the screen (no flicker, no frame buffer needed).
//
//   0..25    header: product name + mode tag
//   26..205  application area
//   206..221 status line (messages, faults)
//   224..239 info line: firmware version + RTC date/time (small)
#pragma once
#include <Adafruit_ILI9341.h>
#include "../../common/fb.h"

namespace ui {

extern Fb tft;                         // all drawing goes to this RAM frame buffer ...

constexpr int16_t W = 320, H = 240;
constexpr int16_t HEADER_H = 26, STATUS_Y = 206, INFO_Y = 221;   // info line: 19 px for Sans Bold 9 pt

// colours (RGB565)
constexpr uint16_t BG = ILI9341_BLACK;
constexpr uint16_t FG = ILI9341_WHITE;
constexpr uint16_t DIM = 0x8410;      // grey
constexpr uint16_t ACCENT = 0x041F;   // blue
constexpr uint16_t OK = 0x07E0;
constexpr uint16_t WARN = 0xFD20;     // orange
constexpr uint16_t LIGHT_ORANGE = 0xFDAC;   // firmware version on the info line
constexpr uint16_t BAD = 0xF800;
constexpr uint16_t PANEL = 0x18E3;    // dark grey
constexpr uint16_t MENU_BAR = 0xC300; // dark orange: the product menu title bar

void begin();
void flush();                          // ... and flush() sends the changed parts to the panel (once per main-loop pass)
void flushAll();                       // send everything now (before a long delay)
void clear();                          // whole screen, then redraws the info line

// bar = header colour; centerTitle centres the title (no mode tag then).
void header(const char *title, const char *mode, uint16_t modeColour, uint16_t bar = ACCENT, bool centerTitle = false);
constexpr uint16_t DARK_YELLOW = 0xBDE0;   // value labels (Meter info)
constexpr uint16_t STATUS_COL = 0x07FF;   // status line default: cyan (the info line is white)
void status(const char *text, uint16_t colour = STATUS_COL);
void info();                           // bottom line: the clock, centred; call once a second
void infoRight(const char *text);      // optional box at the right end of the info line (clock moves left); nullptr = none
void infoColours(uint16_t clock, uint16_t right, uint16_t box);   // text colours of the clock and the right box, and the box fill

// A value that redraws only when its text or colour changes.
struct Field {
  int16_t x, y;          // top-left of the value
  uint8_t size;          // text size (1 = 6x8 px characters)
  uint8_t width;         // characters reserved (padding erases old text)
  uint16_t colour;
  char shown[24];        // last text drawn
  // optional nicer font: when font is not FNT_SMALL the value is drawn in the box (x, y, boxW, boxH) instead
  uint8_t font;          // a ui::Font value (0 = the built-in size above)
  int16_t boxW, boxH;
  uint8_t align;         // a ui::Align value
};
void label(int16_t x, int16_t y, const char *text, uint8_t size = 1, uint16_t colour = DIM);

// ---- nicer text (bold proportional fonts from Adafruit GFX; they live in flash, no RAM)
enum Font : uint8_t { FNT_SMALL,      // built-in 6x8: dense captions, status line
                      FNT_TEXT,       // Sans 9 pt: paragraphs
                      FNT_TEXTB,      // Sans Bold 9 pt: list rows, short prompts
                      FNT_BOLD,       // Sans Bold 12 pt: values, choices, titles
                      FNT_BIG,        // Sans Bold 18 pt
                      FNT_HUGE };     // Sans Bold 24 pt: the main readout
enum Align : uint8_t { AL_LEFT, AL_CENTER, AL_RIGHT };
int16_t textWidth(Font f, const char *s);
// Text inside the box (x, y, w, h): centred vertically, aligned horizontally, shortened with ".." if it would not fit.
// bg >= 0 fills the box with that colour first (these fonts draw no background of their own).
void put(Font f, int16_t x, int16_t y, int16_t w, int16_t h, const char *s, uint16_t colour,
         Align a = AL_LEFT, int32_t bg = -1);
// Word-wrapped paragraph, at most maxLines lines of height lineH. Returns the number of lines drawn.
int wrap(Font f, int16_t x, int16_t y, int16_t w, int16_t lineH, int maxLines, const char *s, uint16_t colour,
         int32_t bg = -1);
void field(Field &f, const char *text, uint16_t colour);
inline void field(Field &f, const char *text) { field(f, text, f.colour); }
void fieldReset(Field &f);              // force the next field() to draw

// Vertical list menu with a scrolling window; draws rows that changed.
struct Menu {
  const char *const *items;
  uint8_t count, selected, top;
  bool centered;                       // selection menu: centred bold text; false = left-aligned columns (data lists)
  uint16_t selColour;                  // selected-row colour; 0 = ACCENT
};
void menuDraw(Menu &m, bool full);
bool menuTurn(Menu &m, int16_t delta, bool wrap = false);  // returns true if the selection moved; wrap = roll over at the ends

// Full-width banner across the middle (faults such as "NO 24 V SUPPLY").
void banner(const char *text, uint16_t colour);

}  // namespace ui
