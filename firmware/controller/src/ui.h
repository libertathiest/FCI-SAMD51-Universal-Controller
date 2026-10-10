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
constexpr int16_t HEADER_H = 26, STATUS_Y = 206, INFO_Y = 224;

// colours (RGB565)
constexpr uint16_t BG = ILI9341_BLACK;
constexpr uint16_t FG = ILI9341_WHITE;
constexpr uint16_t DIM = 0x8410;      // grey
constexpr uint16_t ACCENT = 0x041F;   // blue
constexpr uint16_t OK = 0x07E0;
constexpr uint16_t WARN = 0xFD20;     // orange
constexpr uint16_t BAD = 0xF800;
constexpr uint16_t PANEL = 0x18E3;    // dark grey
constexpr uint16_t MENU_BAR = 0xC300; // dark orange: the product menu title bar

void begin();
void flush();                          // ... and flush() sends the changed parts to the panel (once per main-loop pass)
void flushAll();                       // send everything now (before a long delay)
void clear();                          // whole screen, then redraws the info line

// bar = header colour; centerTitle centres the title (no mode tag then).
void header(const char *title, const char *mode, uint16_t modeColour, uint16_t bar = ACCENT, bool centerTitle = false);
void status(const char *text, uint16_t colour = DIM);
void info();                           // version + RTC; call once a second

// A value that redraws only when its text or colour changes.
struct Field {
  int16_t x, y;          // top-left of the value
  uint8_t size;          // text size (1 = 6x8 px characters)
  uint8_t width;         // characters reserved (padding erases old text)
  uint16_t colour;
  char shown[24];        // last text drawn
};
void label(int16_t x, int16_t y, const char *text, uint8_t size = 1, uint16_t colour = DIM);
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
bool menuTurn(Menu &m, int16_t delta);  // returns true if the selection moved

// Full-width banner across the middle (faults such as "NO 24 V SUPPLY").
void banner(const char *text, uint16_t colour);

}  // namespace ui
