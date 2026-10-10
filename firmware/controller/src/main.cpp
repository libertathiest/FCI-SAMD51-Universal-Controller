// FCI SAMD51 Universal Controller - main firmware.
//
// Start-up: chirp, splash, then straight into the product chosen last time
// (saved in flash). With no product chosen yet, the product menu opens.
// Hold the knob AND the panel button together for 1 s at any time to return
// to the product menu. "Service & bring-up" is a tool, not a product: it is
// never saved as the start-up choice.

#include <Arduino.h>
#include "app.h"
#include "board.h"
#include "ui.h"

static const App *const PRODUCTS[] = { &appFs10, &appSt51, &appGenerator, &appRs485, &appService };
constexpr uint8_t N_PRODUCTS = sizeof PRODUCTS / sizeof PRODUCTS[0];
constexpr uint8_t SERVICE_INDEX = N_PRODUCTS - 1;

static const char *names[N_PRODUCTS];
static ui::Menu menu = { names, N_PRODUCTS, 0, 0, true, 0 };   // blue selection; only the title bar is orange
static const App *active = nullptr;
static uint8_t lastSecond = 0xFF;

static void showMenu() {
  ui::clear();
  ui::header("Select product", "", 0, ui::MENU_BAR, true);
  ui::menuDraw(menu, true);
  ui::status("Turn: choose    Push: start");
}

static void start(uint8_t i) {
  active = PRODUCTS[i];
  if (i != SERVICE_INDEX && board::settings().product != i) {
    board::settings().product = i;
    board::saveSettings();
  }
  ui::clear();
  active->enter();
}

static void stop() {
  if (active) active->leave();
  active = nullptr;
}

static void splash() {
  ui::clear();
  ui::tft.fillRect(0, 70, ui::W, 70, ui::ACCENT);
  ui::tft.setTextColor(ui::FG, ui::ACCENT);
  ui::tft.setTextSize(3); ui::tft.setCursor(24, 82);  ui::tft.print("FCI Universal");
  ui::tft.setTextSize(2); ui::tft.setCursor(24, 114); ui::tft.print("Controller  SAMD51");
  ui::status("Knob + panel button held 1 s: choose product");
}

namespace fs10sim { void begin(); void service(); }

void setup() {
#ifdef FCI_RAM_BALLAST                         // bench: make the 256 KB Grand Central behave like the 192 KB real chip
  static uint8_t *volatile ballast = (uint8_t *)malloc(FCI_RAM_BALLAST);   (void)ballast;   // volatile: else the compiler drops the unused malloc
#endif
  board::begin();
  Serial.begin(115200);           // USB CDC (the FS10 bridge uses it as the PC port)
  ui::begin();
#ifdef FCI_FS10_SIM
  fs10sim::begin();
#endif
  for (uint8_t i = 0; i < N_PRODUCTS; i++) names[i] = PRODUCTS[i]->name;
  splash();
  ui::flushAll();
  board::bootChirp();
  delay(1200);

  uint8_t p = board::settings().product;
  if (p < N_PRODUCTS && p != SERVICE_INDEX) { menu.selected = p; start(p); }
  else showMenu();
}

void loop() {
  board::service();
#ifdef FCI_FS10_SIM
  fs10sim::service();
#endif

  board::Event e;
  while ((e = board::nextEvent()).type != board::EV_NONE) {
    if (e.type == board::EV_SELECT) {          // knob + panel held: product menu
      stop();
      board::beep(900, 60);
      showMenu();
      continue;
    }
    if (e.type == board::EV_PANEL && active && (!active->atTop || active->atTop())) {
      stop();                                  // panel button = up one level; from an app's top screen: products
      board::beep(900, 60);
      showMenu();
      continue;
    }
    if (active) { active->input(e); continue; }
    if (e.type == board::EV_TURN) { if (ui::menuTurn(menu, e.delta)) board::beep(2400, 3); }
    else if (e.type == board::EV_PRESS) {      // (the panel button is "up": nothing above this menu)
      board::beep(1500, 40);
      start(menu.selected);
    }
  }

  if (active) active->loop();

  board::Time t = board::now();
  if (t.s != lastSecond) { lastSecond = t.s; ui::info(); }
  ui::flush();
}
