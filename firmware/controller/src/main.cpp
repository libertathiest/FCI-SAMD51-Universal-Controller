// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// FCI SAMD51 Universal Controller - main firmware.
//
// Start-up: chirp, splash, then the product menu with the last product highlighted (saved in flash).
// Only the function generator starts straight into itself (Bio Res units).
// Hold the knob AND the panel button together for 1 s at any time to return
// to the product menu. "Service & bring-up" is a tool, not a product: it is
// never saved as the start-up choice.

#include <Arduino.h>
#include "app.h"
#include <math.h>
#include "board.h"
#include "ui.h"
#include "fetch_proto.h"
#include "usb_drive.h"
#include "build_stamp.h"

#ifdef HART_BOARD
static const App *const PRODUCTS[] = { &appHart, &appService };
constexpr uint8_t N_PRODUCTS = sizeof PRODUCTS / sizeof PRODUCTS[0];
static const uint8_t PRODUCT_IDS[] = { 4, 5 }; // retain the universal firmware's IDs
constexpr uint8_t SERVICE_INDEX = 1;
#else
static const App *const PRODUCTS[] = { &appFs10, &appSt51, &appAf88, &appPitot, &appRs485, &appHart, &appService, &appGenerator, &appTennis, &appPipes, &appChase, &appPi, &appSha, &appChain, &appMandel, &appAlien };
constexpr uint8_t N_PRODUCTS = sizeof PRODUCTS / sizeof PRODUCTS[0];
// Preserve existing saved product IDs independently of display order.
static const uint8_t PRODUCT_IDS[] = { 0, 1, PRODUCT_AF88, 7, 3, 4, 5, 2, 8, 9, 10, 11, 12, 13, 14, 15 };
constexpr uint8_t SERVICE_INDEX = 6;

#endif

static const char *names[N_PRODUCTS];
static ui::Menu menu = { names, N_PRODUCTS, 0, 0, true, 0 };   // blue selection; only the title bar is orange
static const App *active = nullptr;
static uint8_t lastSecond = 0xFF;

static void showMenu() {
  ui::clear();
  ui::header("Select product", "", 0, ui::MENU_BAR, true);
  ui::menuDraw(menu, true);
  ui::status("Turn/choose, press to select");
}

static void start(uint8_t i) {
  active = PRODUCTS[i];
  if (i != SERVICE_INDEX && active != &appTennis && active != &appPipes && active != &appChase && active != &appPi && active != &appSha && active != &appChain && active != &appMandel && active != &appAlien && board::settings().product != PRODUCT_IDS[i]) {   // a tool and a game are never the start-up choice
    board::settings().product = PRODUCT_IDS[i];
    board::saveSettings();
  }
  ui::clear();
  active->enter();
}

static void stop() {
  if (active) active->leave();
  active = nullptr;
}

static uint8_t openRequest = 0xFF;            // a product asked to switch to another one (ST51 <-> AF88 detection)
void openProduct(uint8_t id) { openRequest = id; }

static void splash() {                       // static title scene: unchanged pixels are not resent, so only the meters update
  // two flow traces across the top, the way a transmitter draws them
  for (int x = 0; x < ui::W - 1; x++) {
    int y1 = 30 + (int)(13.0f * sinf(x * 0.055f)), y2 = 30 + (int)(13.0f * sinf(x * 0.055f + 1.6f));
    ui::tft.drawPixel(x, y2, ui::DIM);
    ui::tft.drawPixel(x, y1, ui::OK);
    ui::tft.drawPixel(x, y1 + 1, ui::OK);
  }
  ui::tft.fillRect(0, 62, ui::W, 84, ui::ACCENT);
  ui::put(ui::FNT_BIG, 0, 70, ui::W, 38, "FCI Universal", ui::FG, ui::AL_CENTER);
  ui::put(ui::FNT_BOLD, 0, 108, ui::W, 30, "Controller  SAMD51", ui::FG, ui::AL_CENTER);
}

