// Products not written yet: each shows what it will do, so the menu and the
// product switching can be tested now.
#include "app.h"
#include "ui.h"

namespace {

void page(const char *title, const char *const *lines, uint8_t n) {
  ui::header(title, "COMING NEXT", ui::WARN);
  for (uint8_t i = 0; i < n; i++) ui::label(12, 44 + i * 18, lines[i], 1, ui::FG);
  ui::status("Panel button: back to products");
}

void none() {}
void noInput(board::Event) {}

void rs485() {
  static const char *const L[] = {
    "RS-485 bus tester with timestamps (THVD2450).",
    "Receive / transmit, baud scan, frame capture.",
  };
  page("RS-485", L, 2);
}

}  // namespace

const App appRs485     = { "RS-485 tester", rs485,     none, none, noInput, nullptr };
