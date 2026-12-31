// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Landscape HART browser, live against a real meter.
//
// The controller is a HART master: it finds the device with command 0, adopts
// its unique address, then polls command 3 once a second for the dynamic
// variables.  Values the device has not sent are shown as "--" rather than
// guessed, and an engineering unit we cannot name is shown as its raw code --
// a wrong unit on a flow reading is worse than no unit.
//
// The ST100 profile is a label, not a detected identity; what the meter
// actually reports is read from the wire.
#include "app.h"
#include "ui.h"
#include "hart_cmd.h"
#include "hart_profile.h"
#include "hart_uart.h"
#ifdef HART_COMPARE_TEST
#include "hart_compare_test.h"
#endif
#ifdef HART_CMD0_TEST
#include "hart_cmd0_test.h"
#endif
#ifdef HART_DIAG48
#include "hart_diag48.h"
#endif
#ifdef HART_LONG_LOOPBACK
#include "hart_loopback.h"
#endif
#include <stdio.h>
#include <string.h>

namespace {

namespace C = hart::cmd;
namespace F = hart::frame;
namespace P = hart::profile;

constexpr uint16_t GOLD = 0xFFE0, NAVY = 0x018B;
// Matched from what the meter reports on connect; nullptr means we do not know
// this model, which is a working state, not an error -- the universal commands
// still give tag, PV, loop current, status and diagnostics.
const P::Profile *prof = nullptr;
enum Screen { HOME, INFO, PROCESS, DIAGNOSTICS,
#ifdef HART_BOARD
MODEM,
#endif
CONFIG, TOTAL, CALIBRATION, COMMANDS, PROFILES, CONFIG_DETAIL };
Screen screen = HOME;
const char *const homeItems[] = {"Device information", "Process variables", "Diagnostics",
#ifdef HART_BOARD
"Modem / UART",
#endif
"Configuration", "Totalizer", "Loop test / calibration", "HART commands", "Device profile"};
const char *const configItems[] = {"Basic setup", "Units / plenum", "PV assignment", "Output channels", "Write protection"};
const char *const commandItems[] = {"Read device identity", "Read process data", "Read device status"};
uint8_t homeSelection = 0, configSelection = 0;
constexpr uint8_t HOME_COUNT = sizeof homeItems / sizeof homeItems[0];
ui::Menu menu = {homeItems, HOME_COUNT, 0, 0, false, GOLD};

// ---------------------------------------------------------------- live state
enum Task : uint8_t { T_NONE, T_TAG, T_DYN };
Task task = T_NONE;
uint32_t nextPollMs = 0, nextConnectMs = 0;
bool haveTag = false, haveDyn = false;
C::TagInfo tagInfo{};
C::Dynamic dyn{};
uint8_t devStatus = 0, respCode = 0;

constexpr uint32_t POLL_MS = 1000;        // one command 3 per second is plenty on a bench
constexpr uint32_t RETRY_MS = 3000;       // keep looking: a meter may be plugged in at any time

bool online() { return C::connection() == C::ONLINE; }

// ---------------------------------------------------------------- formatting
char scratch[24];

const char *fmtF(float v, uint8_t decimals = 2, const char *unit = nullptr) {
  if (unit && *unit) snprintf(scratch, sizeof scratch, "%.*f %s", decimals, (double)v, unit);
  else               snprintf(scratch, sizeof scratch, "%.*f", decimals, (double)v);
  return scratch;
}

// One of the four dynamic variables, with its unit, or "--" if the device did
// not send that many.
const char *fmtVar(uint8_t i) {
  if (!haveDyn || i >= dyn.count) return "--";
  char u[12];
  P::unitLabel(prof, dyn.unit[i], u, sizeof u);
  snprintf(scratch, sizeof scratch, "%.2f %s", (double)dyn.value[i], u);
  return scratch;
}

// The header must not claim a model. Before the device answers we say only
// "HART"; afterwards we show the tag the device itself reported, which is read
// from the wire rather than assumed. No identity matching is performed anywhere.
char titleBuf[22];
const char *headerTitle() {
  if (haveTag && tagInfo.tag[0]) { snprintf(titleBuf, sizeof titleBuf, "HART  %s", tagInfo.tag); return titleBuf; }
  return "HART";
}

const char *modeTag() {
  switch (C::connection()) {
    case C::ONLINE:        return "ONLINE";
    case C::SEARCHING:     return "SEARCH";
    case C::SEARCH_FAILED: return "NO DEV";
    default:               return "OFFLINE";
  }
}
uint16_t modeColour() {
  switch (C::connection()) {
    case C::ONLINE:        return ui::OK;
    case C::SEARCHING:     return ui::STATUS_COL;
    default:               return ui::WARN;
  }
}

// ---------------------------------------------------------------- drawing
void frame(const char *title) {
  ui::clear();
  ui::header(headerTitle(), modeTag(), modeColour(), NAVY);
  ui::put(ui::FNT_TEXTB, 8, 30, 304, 24, title, GOLD);
  ui::tft.drawFastHLine(8, 56, 304, ui::DIM);
  ui::status(online() ? "Red: back   Polling the meter" : "Red: back   Looking for a meter");
}
void row(uint8_t i, const char *label, const char *value, uint16_t color = ui::FG) {
  int16_t y = 61 + i * 27;
  ui::put(ui::FNT_TEXT, 9, y, 157, 25, label, ui::FG);
  ui::put(ui::FNT_TEXTB, 168, y, 143, 25, value, color, ui::AL_RIGHT);
}
// Repaint one value cell only, so a 1 Hz refresh does not flicker the screen.
void value(uint8_t i, const char *v, uint16_t color = ui::FG) {
  int16_t y = 61 + i * 27;
  ui::put(ui::FNT_TEXTB, 168, y, 143, 25, v, color, ui::AL_RIGHT, ui::BG);
}
void note(const char *text) { ui::put(ui::FNT_TEXT, 8, 174, 304, 28, text, ui::WARN, ui::AL_CENTER, ui::BG); }
#ifdef HART_COMPARE_TEST
void drawCompareTest(bool full) {
  const auto s = hart_compare_test::progress();
  if (full) { ui::clear(); ui::header("HART", "READ ONLY", ui::WARN, NAVY);
    ui::put(ui::FNT_TEXTB, 8, 30, 304, 24, "Compare HART commands", GOLD); }
  const auto cell = [full](uint8_t i, const char *label, const char *v, uint16_t color = ui::FG) {
    if (full) row(i, label, v, color); else value(i, v, color);
  };
  snprintf(scratch, sizeof scratch, "%u / %u", (unsigned)s.round, (unsigned)hart_compare_test::ROUNDS); cell(0, "Rounds completed", scratch);
  snprintf(scratch, sizeof scratch, "%lu", (unsigned long)s.sent); cell(1, "Requests sent", scratch);
  snprintf(scratch, sizeof scratch, "%lu / %lu", (unsigned long)s.ok, (unsigned long)s.completed); cell(2, "OK / completed", scratch);
  snprintf(scratch, sizeof scratch, "%u", (unsigned)s.command); cell(3, "Current command", s.done ? "Done" : scratch, s.done ? ui::OK : ui::FG);
  note(s.done ? "Comparison complete" : "Testing 12 read commands");
  if (full) ui::status("Read only; DUPLEX A");
}
#endif
#ifdef HART_CMD0_TEST
void drawCmd0Test() {
  const auto s = hart_cmd0_test::status();
  ui::clear(); ui::header("HART", "READ ONLY", ui::WARN, NAVY);
  ui::put(ui::FNT_TEXTB, 8, 30, 304, 24, "Command 0 repeat test", GOLD);
  snprintf(scratch, sizeof scratch, "%lu", (unsigned long)s.sent); row(0, "Sent", scratch);
  snprintf(scratch, sizeof scratch, "%lu", (unsigned long)s.successes); row(1, "Valid replies", scratch);
  snprintf(scratch, sizeof scratch, "%lu", (unsigned long)s.timeouts); row(2, "Timeouts", scratch);
  snprintf(scratch, sizeof scratch, "%lu", (unsigned long)s.errors); row(3, "Other errors", scratch);
  if (s.lastError == F::REMOTE_COMM_ERROR) {
    snprintf(scratch, sizeof scratch, "Comm error %02X / %02X", s.lastCommand, s.lastResponse);
    note(scratch);
  } else if (s.lastError == F::UNEXPECTED_REPLY) {
    snprintf(scratch, sizeof scratch, "Unexpected reply cmd %02X", s.lastCommand);
    note(scratch);
  } else note("Address 0; 5 preambles");
  ui::status("Read only; DUPLEX A");
}
#endif
#ifdef HART_DIAG48
void drawDiag48() {
  const auto s = hart_diag48::status();
  ui::clear(); ui::header("HART", "READ ONLY", ui::WARN, NAVY);
  ui::put(ui::FNT_TEXTB, 8, 30, 304, 24, "Read device diagnostics", GOLD);
  snprintf(scratch, sizeof scratch, "%lu", (unsigned long)s.sent); row(0, "Requests", scratch);
  snprintf(scratch, sizeof scratch, "%lu", (unsigned long)s.timeouts); row(1, "Timeouts", scratch);
  snprintf(scratch, sizeof scratch, "%lu", (unsigned long)s.errors); row(2, "Other errors", scratch);
  snprintf(scratch, sizeof scratch, "%s", s.successes ? "RECEIVED" : "Waiting"); row(3, "Command 48", scratch, s.successes ? ui::OK : ui::FG);
  if (s.successes) note("Diagnostic reply captured");
  else if (s.lastError == F::REMOTE_COMM_ERROR) {
    snprintf(scratch, sizeof scratch, "Comm error: %02X / %02X", s.errorCommand, s.errorResponse);
    note(scratch);
  } else if (s.lastError == F::UNEXPECTED_REPLY) {
    snprintf(scratch, sizeof scratch, "Unexpected reply: cmd %02X", s.errorCommand);
    note(scratch);
  } else note("Waiting for meter response");
  ui::status("Read only; DUPLEX A");
}
#endif
#ifdef HART_LONG_LOOPBACK
void drawLongLoopback() {
  const auto s = hart_loopback::stats();
  ui::clear();
  ui::header("HART", "SELF-TEST", ui::WARN, NAVY);
  ui::put(ui::FNT_TEXTB, 8, 30, 304, 24, "Long request loopback", GOLD);
  snprintf(scratch, sizeof scratch, "%lu / %lu", (unsigned long)s.shortMatched, (unsigned long)s.longMatched);
  row(0, "Matches S / L", scratch, ui::OK);
  snprintf(scratch, sizeof scratch, "%lu / %lu", (unsigned long)s.shortNoEcho, (unsigned long)s.longNoEcho);
  row(1, "No echo S / L", scratch, s.noEcho ? ui::WARN : ui::FG);
  snprintf(scratch, sizeof scratch, "%lu / %lu", (unsigned long)s.shortMismatch, (unsigned long)s.longMismatch);
  row(2, "Wrong bytes S / L", scratch, s.mismatch ? ui::WARN : ui::FG);
  snprintf(scratch, sizeof scratch, "%lu", (unsigned long)s.uartError);
  row(3, "UART error packets", scratch, s.uartError ? ui::WARN : ui::FG);
  note("Short 10 bytes / Long 29 bytes");
  ui::status("Local modem test: DUPLEX B");
}
#endif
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
  ui::header(headerTitle(), modeTag(), modeColour(), NAVY);
  menu = {items, count, selected, (uint8_t)(selected > 4 ? selected - 4 : 0), false, GOLD};
  drawMenu();
  ui::status("Turn: choose  Push: open  Red: back");
}