// Draw identification last so the animation cannot cover it.
static void splashIdentity() {
  char sn[32], snLine[40];
  board::unitSerialText(sn, sizeof sn);
  snprintf(snLine, sizeof snLine, "S/N  %s", sn);
  ui::put(ui::FNT_TEXTB, 0, 150, ui::W, 20, snLine, board::settings().unitSerial ? ui::FG : ui::WARN, ui::AL_CENTER, ui::BG);
#if defined(HART_DIAG48)
  const char *version = "HART diagnostics  v" FW_NUMBER;
#elif defined(HART_LONG_LOOPBACK)
  const char *version = "HART long loopback  v" FW_NUMBER;
#elif defined(HART_HW_UART)
  const char *version = "HART board  HW UART  v" FW_NUMBER;
#elif defined(HART_BOARD)
  const char *version = "HART board   ST7789   v" FW_NUMBER;
#elif defined(TFT_ON_J6)
  const char *version = "v" FW_NUMBER "   Display J6";
#else
  const char *version = "v" FW_NUMBER "   Display J7";
#endif
  ui::put(ui::FNT_TEXT, 0, 174, ui::W, 20, version, ui::DIM, ui::AL_CENTER, ui::BG);
  ui::put(ui::FNT_TEXT, 0, ui::STATUS_Y, ui::W, ui::INFO_Y - 1 - ui::STATUS_Y,
          "Built " FW_BUILD_STAMP, ui::LIGHT_ORANGE, ui::AL_CENTER, ui::BG);
}

// ---- tumbling flow meters: an insertion meter (housing with a window on a long probe) thrown across the splash.
// Drawn from rotated polygons, no image data.
struct Fly { float x0, y0, vx, vy, a0, w, size; uint16_t colour; float t0; };
static const Fly FLY[] = {                          // thrown up from the bottom edge, up to the top of the screen, then down
  {  -30, 205,  175, -480,  0.0f,  7.0f, 40, 0xFE60, 0.00f },
  {  350, 212, -150, -480,  1.0f, -6.0f, 34, 0xFE60, 0.25f },
  {  -20, 222,  120, -480,  2.0f,  5.0f, 46, 0xFE60, 0.50f },
  {  340, 195, -115, -480,  3.0f, -8.0f, 30, 0xFE60, 0.75f },
  {  -30, 232,  150, -480,  4.0f,  6.5f, 38, 0xFE60, 1.00f },
  {  330, 218, -135, -480,  5.0f, -5.5f, 36, 0xFE60, 1.20f },
};
constexpr float GRAV = 520.0f;                       // px / s^2

static void meterRect(float cx, float cy, float s, float ca, float sa,
                      float x0, float y0, float x1, float y1, uint16_t colour) {
  float lx[4] = { x0, x1, x1, x0 }, ly[4] = { y0, y0, y1, y1 }, px[4], py[4];
  for (int i = 0; i < 4; i++) {                      // local -> rotated -> screen
    px[i] = cx + (lx[i] * ca - ly[i] * sa) * s;
    py[i] = cy + (lx[i] * sa + ly[i] * ca) * s;
  }
  ui::tft.fillTriangle(px[0], py[0], px[1], py[1], px[2], py[2], colour);
  ui::tft.fillTriangle(px[0], py[0], px[2], py[2], px[3], py[3], colour);
}

