// Landscape HART browser. No transport or device writes are enabled yet.
// ST100 field groups follow the supplied A67F0101.ddl; the storyboard supplies
// the visual hierarchy. A selected profile is not a detected device identity.
#include "app.h"
#include "ui.h"

namespace {
constexpr uint16_t GOLD = 0xFFE0, NAVY = 0x018B;
struct Profile { const char *name; const char *manufacturer; };
constexpr Profile profiles[] = {{"ST100", "FCI"}};
uint8_t profile = 0;
enum Screen { HOME, INFO, PROCESS, DIAGNOSTICS, CONFIG, TOTAL, CALIBRATION, COMMANDS, PROFILES, CONFIG_DETAIL };
Screen screen = HOME;
const char *const homeItems[] = {"Device information", "Process variables", "Diagnostics", "Configuration", "Totalizer", "Loop test / calibration", "HART commands", "Device profile"};
const char *const configItems[] = {"Basic setup", "Units / plenum", "PV assignment", "Output channels", "Write protection"};
const char *const commandItems[] = {"Read device identity", "Read process data", "Read device status"};
uint8_t homeSelection = 0, configSelection = 0;
ui::Menu menu = {homeItems, 8, 0, 0, false, GOLD};

void frame(const char *title) {
  ui::clear();
  ui::header("HART  ST100", "OFFLINE", ui::WARN, NAVY);
  ui::put(ui::FNT_TEXTB, 8, 30, 304, 24, title, GOLD);
  ui::tft.drawFastHLine(8, 56, 304, ui::DIM);
  ui::status("Red: back   No instrument connected");
}
void row(uint8_t i, const char *label, const char *value, uint16_t color = ui::FG) {
  int16_t y = 61 + i * 27;
  ui::put(ui::FNT_TEXT, 9, y, 157, 25, label, ui::FG);
  ui::put(ui::FNT_TEXTB, 168, y, 143, 25, value, color, ui::AL_RIGHT);
}
void note(const char *text) { ui::put(ui::FNT_TEXT, 8, 174, 304, 28, text, ui::WARN, ui::AL_CENTER); }
void drawMenu() {
  ui::tft.fillRect(0, 27, 320, 178, ui::BG);
  for (uint8_t i = menu.top; i < menu.count && i < menu.top + 5; ++i) {
    int16_t y = 33 + (i - menu.top) * 34;
    bool selected = i == menu.selected;
    ui::tft.fillRoundRect(6, y, 306, 29, 4, selected ? GOLD : ui::PANEL);
    ui::put(ui::FNT_TEXTB, 14, y, 287, 29, menu.items[i], selected ? ui::BG : ui::FG);
  }
  if (menu.top) ui::tft.fillTriangle(314,37,319,37,317,31,GOLD);
  if (menu.top+5 < menu.count) ui::tft.fillTriangle(314,193,319,193,317,199,GOLD);
}
void list(const char *const *items, uint8_t count, uint8_t selected) {
  ui::clear();
  ui::header("HART  ST100", "OFFLINE", ui::WARN, NAVY);
  menu = {items, count, selected, (uint8_t)(selected > 4 ? selected - 4 : 0), false, GOLD};
  drawMenu();
  ui::status("Turn: choose  Push: open  Red: back");
}
void draw() {
  switch (screen) {
    case HOME: list(homeItems, 8, homeSelection); break;
    case INFO:
      frame("Device information"); row(0,"Selected profile",profiles[profile].name,ui::STATUS_COL);
      row(1,"Manufacturer",profiles[profile].manufacturer); row(2,"Tag / device ID","--");
      row(3,"Device revision","--"); note("Identity has not been read"); break;
    case PROCESS:
      frame("Process variables"); row(0,"Flow","--",ui::STATUS_COL);
      row(1,"Temperature","--",ui::OK); row(2,"Pressure","--",GOLD);
      row(3,"Loop current","--",ui::STATUS_COL); note("Waiting for HART connection"); break;
    case DIAGNOSTICS:
      frame("Diagnostics"); row(0,"Connection","Offline",ui::WARN);
      row(1,"Device status","Unknown"); row(2,"Sensor status","Unknown");
      row(3,"Device alarms","Unknown"); note("No status received"); break;
    case CONFIG: list(configItems, 5, configSelection); break;
    case CONFIG_DETAIL:
      frame(configItems[configSelection]);
      if (configSelection == 0) { row(0,"Tag","--"); row(1,"Long tag","--"); row(2,"Descriptor","--"); row(3,"Message","--"); }
      else if (configSelection == 1) { row(0,"Flow units","--"); row(1,"Temperature units","--"); row(2,"Pressure units","--"); row(3,"Plenum","--"); }
      else if (configSelection == 2) { row(0,"Primary variable","--"); row(1,"Variable units","--"); }
      else if (configSelection == 3) { row(0,"Channel 1","--"); row(1,"Channel 2","--"); row(2,"Channel 3","--"); }
      else row(0,"Write protection","Unknown");
      note("Offline - editing unavailable"); break;
    case TOTAL:
      frame("Totalizer"); row(0,"Total","--",ui::STATUS_COL); row(1,"Units","--");
      row(2,"Enabled","Unknown"); note("Offline - reset unavailable"); break;
    case CALIBRATION:
      frame("Loop test / calibration"); row(0,"Loop current","--");
      row(1,"Loop test","Unavailable",ui::DIM); row(2,"DAC trim","Unavailable",ui::DIM);
      row(3,"Sensor calibration","Unavailable",ui::DIM); note("Requires an active HART connection"); break;
    case COMMANDS:
      frame("HART commands");
      for(uint8_t i=0;i<3;++i) ui::put(ui::FNT_TEXT,10,63+i*32,300,28,commandItems[i],ui::DIM);
      note("Offline - commands unavailable"); break;
    case PROFILES:
      frame("Device profile"); row(0,"Selected",profiles[profile].name,ui::STATUS_COL);
      row(1,"Available profiles","1"); note("ST100 menu / offline preview"); break;
  }
}
void enter() { screen = HOME; homeSelection = configSelection = 0; draw(); }
void leave() {} // No UART, modem, loop current or output ownership.
void run() {}
bool atTop() { return screen == HOME; }
void input(board::Event e) {
  if (e.type == board::EV_PANEL) { screen = screen == CONFIG_DETAIL ? CONFIG : HOME; draw(); return; }
  if (screen != HOME && screen != CONFIG) return;
  if (e.type == board::EV_TURN) {
    int selected = (int)menu.selected + e.clicks;
    if (selected < 0) selected = 0;
    if (selected >= menu.count) selected = menu.count - 1;
    menu.selected = selected;
    if (menu.selected < menu.top) menu.top = menu.selected;
    if (menu.selected >= menu.top+5) menu.top = menu.selected-4;
    drawMenu(); board::beep(2400,3);
    if (screen == HOME) homeSelection = menu.selected; else configSelection = menu.selected;
  } else if (e.type == board::EV_PRESS) {
    screen = screen == HOME ? (Screen)(homeSelection+1) : CONFIG_DETAIL;
    draw();
  }
}
}
const App appHart = {"HART", enter, leave, run, input, atTop};