const char *idTag()  { return haveTag && tagInfo.tag[0] ? tagInfo.tag : "--"; }
const char *idDesc() { return haveTag && tagInfo.descriptor[0] ? tagInfo.descriptor : "--"; }

#ifdef HART_BOARD
void drawCarrier(bool full) {
  const bool detected = hart::carrier();
  const char *label = detected ? "HIGH" : "low";
  if (full) {
    ui::tft.fillRect(0, 142, 320, 27, ui::BG);
    row(3, "Carrier detect CD", label, detected ? ui::OK : ui::DIM);
  }
  else value(3, label, detected ? ui::OK : ui::DIM);
  snprintf(scratch, sizeof scratch, "Addr %u   CD bursts %lu", (unsigned)C::pollAddress(), (unsigned long)hart::carrierCount());
  note(scratch);
}
#endif

void drawResponseStatus() {
  ui::tft.fillRect(8, 61 + 2 * 27, 304, 25, ui::BG);
  if (C::status() == C::FAILED && C::error() == F::REMOTE_COMM_ERROR) {
    snprintf(scratch, sizeof scratch, "0x%02X", C::reply().respCode);
    row(2, "Comm error code", scratch, ui::WARN);
  } else if (C::status() == C::FAILED && C::error() == F::UNEXPECTED_REPLY) {
    snprintf(scratch, sizeof scratch, "cmd 0x%02X", C::reply().cmd);
    row(2, "Unexpected reply", scratch, ui::WARN);
  } else {
    snprintf(scratch, sizeof scratch, "0x%02X", respCode);
    row(2, "Response code", scratch, respCode ? ui::WARN : ui::OK);
  }
}