static void drawMeter(float cx, float cy, float s, float ang, uint16_t colour) {
  float ca = cosf(ang), sa = sinf(ang);
  meterRect(cx, cy, s, ca, sa, -0.09f, -0.25f,  0.09f, 1.00f, 0xC618);   // probe
  meterRect(cx, cy, s, ca, sa, -0.22f, -0.32f,  0.22f, -0.20f, 0x7BEF);  // flange
  // round transmitter housing: a disc of radius 0.36 centred at local (0, -0.645), turned with the meter
  const float hx = cx + (0.0f * ca - (-0.645f) * sa) * s, hy = cy + (0.0f * sa + (-0.645f) * ca) * s;
  ui::tft.fillCircle((int16_t)lroundf(hx), (int16_t)lroundf(hy), (int16_t)lroundf(0.36f * s), colour);
  meterRect(cx, cy, s, ca, sa, -0.22f, -0.84f,  0.22f, -0.52f, 0x0000);  // window frame
  meterRect(cx, cy, s, ca, sa, -0.18f, -0.80f,  0.18f, -0.56f, 0x07E0);  // green display
  meterRect(cx, cy, s, ca, sa, -0.07f, -1.08f,  0.07f, -0.97f, 0x7BEF);  // cable gland
}

static void splashFrame(float t) {
  static bool first = true;
  static bool had[6] = {};                          // last frame's meter boxes, to erase them
  static int16_t bx[6], by[6], bw[6], bh[6];
  if (first) { ui::clear(); first = false; }        // the only full-screen clear
  for (int i = 0; i < 6; i++) if (had[i]) { ui::tft.fillRect(bx[i], by[i], bw[i], bh[i], ui::BG); had[i] = false; }
  splash();                                         // static scene: redraws the same pixels, so nothing changed is sent
  ui::info();                                       // the clock line under the meters: erased with their boxes, so drawn again every frame
  int n = 0;
  for (const Fly &f : FLY) {
    float u = t - f.t0;
    if (u < 0) { n++; continue; }
    float x = f.x0 + f.vx * u, y = f.y0 + f.vy * u + 0.5f * GRAV * u * u;
    if (x < -70 || x > ui::W + 70 || y > ui::H + 70) { n++; continue; }
    drawMeter(x, y, f.size, f.a0 + f.w * u, f.colour);
    // the meter fits in a box about 1.3 x its size around its centre
    int16_t r = (int16_t)(f.size * 1.3f);
    bx[n] = (int16_t)x - r; by[n] = (int16_t)y - r; bw[n] = 2 * r; bh[n] = 2 * r;
    had[n] = true; n++;
  }
  splashIdentity();
  ui::info();
}

// Runs until the knob turns or a button is pressed. The two start-up chirps play at the start; the meters keep
// tumbling (the throws repeat every 3.6 s) and the LED keeps its rainbow. The event that ends it is used up here,
// so it does not also act in the app.
static void splashAnimate() {
  uint32_t t0 = millis();
  bool c1 = false, c2 = false;
  for (;;) {
    uint32_t ms = millis() - t0;
    if (!c1) { board::beep(480, 160); c1 = true; }
    if (!c2 && ms >= 240) { board::beep(480, 160); c2 = true; }
    splashFrame(fmodf(ms / 1000.0f, 3.6f));
    static uint8_t sec = 0xFF;
    if (board::now().s != sec) { sec = board::now().s; ui::info(); }   // the clock keeps running
    board::rainbow(ms);
    ui::flushAll();
    board::service();
    yield();                                  // TinyUSB: the PC can enumerate the board while the title shows
    bool moved = false;
    while (board::nextEvent().type != board::EV_NONE) moved = true;
    if (ms > 500 && (moved || board::knobDown() || board::panelDown())) break;
  }
  board::led(board::col::OFF);
  while (board::knobDown() || board::panelDown()) { board::service(); while (board::nextEvent().type != board::EV_NONE) {} delay(5); }   // let the button come up
  // and drop its release.  Turned away with the knob: wait until it is still, or the rest of that turn ticks through the menu.
  for (uint32_t still = millis(); millis() - still < 200; delay(2)) {
    board::service(); yield();
    while (board::nextEvent().type != board::EV_NONE) still = millis();
  }
  ui::flushAll();
}