#ifdef HART_BOARD
uint8_t modemPage = 0;
void drawModem(bool full) {
  static const char *titles[] = {"Modem signals (1/3)", "MCU UART counts (2/3)", "HART replies (3/3)"};
  if (full) frame(titles[modemPage]);
  const auto pins = hart::modemSignals();
  const auto uart = hart::stats();
  const auto link = F::stats();
  const auto cell = [full](uint8_t i, const char *label, const char *v, uint16_t col = ui::FG) {
    if (full) row(i, label, v, col); else value(i, v, col);
  };
  const auto count = [&](uint8_t i, const char *label, uint32_t n) {
    snprintf(scratch, sizeof scratch, "%lu", (unsigned long)n); cell(i, label, scratch);
  };
  if (modemPage == 0) {
    cell(0, "CD (modem out)", pins.cdHigh ? "HIGH" : "low", pins.cdHigh ? ui::OK : ui::DIM);
    cell(1, "RXD (modem out)", pins.rxdHigh ? "HIGH" : "low");
    cell(2, "TXD command", pins.txdHigh ? "HIGH" : "low");
    cell(3, "RTS command", pins.rtsLow ? "LOW: transmit" : "HIGH: receive", pins.rtsLow ? ui::WARN : ui::OK);
    char activity[48];
    snprintf(activity, sizeof activity, "CD bursts %lu / RX edges %lu", (unsigned long)hart::carrierCount(), (unsigned long)pins.rxEdges);
    note(activity);
  } else if (modemPage == 1) {
    count(0, "MCU TX bytes", uart.txBytes); count(1, "MCU RX bytes", uart.rxBytes);
    snprintf(scratch, sizeof scratch, "%lu / %lu", (unsigned long)uart.parity, (unsigned long)uart.framing); cell(2, "Parity / frame err", scratch);
    snprintf(scratch, sizeof scratch, "%lu / %lu", (unsigned long)uart.lost, (unsigned long)uart.falseStart); cell(3, "Lost / false start", scratch);
    note("TX count does not prove a reply.");
  } else {
    count(0, "Requests sent", link.sent); count(1, "Valid replies", link.replies);
    count(2, "Reply timeouts", link.timeouts);
    snprintf(scratch, sizeof scratch, "%lu / %lu", (unsigned long)link.checksum, (unsigned long)link.framing); cell(3, "Checksum / frame", scratch);
    note("Valid reply: full link confirmed.");
  }
  ui::status("Turn / push: page   Panel: back");
}
#endif

void draw() {
  const F::Identity &id = C::identity();
  switch (screen) {
    case HOME: list(homeItems, HOME_COUNT, homeSelection); break;
    case INFO:
      frame("Device information");
      if (id.valid) {
        row(0, "Model", prof ? prof->model : "Unknown", prof ? ui::OK : ui::WARN);
        row(1, "Tag", idTag());
        snprintf(scratch, sizeof scratch, "%02X%02X%02X", id.deviceId[0], id.deviceId[1], id.deviceId[2]);
        row(2, "Device ID", scratch);
        snprintf(scratch, sizeof scratch, "%u / %u / %u", (unsigned)id.universalRev, (unsigned)id.deviceRev, (unsigned)id.softwareRev);
        row(3, "Rev univ/dev/sw", scratch);
      } else {
        row(0,"Model","--"); row(1,"Tag","--");
        row(2,"Device ID","--"); row(3,"Rev univ/dev/sw","--");
        note("Identity has not been read");
      }
      break;
    case PROCESS:
      frame("Process variables");
      row(0,"Flow (PV)", fmtVar(0), ui::STATUS_COL);
      row(1,"Temp (SV)", fmtVar(1), ui::OK);
      row(2,"Third (TV)", fmtVar(2), GOLD);
      row(3,"Loop current", haveDyn ? fmtF(dyn.mA, 2, "mA") : "--", ui::STATUS_COL);
      if (!online()) note("Waiting for HART connection");
      break;
    case DIAGNOSTICS:
      frame("Diagnostics");
      row(0,"Connection", modeTag(), modeColour());
      if (online()) {
        snprintf(scratch, sizeof scratch, "0x%02X", devStatus);
        row(1,"Device status", scratch, devStatus ? ui::WARN : ui::OK);
        drawResponseStatus();
        snprintf(scratch, sizeof scratch, "%u", (unsigned)C::pollAddress());
        row(3,"Polling address", scratch);
      } else {
        row(1,"Device status","Unknown"); row(2,"Response code","Unknown");
        snprintf(scratch, sizeof scratch, "scanning %u", (unsigned)C::pollAddress());
        row(3,"Polling address", C::scanning() ? scratch : "--");
        note("No status received");
      }
#ifdef HART_BOARD
      drawCarrier(true);
#endif
      break;
#ifdef HART_BOARD
    case MODEM: drawModem(true); break;
#endif
    case CONFIG: list(configItems, 5, configSelection); break;
    case CONFIG_DETAIL:
      frame(configItems[configSelection]);
      if (configSelection == 0) {
        row(0,"Tag", idTag()); row(1,"Descriptor", idDesc());
        if (haveTag) { snprintf(scratch, sizeof scratch, "%02u-%02u-%u", tagInfo.day, tagInfo.month, tagInfo.year); row(2,"Date", scratch); }
        else row(2,"Date","--");
        row(3,"Message","--");
      } else if (configSelection == 1) {
        char u[12];
        for (uint8_t i = 0; i < 3; ++i) {
          static const char *names[] = {"PV units", "SV units", "TV units"};
          if (haveDyn && i < dyn.count) { P::unitLabel(prof, dyn.unit[i], u, sizeof u); row(i, names[i], u); }
          else row(i, names[i], "--");
        }
        row(3,"Plenum","--");
      } else if (configSelection == 2) {
        row(0,"Primary variable", fmtVar(0));
        if (haveDyn && dyn.count) { char u[12]; P::unitLabel(prof, dyn.unit[0], u, sizeof u); row(1,"Variable units", u); }
        else row(1,"Variable units","--");
      } else if (configSelection == 3) {
        row(0,"Channel 1","--"); row(1,"Channel 2","--"); row(2,"Channel 3","--");
      } else row(0,"Write protection","Unknown");
      if (!online()) note("Offline - editing unavailable");
      break;
    case TOTAL:
      frame("Totalizer"); row(0,"Total","--",ui::STATUS_COL); row(1,"Units","--");
      row(2,"Enabled","Unknown"); note("Needs ST100 device-specific commands"); break;
    case CALIBRATION:
      frame("Loop test / calibration");
      row(0,"Loop current", haveDyn ? fmtF(dyn.mA, 2, "mA") : "--", ui::STATUS_COL);
      row(1,"Carrier (bench)", hart::carrierHeld() ? "ON" : "off",
          hart::carrierHeld() ? ui::BAD : ui::DIM);
      row(2,"DAC trim","Unavailable",ui::DIM);
      row(3,"Sensor calibration","Unavailable",ui::DIM);
      if (hart::carrierHeld()) note("Steady 1200 Hz tone - polling stopped");
      else if (!online()) note("Requires an active HART connection");
      ui::status("Push: carrier on/off   Red: back");
      break;
    case COMMANDS:
      frame("HART commands");
      for(uint8_t i=0;i<3;++i) ui::put(ui::FNT_TEXT,10,63+i*32,300,28,commandItems[i], online() ? ui::FG : ui::DIM);
      if (!online()) note("Offline - commands unavailable");
      break;
    case PROFILES:
      frame("Device profile");
      row(0,"Detected", prof ? prof->model : (id.valid ? "Unknown model" : "--"), prof ? ui::OK : ui::WARN);
      if (id.valid) {
        snprintf(scratch, sizeof scratch, "%u / %u / %u",
                 (unsigned)id.manufacturer, (unsigned)id.deviceType, (unsigned)id.deviceRev);
        row(1,"Mfr/type/rev", scratch);
      } else row(1,"Device reports","--");
      snprintf(scratch, sizeof scratch, "%u", (unsigned)P::count());
      row(2,"Profiles loaded", scratch);
      if (id.valid && !prof) note("Universal commands only");
      break;
  }
}