// Update entry without opening the case: hold the knob push while the unit powers up. The bootloader (uf2-samdx1) stays in
// FCIBOOT when this flag word is at the top of RAM at reset (the same word the Arduino core's reset writes; the core's own
// 1200-baud trigger is blocked, see no_autoreset.cpp). Nothing is drawn or beeped: the only sign is the FCIBOOT drive.
static void bootloaderIfKnobHeld() {
  if (digitalRead(PIN_ENC_SW) != LOW) return;                 // knob push is active low (board pull-up R18)
  delay(250);                                                 // held, not a bounce or a brush
  if (digitalRead(PIN_ENC_SW) != LOW) return;
  *(volatile uint32_t *)(HSRAM_ADDR + HSRAM_SIZE - 4) = 0xf01669efUL;   // DOUBLE_TAP_MAGIC, must match the bootloader
  NVIC_SystemReset();
  while (true) {}
}

void setup() {
  board::begin();
  bootloaderIfKnobHeld();
  usb_drive::begin();             // the read-only drive with the saved dumps (USB serial stays as it was)
  Serial.begin(115200);           // USB CDC (the FS10 bridge uses it as the PC port)
  ui::begin();
  for (uint8_t i = 0; i < N_PRODUCTS; i++) names[i] = PRODUCTS[i]->name;
  splashAnimate();                            // stays on the title until the knob or a button moves

#ifdef HART_BOARD
  menu.selected = 0; start(0); return; // dedicated bench unit always opens HART
#else
  // 2026-12-02: every start-up opens the product menu, with the cursor on the product used last, so the
  // technician always chooses (and an FS10 starts in bench hookup by choice). Exception: the function generator
  // (Bio Res units) still starts straight into itself, since those units have no product menu in normal use.
  uint8_t p = board::settings().product;
  for (uint8_t i = 0; i < N_PRODUCTS; ++i) {
    if (PRODUCT_IDS[i] == p && i != SERVICE_INDEX) {
      menu.selected = i; menu.top = i > 4 ? i - 4 : 0;          // five rows show at a time (ui.cpp)
      if (PRODUCTS[i] == &appGenerator) { start(i); return; }
      break;
    }
  }
  showMenu();
#endif
}

void loop() {
  board::service();

  // Hidden developer exit; normal panel operation remains output ON/OFF.
  static bool developerHold = false;
  static uint32_t developerSince = 0;
  if (active == &appGenerator && board::knobDown() && board::panelDown()) {
    if (!developerHold) { developerHold = true; developerSince = millis(); }
    if ((uint32_t)(millis() - developerSince) >= 5000) {
      stop(); // ramps out audio before opening the product menu
      board::beep(900, 60);
      showMenu();
      developerHold = false;
    }
  } else developerHold = false;

  board::Event e;
  bool handled = false;                        // an event redrew the screen: send the whole change at once (below)
  while ((e = board::nextEvent()).type != board::EV_NONE) {
    handled = true;
    // Generator owns normal controls; only the five-second hold above exits.
    if (active == &appGenerator) { active->input(e); continue; }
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
    if (e.type == board::EV_TURN) { if (ui::menuTurn(menu, e.clicks)) board::beep(2400, 3); }
    else if (e.type == board::EV_PRESS) {      // (the panel button is "up": nothing above this menu)
      board::beep(1500, 40);
      start(menu.selected);
    }
  }

  if (openRequest != 0xFF) {
    uint8_t id = openRequest; openRequest = 0xFF;
    for (uint8_t i = 0; i < N_PRODUCTS; i++) if (PRODUCT_IDS[i] == id) { stop(); menu.selected = i; start(i); break; }
  }

  if (active) active->loop();
  else fetch_proto::service();                // product menu: a PC can still list and fetch the saved dumps

  board::Time t = board::now();
  if (t.s != lastSecond) { lastSecond = t.s; ui::info(); }
  // 2026-11-19 (user: tearing in the menus): after a knob / button event, send every changed band in this pass
  // (a full screen is about 50 ms by DMA) instead of 8 bands per pass, so a new view does not arrive in strips
  // over several loop passes. Background updates (live values, clock) still go 8 bands per pass.
  if (handled) ui::flushAll(); else ui::flush();
}