// Repaint only what changes while polling, so the screen does not flicker.
void refresh() {
  ui::header(headerTitle(), modeTag(), modeColour(), NAVY);
  switch (screen) {
    case PROCESS:
      value(0, fmtVar(0), ui::STATUS_COL);
      value(1, fmtVar(1), ui::OK);
      value(2, fmtVar(2), GOLD);
      value(3, haveDyn ? fmtF(dyn.mA, 2, "mA") : "--", ui::STATUS_COL);
      break;
    case CALIBRATION:
      value(0, haveDyn ? fmtF(dyn.mA, 2, "mA") : "--", ui::STATUS_COL);
      break;
    case DIAGNOSTICS:
      value(0, modeTag(), modeColour());
      if (online()) {
        snprintf(scratch, sizeof scratch, "0x%02X", devStatus); value(1, scratch, devStatus ? ui::WARN : ui::OK);
        drawResponseStatus();
      }
#ifdef HART_BOARD
      drawCarrier(false);
#endif
      break;
#ifdef HART_BOARD
    case MODEM: drawModem(false); break;
#endif
    default:
      draw();                 // identity and tag screens change rarely; a full redraw is fine
      break;
  }
}

void enter() {
#ifdef HART_COMPARE_TEST
  screen = HOME; hart_compare_test::begin(); drawCompareTest(true); return;
#endif
#ifdef HART_CMD0_TEST
  screen = HOME; hart_cmd0_test::begin(); drawCmd0Test(); return;
#endif
#ifdef HART_DIAG48
  screen = HOME; hart_diag48::begin(); drawDiag48(); return;
#endif
#ifdef HART_LONG_LOOPBACK
  screen = HOME;
  hart_loopback::begin();
  drawLongLoopback();
  return;
#endif
  screen = HOME; homeSelection = configSelection = 0;
#ifdef HART_BOARD
  modemPage = 0;
#endif
#ifdef TFT_ON_J6
  // 2026-11-26: J6 build (env fci_uc_tft_j6). This unit's display is cabled to J6, the HART modem port.
  ui::clear();
  ui::header("HART", "", 0);
  ui::put(ui::FNT_BOLD, 12, 40, 296, 26, "HART not available", ui::WARN, ui::AL_CENTER, ui::BG);
  ui::put(ui::FNT_TEXT, 12, 80, 296, 18, "on this unit.", ui::FG, ui::AL_CENTER, ui::BG);
  ui::put(ui::FNT_TEXT, 12, 112, 296, 18, "The HART port (J6) has been", ui::DIM, ui::AL_CENTER, ui::BG);
  ui::put(ui::FNT_TEXT, 12, 130, 296, 18, "rerouted to the display.", ui::DIM, ui::AL_CENTER, ui::BG);
  ui::status("Panel: products");
  return;
#endif
  task = T_NONE; haveTag = haveDyn = false; prof = nullptr;
  devStatus = respCode = 0;
  C::begin(F::MASTER_SECONDARY);          // secondary master: a DCS on the loop stays primary
  nextConnectMs = millis();
  nextPollMs = 0;
  draw();
}

void leave() {
#ifdef HART_COMPARE_TEST
  hart_compare_test::end(); return;
#endif
#ifdef HART_CMD0_TEST
  hart_cmd0_test::end(); return;
#endif
#ifdef HART_DIAG48
  hart_diag48::end(); return;
#endif
#ifdef HART_LONG_LOOPBACK
  hart_loopback::end();
  return;
#endif
#ifdef TFT_ON_J6
  return;                                 // J6 build: no HART
#endif
  C::end();                               // releases TC1 and the three modem pins
  task = T_NONE; haveTag = haveDyn = false; prof = nullptr;
}

void run() {
#ifdef HART_COMPARE_TEST
  hart_compare_test::service();
  static uint32_t lastCompareDraw = 0;
  if (millis() - lastCompareDraw >= 1000) { lastCompareDraw = millis(); drawCompareTest(false); }
  return;
#endif
#ifdef HART_CMD0_TEST
  hart_cmd0_test::service();
  static uint32_t lastCmd0Draw = 0;
  if (millis() - lastCmd0Draw >= 1000) { lastCmd0Draw = millis(); drawCmd0Test(); }
  return;
#endif
#ifdef HART_DIAG48
  hart_diag48::service();
  static uint32_t lastDiagDraw = 0;
  if (millis() - lastDiagDraw >= 1000) { lastDiagDraw = millis(); drawDiag48(); }
  return;
#endif
#ifdef HART_LONG_LOOPBACK
  hart_loopback::service();
  static uint32_t lastLoopbackDraw = 0;
  if (millis() - lastLoopbackDraw >= 500) { lastLoopbackDraw = millis(); drawLongLoopback(); }
  return;
#endif
#ifdef TFT_ON_J6
  return;                                 // J6 build: no HART
#endif
#ifdef HART_BOARD
  static uint32_t lastCdDraw = 0;
  if (screen == DIAGNOSTICS && millis() - lastCdDraw >= 100) {
    lastCdDraw = millis(); drawCarrier(false);
  } else if (screen == MODEM && millis() - lastCdDraw >= 100) {
    lastCdDraw = millis(); drawModem(false);
  }
#endif
  if (hart::carrierHeld()) return;            // the line is ours for probing; transmit nothing
  C::service();
  uint32_t now = millis();
  C::Status s = C::status();

  if (task != T_NONE && (s == C::DONE || s == C::FAILED)) {
    bool wasOnline = online();
    if (s == C::DONE) {
      const F::Reply &r = C::reply();
      devStatus = r.devStatus; respCode = r.respCode;
      if (task == T_TAG) haveTag = C::readTagInfo(tagInfo);
      if (!prof) prof = P::match(C::identity());        // detected, never chosen
      else if (task == T_DYN) haveDyn = C::readDynamic(dyn);
    } else if (!wasOnline) {
      haveTag = haveDyn = false;
    }
    task = T_NONE;
    refresh();
  }

  if (C::connection() == C::SEARCHING) return;        // command 0 still in flight

  if (!online()) {
    if (haveDyn || haveTag || prof) { haveDyn = haveTag = false; prof = nullptr; refresh(); }
    if ((int32_t)(now - nextConnectMs) >= 0) {
      C::connectScan(0, 15);                          // bench tool: sweep, a meter need not be at address 0
      nextConnectMs = now + RETRY_MS;
      refresh();
    }
    return;
  }

  if (task != T_NONE || C::status() == C::BUSY) return;
  if (!haveTag) { if (C::start(13)) task = T_TAG; return; }      // tag, descriptor, date: once
  if ((int32_t)(now - nextPollMs) >= 0) {
    if (C::start(3)) { task = T_DYN; nextPollMs = now + POLL_MS; }
  }
}

bool atTop() { return screen == HOME; }

void input(board::Event e) {
#ifdef HART_COMPARE_TEST
  (void)e; return;
#endif
#ifdef HART_CMD0_TEST
  (void)e; return;
#endif
#ifdef HART_DIAG48
  (void)e; return;
#endif
#ifdef HART_LONG_LOOPBACK
  (void)e;
  return;
#endif
#ifdef TFT_ON_J6
  (void)e; return;                        // J6 build: only the panel button (handled at the top level) does anything
#endif
  if (e.type == board::EV_PANEL) {
    if (hart::carrierHeld()) hart::holdCarrier(false);     // never walk away leaving it keyed
    screen = screen == CONFIG_DETAIL ? CONFIG : HOME; draw(); return;
  }
  if (screen == CALIBRATION && e.type == board::EV_PRESS) {
    bool on = !hart::carrierHeld();
    hart::holdCarrier(on);
    if (on) C::disconnect();                                // stop hunting while the line is held
    else nextConnectMs = millis();                          // and pick straight back up afterwards
    board::beep(on ? 1800 : 1200, 25);
    draw();
    return;
  }
#ifdef HART_BOARD
  if (screen == MODEM) {
    if (e.type == board::EV_TURN && e.clicks) { modemPage = (modemPage + (e.clicks > 0 ? 1 : 2)) % 3; draw(); }
    else if (e.type == board::EV_PRESS) { modemPage = (modemPage + 1) % 3; draw(); }
    return;
  }
#endif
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
