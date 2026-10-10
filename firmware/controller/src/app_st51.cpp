// ST51 / ST75 meter: FC88 replacement. Talks to the meter's RS-232 service port (Serial1, 9600 8N1).
//
// All protocol work is in st51_session.* (tested on a PC against a simulated meter); this file is the screens:
//   connect   finds the mode: ENTER, else ESC then ENTER for the mode menu; asks before switching to RS-232
//   Live flow         T stream: flow, temperature, totalizer, strip chart with the 4-20 mA range
//   Diagnostics dump  D menu read into RAM, scroll it, push to send the CSV over USB
//   Flow set-up (Z), More commands   a meter-driven dialog: whatever the meter prints is classified (menu / Y-N /
//                     value / passcode / continue) and shown with the matching control. The user supplies every
//                     answer; the controller never answers for them (a passcode is only pre-filled).
//   Meter info        serial, units, line size, 4-20 mA range, read through the command line
// Panel button = up one level.

#include "app.h"
#include "ui.h"
#include "st51_session.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#ifdef FCI_FS10_SIM
namespace fs10sim { extern uint8_t target; }          // bench: send Serial2 traffic to the simulated meter
#endif

namespace {

using namespace st51;

// ---------------------------------------------------------------- serial port for the session
size_t portRead(void *, char *b, size_t max) { size_t n = 0; while (n < max && Serial1.available()) b[n++] = (char)Serial1.read(); return n; }
void portWrite(void *, const char *b, size_t n) { Serial1.write((const uint8_t *)b, n); board::flash(false, false, true, 20); }
uint32_t portNow(void *) { return millis(); }

Session session(Io{ nullptr, portRead, portWrite, portNow });

// ---------------------------------------------------------------- state
enum Screen : uint8_t { SC_CONNECT, SC_MODE_ASK, SC_FAIL, SC_MENU, SC_MORE, SC_INFO, SC_MONITOR, SC_STOPPING,
                        SC_DUMP_RUN, SC_DUMP_VIEW, SC_DIALOG, SC_WARM };
enum DView : uint8_t { DV_WAIT, DV_MENU, DV_YESNO, DV_EDIT, DV_TEXT, DV_ABANDON };

Screen screen = SC_CONNECT;
DView dview = DV_WAIT;
bool rs232Agreed = false;                       // the user agreed to switch to RS-232 this session
bool escSent = false;                           // abandon: ESC sent, reconnect next
uint32_t lastDraw = 0;
bool csvSent = false;

// ---------------------------------------------------------------- full-screen menus (ui::Menu)
const char *const MAIN_ITEMS[] = { "Live flow", "Diagnostics dump", "Flow set-up (Z)", "Meter info", "More commands" };
ui::Menu mMain = { MAIN_ITEMS, 5, 0, 0, true, 0 };

const char *const MORE_ITEMS[] = { "V  Output config", "F  K-factor", "S  Totalizer menu", "W  Totalizer", "N  Warm reset" };
const char MORE_KEYS[] = { 'V', 'F', 'S', 'W', 'N' };
ui::Menu mMore = { MORE_ITEMS, 5, 0, 0, true, 0 };

char optText[MAX_OPTIONS][30];                  // the meter's own numbered menu
const char *optPtr[MAX_OPTIONS];
char optKey[MAX_OPTIONS][3];
ui::Menu mDlg = { optPtr, 0, 0, 0, true, 0 };

// the dump list is drawn straight from the stored entries (no second copy as text)
constexpr uint8_t DUMP_ROWS = 8; constexpr int16_t DUMP_Y = 30, DUMP_RH = 21;
int dumpSel = 0, dumpTop = 0;

// ---------------------------------------------------------------- short choice lists drawn under some text
struct Choices { const char *const *items; uint8_t n, sel; int16_t y0, h; };
Choices ch = { nullptr, 0, 0, 0, 0 };

void drawChoices() {
  for (uint8_t i = 0; i < ch.n; i++) {
    int16_t y = ch.y0 + i * (ch.h + 4); bool on = i == ch.sel;
    ui::tft.fillRoundRect(8, y, 304, ch.h, 5, on ? ui::ACCENT : ui::PANEL);
    ui::label(20, y + (ch.h - 16) / 2, ch.items[i], 2, on ? ui::FG : ui::DIM);
  }
}
void setChoices(const char *const *items, uint8_t n, uint8_t sel, int16_t y0, int16_t h) {
  ch.items = items; ch.n = n; ch.sel = sel; ch.y0 = y0; ch.h = h; drawChoices();
}
bool turnChoices(int16_t delta) {
  int s = ch.sel + (delta > 0 ? 1 : -1);
  if (s < 0 || s >= ch.n) return false;
  ch.sel = (uint8_t)s; drawChoices(); return true;
}

const char *const ASK_ITEMS[] = { "Yes, switch to RS-232", "No" };
const char *const FAIL_ITEMS[] = { "Try again" };
const char *const YN_ITEMS[] = { "Yes", "No" };
const char *const WARM_ITEMS[] = { "Keep the meter running", "Warm reset now" };
const char *const TEXT_ITEMS[] = { "Send ENTER", "Back to meter menu (ESC)" };
const char *const ABANDON_ITEMS[] = { "Keep going", "Abandon and go back" };

// ---------------------------------------------------------------- dialog state
char dlgTitle[24] = "";
Info lastReply;                                 // the reply being shown (to redraw after the abandon question)
char ed[20]; uint8_t edLen = 0; uint8_t palSel = 0;
bool spinMode = false; float spinV = 0;              // numeric prompts: spin the knob (0.1 steps, bigger when fast)
constexpr float SPIN_MAX = 99999.9f;
const char *const PAL[] = { "SEND", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ".", "-", "DEL" };
constexpr uint8_t NPAL = sizeof PAL / sizeof PAL[0];

// ---------------------------------------------------------------- live flow
ui::Field fFlow  = { 8, 40, 5, 8, ui::FG, "" };
ui::Field fTemp  = { 8, 104, 2, 20, ui::FG, "" };
ui::Field fTotal = { 8, 128, 2, 20, ui::FG, "" };
constexpr int CH_N = 60;                        // chart history
float hist[CH_N]; uint8_t histN = 0; uint32_t lastGroups = 0;
constexpr int16_t CX = 8, CY = 158, CW = 304, CHH = 44;

void say(const char *s, uint16_t c = ui::DIM) { ui::status(s, c); }

// ---------------------------------------------------------------- screens
void drawConnect(const char *line = "Connecting to the meter ...") {
  ui::clear();
  ui::header("ST51 / ST75", "RS-232", ui::OK);
  ui::banner(line, ui::DIM);
  say("Panel: back to products");
}

void drawList(ui::Menu &m, const char *title, const char *tag, const char *hint) {
  ui::clear();
  ui::header(title, tag, ui::OK);
  ui::menuDraw(m, true);
  say(hint);
}

void toMenu() {
  screen = SC_MENU;
  drawList(mMain, "ST51 / FC88", "", "Turn: choose   Push: open   Panel: products");
}

void toMore() {
  screen = SC_MORE;
  drawList(mMore, "More commands", "MENU", "Turn: choose   Push: open   Panel: back");
}

void failScreen(const char *l1, const char *l2) {
  screen = SC_FAIL;
  ui::clear();
  ui::header("ST51 / ST75", "NO LINK", ui::BAD);
  ui::label(12, 38, l1, 2, ui::FG);
  ui::label(12, 64, l2, 1, ui::DIM);
  ui::label(12, 84, "Check the cable (RJ12 to J5), the meter's power, and", 1, ui::DIM);
  ui::label(12, 96, "that the meter is in RS-232 mode (HART and Modbus", 1, ui::DIM);
  ui::label(12, 108, "modes stay silent). Cable 025859: white = pin 1 at", 1, ui::DIM);
  ui::label(12, 120, "both ends.", 1, ui::DIM);
  setChoices(FAIL_ITEMS, 1, 0, 150, 26);
  say("Push: try again   Panel: back to products");
}

void drawModeAsk() {
  screen = SC_MODE_ASK;
  ui::clear();
  ui::header("Meter mode", "ASK", ui::WARN);
  ui::label(12, 36, "The meter is not in RS-232 mode.", 2, ui::FG);
  ui::label(12, 58, "(HART or Modbus, or at its mode menu.)", 1, ui::DIM);
  const Info &r = session.reply();
  for (int i = 0; i < r.nLines && i < 4; i++) ui::label(12, 74 + i * 12, r.lines[i], 1, ui::DIM);
  ui::label(12, 126, "Switch to RS-232 for this session?", 2, ui::WARN);
  setChoices(ASK_ITEMS, 2, 0, 152, 24);
  say("Turn: choose   Push: confirm   Panel: back to products");
}

// ---- live flow
void drawMonitorStatic() {
  ui::clear();
  ui::header("Live flow", "T", ui::OK);
  ui::fieldReset(fFlow); ui::fieldReset(fTemp); ui::fieldReset(fTotal);
  ui::tft.drawRect(CX - 1, CY - 1, CW + 2, CHH + 2, ui::PANEL);
  const Identity &id = session.identity();
  if (id.haveCmin && id.haveCmax) {
    char b[48]; snprintf(b, sizeof b, "4-20 mA range %.1f .. %.1f %s", id.cmin, id.cmax, id.haveUnits ? unitsName(id.unitsCode) : "");
    ui::label(8, 206 - 0, b, 1, ui::DIM);
  }
  say("Panel: stop and go back");
}

void drawChart() {
  ui::tft.fillRect(CX, CY, CW, CHH, ui::BG);
  if (histN < 2) return;
  const Identity &id = session.identity();
  float lo, hi;
  if (id.haveCmin && id.haveCmax && id.cmax > id.cmin) { lo = id.cmin; hi = id.cmax; }
  else {
    lo = hi = hist[0];
    for (int i = 1; i < histN; i++) { if (hist[i] < lo) lo = hist[i]; if (hist[i] > hi) hi = hist[i]; }
    if (hi - lo < 1e-3f) hi = lo + 1;
  }
  ui::tft.drawFastHLine(CX, CY + 1, CW, 0xA800);                          // max line (red)
  ui::tft.drawFastHLine(CX, CY + CHH - 2, CW, 0x021F);                    // min line (blue)
  int16_t px = 0, py = 0;
  for (int i = 0; i < histN; i++) {
    float t = (hist[i] - lo) / (hi - lo); if (t < 0) t = 0; if (t > 1) t = 1;
    int16_t x = CX + (int32_t)i * (CW - 1) / (CH_N - 1), y = CY + CHH - 3 - (int16_t)(t * (CHH - 6));
    if (i) ui::tft.drawLine(px, py, x, y, ui::OK);
    px = x; py = y;
  }
}

void updateMonitor() {
  const Monitor &m = session.monitor();
  char b[32];
  if (m.groups == 0) { ui::field(fFlow, "--"); ui::field(fTemp, "waiting for the meter ..."); ui::field(fTotal, ""); return; }
  snprintf(b, sizeof b, "%.1f", m.flow); ui::field(fFlow, b);
  ui::label(262, 62, "      ", 2, ui::DIM);
  ui::label(262, 62, m.unit, 2, ui::DIM);
  snprintf(b, sizeof b, "%.1f Degrees F", m.temp); ui::field(fTemp, b);
  snprintf(b, sizeof b, "Total %.1f", m.total); ui::field(fTotal, b);
  if (m.groups != lastGroups) {
    lastGroups = m.groups;
    if (histN < CH_N) hist[histN++] = m.flow; else { memmove(hist, hist + 1, (CH_N - 1) * sizeof(float)); hist[CH_N - 1] = m.flow; }
    drawChart();
  }
  if (session.monitorStale(4000)) say("No data from the meter for 4 s", ui::WARN);
  else say("Panel: stop and go back");
}

// ---- dump
void drawDumpRun() {
  ui::clear();
  ui::header("Diagnostics dump", "READING", ui::WARN);
  ui::tft.drawRect(11, 90, 298, 14, ui::PANEL);
  say("Panel: cancel");
}

void updateDumpRun() {
  char b[40];
  snprintf(b, sizeof b, "%d values read", session.dumpCount());
  ui::label(12, 50, "                          ", 2, ui::BG);
  ui::label(12, 50, b, 2, ui::FG);
  int w = session.dumpCount() * 296 / 110; if (w > 296) w = 296;
  ui::tft.fillRect(12, 91, w, 12, ui::ACCENT);
  if (session.dumpCount()) {
    ui::label(12, 116, "                          ", 2, ui::BG);
    ui::label(12, 116, session.dumpEntry(session.dumpCount() - 1).name, 2, ui::DIM);
  }
}

void drawDumpRow(int i) {
  int16_t y = DUMP_Y + (i - dumpTop) * DUMP_RH;
  bool on = i == dumpSel;
  ui::tft.fillRect(0, y, 312, DUMP_RH, on ? ui::ACCENT : ui::BG);
  if (i < session.dumpCount()) {
    const DumpEntry &e = session.dumpEntry(i);
    char n[16], v[14]; snprintf(n, sizeof n, "%.13s", e.name); snprintf(v, sizeof v, "%.11s", e.value);
    ui::label(6, y + 3, n, 2, on ? ui::FG : ui::DIM);
    ui::label(306 - (int16_t)strlen(v) * 12, y + 3, v, 2, on ? ui::FG : ui::FG);
  }
}

void drawDumpRows() {
  ui::tft.fillRect(0, DUMP_Y, 320, DUMP_ROWS * DUMP_RH, ui::BG);
  for (int i = dumpTop; i < dumpTop + DUMP_ROWS && i < session.dumpCount(); i++) drawDumpRow(i);
  // scroll bar
  int n = session.dumpCount();
  if (n > DUMP_ROWS) {
    int16_t h = DUMP_ROWS * DUMP_RH, th = h * DUMP_ROWS / n; if (th < 10) th = 10;
    int16_t ty = DUMP_Y + (int32_t)(h - th) * dumpTop / (n - DUMP_ROWS);
    ui::tft.fillRect(314, DUMP_Y, 4, h, ui::PANEL); ui::tft.fillRect(314, ty, 4, th, ui::DIM);
  }
}

bool turnDump(int16_t delta) {
  int n = session.dumpCount(); if (!n) return false;
  int s = dumpSel + (delta > 0 ? 1 : -1);
  if (s < 0 || s >= n) return false;
  dumpSel = s;
  if (dumpSel < dumpTop) dumpTop = dumpSel;
  if (dumpSel >= dumpTop + DUMP_ROWS) dumpTop = dumpSel - DUMP_ROWS + 1;
  drawDumpRows();
  return true;
}

void drawDumpView() {
  screen = SC_DUMP_VIEW;
  dumpSel = dumpTop = 0;
  char tag[16]; snprintf(tag, sizeof tag, "%d VALUES", session.dumpCount());
  ui::clear();
  ui::header("Diagnostics", tag, ui::OK);
  if (!session.dumpCount()) ui::banner("No values read", ui::BAD); else drawDumpRows();
  say(csvSent ? "Sent over USB. Turn: scroll   Panel: back" : "Turn: scroll   Push: send CSV over USB   Panel: back");
}

void csvField(const char *s) {
  bool q = strchr(s, ',') || strchr(s, '"');
  if (q) Serial.print('"');
  for (; *s; s++) { if (*s == '"') Serial.print('"'); Serial.print(*s); }
  if (q) Serial.print('"');
}

void sendCsv() {                                // same layout as the ST51 page's export
  const Identity &id = session.identity();
  char ser[20] = "unknown";
  if (id.haveSerial) strncpy(ser, id.serial, sizeof ser - 1);
  else for (int i = 0; i < session.dumpCount(); i++) {
    if (!strncmp(session.dumpEntry(i).name, "Serial", 6)) { strncpy(ser, session.dumpEntry(i).value, sizeof ser - 1); break; }
  }
  board::Time t = board::now();
  char when[32];
  if (t.valid) snprintf(when, sizeof when, "%04u-%02u-%02u %02u:%02u:%02u", t.year, t.mon, t.day, t.h, t.m, t.s);
  else strcpy(when, "clock not set");
  Serial.println();
  Serial.println("ST51 Series Controller - Table 24 Diagnostic Test Sequence");
  Serial.print("Exported,\""); Serial.print(when); Serial.println("\"");
  Serial.println("Source,Live instrument (9600 8N1) via FCI Universal Controller");
  Serial.print("Serial No.,"); Serial.println(ser);
  Serial.println("Session mode,User");
  Serial.println();
  Serial.println("Parameter,Value");
  for (int i = 0; i < session.dumpCount(); i++) {
    csvField(session.dumpEntry(i).name); Serial.print(','); csvField(session.dumpEntry(i).value); Serial.println();
  }
  csvSent = true;
  board::beep2(1200, 1800, 80, 30);
}

// ---- meter info
void drawInfo() {
  screen = SC_INFO;
  ui::clear();
  ui::header("Meter info", "CLI", ui::OK);
  ui::label(8, 38, "Serial", 1, ui::DIM);        ui::label(8, 72, "Units", 1, ui::DIM);
  ui::label(8, 106, "Line size", 1, ui::DIM);    ui::label(8, 140, "4-20 mA range", 1, ui::DIM);
  say("Reading the meter ...");
}

void infoRow(int16_t y, const char *text) {
  ui::label(8, y, "                          ", 2, ui::BG);
  ui::label(8, y, text, 2, ui::FG);
}

void updateInfo() {
  const Identity &id = session.identity();
  char b[40];
  infoRow(48, id.haveSerial ? id.serial : "--");
  infoRow(82, id.haveUnits ? unitsName(id.unitsCode) : "--");
  if (id.haveLine) snprintf(b, sizeof b, "%.3f", id.lineSize); else strcpy(b, "--");
  infoRow(116, b);
  if (id.haveCmin && id.haveCmax) snprintf(b, sizeof b, "%.1f .. %.1f", id.cmin, id.cmax); else strcpy(b, "--");
  infoRow(150, b);
}

// ---- dialog
void drawEditValue() {
  char b[24]; snprintf(b, sizeof b, "%s_", ed);
  ui::label(12, 84, "                ", 4, ui::BG);
  ui::label(12, 84, b, 4, ui::FG);
  uint8_t p = (palSel + NPAL - 1) % NPAL, n = (palSel + 1) % NPAL;      // palette: previous, current (boxed), next
  ui::tft.fillRect(0, 140, 320, 48, ui::BG);
  ui::tft.fillRoundRect(124, 142, 72, 40, 6, ui::ACCENT);
  ui::label(130 + (strlen(PAL[palSel]) > 1 ? 4 : 18), 152, PAL[palSel], 3, ui::FG);
  ui::label(52, 156, PAL[p], 2, ui::DIM);
  ui::label(236, 156, PAL[n], 2, ui::DIM);
}

void spinText(char *b, size_t n) { snprintf(b, n, "%.1f", spinV); }

void drawSpinValue() {
  char b[16]; spinText(b, sizeof b);
  ui::tft.fillRoundRect(8, 84, 304, 56, 8, ui::PANEL);
  int16_t w = (int16_t)strlen(b) * 30;                       // size 5 text: 30 px per character
  ui::label(160 - w / 2, 100, b, 5, ui::FG);
}

void drawDialogSpin() {
  dview = DV_EDIT; spinMode = true;
  ui::clear(); ui::header(dlgTitle, "VALUE", ui::WARN);
  ui::label(12, 38, lastReply.prompt, 2, ui::FG);
  drawSpinValue();
  ui::label(12, 152, "Slow = 0.1 steps. Fast = bigger steps.", 1, ui::DIM);
  ui::label(12, 166, "Hold the knob to type digits instead.", 1, ui::DIM);
  say("Turn: set   Push: send   Panel: cancel");
}

void drawDialogDigits() {
  dview = DV_EDIT; spinMode = false;
  ui::clear(); ui::header(dlgTitle, lastReply.kind == K_PASSCODE ? "CODE" : "DIGITS", ui::WARN);
  ui::label(12, 38, lastReply.prompt, 2, ui::FG);
  drawEditValue();
  say(lastReply.kind == K_PASSCODE ? "Turn: pick   Push: add or SEND   Panel: cancel" : "Turn: pick  Push: add/SEND  Hold: spin  Panel: cancel");
}

void drawDialogWait() {
  dview = DV_WAIT;
  ui::clear();
  ui::header(dlgTitle, "WAIT", ui::DIM);
  ui::banner("Waiting for the meter ...", ui::DIM);
  say("Panel: abandon");
}

void showReply(const Info &r) {                 // the meter said something: show the matching control
  switch (r.kind) {
    case K_PROMPT:                              // back at the letter menu: the dialog is over
      toMenu(); return;
    case K_MENU:
      for (int i = 0; i < r.nOptions; i++) {
        snprintf(optText[i], sizeof optText[i], "%s  %s", r.options[i].key, r.options[i].label);
        strcpy(optKey[i], r.options[i].key); optPtr[i] = optText[i];
      }
      mDlg.count = r.nOptions; mDlg.selected = 0; mDlg.top = 0;
      dview = DV_MENU;
      ui::clear(); ui::header(dlgTitle, "MENU", ui::WARN); ui::menuDraw(mDlg, true);
      say(r.prompt[0] ? r.prompt : "Turn: choose   Push: send   Panel: cancel");
      return;
    case K_YESNO:
      dview = DV_YESNO;
      ui::clear(); ui::header(dlgTitle, "Y/N", ui::WARN);
      ui::label(12, 40, r.prompt, 2, ui::FG);
      setChoices(YN_ITEMS, 2, 1, 110, 28);                    // the highlight starts on No, the safe answer
      say("Turn: choose   Push: send   Panel: cancel");
      return;
    case K_PASSCODE:
      edLen = 0; ed[0] = 0; palSel = 1;
      strcpy(ed, "357"); edLen = 3; palSel = 0;                  // pre-filled; sent only after a push on SEND
      drawDialogDigits();
      return;
    case K_VALUE:
      spinV = 0; edLen = 0; ed[0] = 0; palSel = 1;
      drawDialogSpin();
      return;
    default:                                    // continue / reading / pair / unknown / empty: show the text and actions
      dview = DV_TEXT;
      ui::clear();
      ui::header(dlgTitle, r.kind == K_EMPTY ? "NO REPLY" : "TEXT", r.kind == K_EMPTY ? ui::BAD : ui::WARN);
      if (r.kind == K_EMPTY) ui::label(12, 40, "No reply from the meter.", 2, ui::BAD);
      else if (r.kind == K_CONTINUE) ui::label(12, 40, r.prompt, 2, ui::FG);
      else for (int i = 0; i < r.nLines && i < 5; i++) ui::label(12, 38 + i * 18, r.lines[i], 2, ui::FG);
      setChoices(TEXT_ITEMS, 2, 0, 150, 24);
      say("Turn: choose   Push: send   Panel: cancel");
      return;
  }
}

void askAbandon() {
  dview = DV_ABANDON;
  ui::clear(); ui::header("Leave this dialog?", "ASK", ui::WARN);
  ui::label(12, 40, "The meter keeps the settings it", 2, ui::FG);
  ui::label(12, 60, "already has. Nothing more is sent", 2, ui::FG);
  ui::label(12, 80, "except ESC.", 2, ui::FG);
  setChoices(ABANDON_ITEMS, 2, 0, 130, 28);
  say("Turn: choose   Push: confirm");
}

void startDialog(const char *cmd, const char *title) {
  screen = SC_DIALOG;
  strncpy(dlgTitle, title, sizeof dlgTitle - 1); dlgTitle[sizeof dlgTitle - 1] = 0;
  drawDialogWait();
  session.send(cmd);
}

void sendAnswer(const char *text) { drawDialogWait(); session.send(text); }

void abandon() {                                // ESC, then reconnect: ESC, ENTER shows the mode menu
  screen = SC_CONNECT; escSent = true;
  drawConnect("Leaving the dialog ...");
  session.sendEsc();
}

void startConnect() {
  screen = SC_CONNECT; escSent = false;
  drawConnect();
  session.connect();
}

void afterConnect() {
  switch (session.conn()) {
    case Session::C_READY: toMenu(); break;
    case Session::C_MODE_MENU:
      if (rs232Agreed) { drawConnect("Switching to RS-232 ..."); session.chooseRs232(); }
      else drawModeAsk();
      break;
    case Session::C_NO_REPLY:
      failScreen("No answer from the meter", "Nothing came back to ENTER, or to ESC then ENTER."); break;
    default:
      failScreen("Unexpected reply", session.reply().nLines ? session.reply().lines[0] : "(no text)"); break;
  }
}

// ---------------------------------------------------------------- App hooks
void enter() {
#ifdef FCI_FS10_SIM
  fs10sim::target = 1;
#endif
  Serial1.begin(9600, SERIAL_8N1);
  csvSent = false; histN = 0; lastGroups = 0;
  startConnect();
}

void leave() {
  if (session.op() == Session::OP_MONITOR) Serial1.write('\r');         // best effort: stop the T stream
  Serial1.end();
  board::led(false, false, false);
}

void run() {
  session.service();
  uint32_t now = millis();
  switch (screen) {
    case SC_CONNECT:
      if (session.op() != Session::OP_IDLE) break;
      if (escSent) { escSent = false; session.clearReplyFlag(); session.connect(); break; }     // ESC went out: now ENTER
      if (session.result() != Session::R_NONE) afterConnect();
      break;
    case SC_MONITOR:
      if (now - lastDraw >= 200) { lastDraw = now; updateMonitor(); }
      break;
    case SC_STOPPING:
      if (session.op() == Session::OP_IDLE) toMenu();
      break;
    case SC_INFO:
      if (now - lastDraw >= 250) { lastDraw = now; updateInfo(); }
      if (session.op() == Session::OP_IDLE && session.result() != Session::R_NONE && session.replyFresh()) {
        session.clearReplyFlag(); updateInfo();
        say(session.result() == Session::R_OK ? "Panel: back" : "The meter did not answer its command line.  Panel: back",
            session.result() == Session::R_OK ? ui::DIM : ui::WARN);
      }
      break;
    case SC_DUMP_RUN:
      if (now - lastDraw >= 150) { lastDraw = now; updateDumpRun(); }
      if (session.op() == Session::OP_IDLE && session.dumpDone()) {
        csvSent = false; drawDumpView();
        if (session.dumpNote()[0]) { char b[50]; snprintf(b, sizeof b, "Stopped: %s", session.dumpNote()); say(b, ui::WARN); }
      }
      break;
    case SC_DIALOG:
      if (dview == DV_WAIT && session.op() == Session::OP_IDLE && session.replyFresh()) {
        lastReply = session.reply(); session.clearReplyFlag(); showReply(lastReply);
      }
      break;
    default: break;
  }
}

void dialogInput(board::Event e) {
  switch (dview) {
    case DV_WAIT:
      if (e.type == board::EV_PANEL) abandon();
      break;
    case DV_MENU:
      if (e.type == board::EV_TURN) { if (ui::menuTurn(mDlg, e.delta)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS && mDlg.count) { board::beep(1500, 30); sendAnswer(optKey[mDlg.selected]); }
      else if (e.type == board::EV_PANEL) askAbandon();
      break;
    case DV_YESNO:
      if (e.type == board::EV_TURN) { if (turnChoices(e.delta)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS) { board::beep(1500, 30); sendAnswer(ch.sel == 0 ? "Y" : "N"); }
      else if (e.type == board::EV_PANEL) askAbandon();
      break;
    case DV_EDIT:
      if (spinMode) {
        if (e.type == board::EV_TURN) {
          int16_t ad = e.delta < 0 ? -e.delta : e.delta;
          float step = ad >= 8 ? 100.0f : ad >= 4 ? 10.0f : ad >= 2 ? 1.0f : 0.1f;       // the knob already reports how fast you spin
          float v = spinV + (e.delta < 0 ? -step : step);
          v = roundf(v * 10.0f) / 10.0f;                                                   // always on the 0.1 grid
          if (v > SPIN_MAX) v = SPIN_MAX;
          if (v < -SPIN_MAX) v = -SPIN_MAX;
          spinV = v; drawSpinValue();
        } else if (e.type == board::EV_PRESS) { char b[16]; spinText(b, sizeof b); board::beep(1500, 30); sendAnswer(b); }
        else if (e.type == board::EV_LONG) { spinText(ed, sizeof ed); edLen = (uint8_t)strlen(ed); palSel = 0; board::beep(1800, 20); drawDialogDigits(); }
        else if (e.type == board::EV_PANEL) askAbandon();
        break;
      }
      if (e.type == board::EV_LONG && lastReply.kind == K_VALUE) {                          // back to spinning
        char *end; float v = strtof(ed, &end); spinV = (edLen && end != ed) ? roundf(v * 10.0f) / 10.0f : 0.0f;
        board::beep(1800, 20); drawDialogSpin(); break;
      }
      if (e.type == board::EV_TURN) { palSel = (uint8_t)((palSel + NPAL + (e.delta > 0 ? 1 : -1)) % NPAL); drawEditValue(); board::beep(2400, 2); }
      else if (e.type == board::EV_PRESS) {
        const char *it = PAL[palSel];
        if (!strcmp(it, "SEND")) { if (edLen) { board::beep(1500, 30); sendAnswer(ed); } else board::beep(300, 100); }
        else if (!strcmp(it, "DEL")) { if (edLen) ed[--edLen] = 0; drawEditValue(); }
        else if (edLen < sizeof ed - 1) { ed[edLen++] = it[0]; ed[edLen] = 0; drawEditValue(); board::beep(1800, 10); }
      } else if (e.type == board::EV_PANEL) askAbandon();
      break;
    case DV_TEXT:
      if (e.type == board::EV_TURN) { if (turnChoices(e.delta)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS) { board::beep(1500, 30); if (ch.sel == 0) sendAnswer(""); else abandon(); }
      else if (e.type == board::EV_PANEL) askAbandon();
      break;
    case DV_ABANDON:
      if (e.type == board::EV_TURN) { if (turnChoices(e.delta)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS) { if (ch.sel == 1) abandon(); else showReply(lastReply); }
      else if (e.type == board::EV_PANEL) showReply(lastReply);
      break;
  }
}

void input(board::Event e) {
  switch (screen) {
    case SC_CONNECT:
      break;                                                   // wait; the panel button leaves the product (main.cpp)
    case SC_MODE_ASK:
      if (e.type == board::EV_TURN) turnChoices(e.delta);
      else if (e.type == board::EV_PRESS) {
        if (ch.sel == 0) { rs232Agreed = true; screen = SC_CONNECT; drawConnect("Switching to RS-232 ..."); session.chooseRs232(); }
        else failScreen("Not in RS-232 mode", "Nothing was changed on the meter.");
      }
      break;
    case SC_FAIL:
      if (e.type == board::EV_PRESS) startConnect();
      break;
    case SC_MENU:
      if (e.type == board::EV_TURN) { if (ui::menuTurn(mMain, e.delta)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS && session.op() == Session::OP_IDLE) {
        board::beep(1500, 30);
        switch (mMain.selected) {
          case 0: screen = SC_MONITOR; drawMonitorStatic(); histN = 0; lastGroups = 0; session.startMonitor(); break;
          case 1: screen = SC_DUMP_RUN; drawDumpRun(); session.startDump(); break;
          case 2: startDialog("Z", "Z  Flow set-up"); break;
          case 3: drawInfo(); session.readIdentity(); break;
          case 4: toMore(); break;
        }
      }
      break;
    case SC_MORE:
      if (e.type == board::EV_TURN) { if (ui::menuTurn(mMore, e.delta)) board::beep(2400, 3); }
      else if (e.type == board::EV_PANEL) toMenu();
      else if (e.type == board::EV_PRESS && session.op() == Session::OP_IDLE) {
        board::beep(1500, 30);
        if (MORE_KEYS[mMore.selected] == 'N') {                // warm reset: confirm first, the meter may not ask
          screen = SC_WARM;
          ui::clear(); ui::header("Warm reset", "CONFIRM", ui::WARN);
          ui::label(12, 40, "Re-initialises the meter.", 2, ui::FG);
          setChoices(WARM_ITEMS, 2, 0, 110, 28);
          say("Turn: choose   Push: confirm   Panel: back");
        } else { char key[2] = { MORE_KEYS[mMore.selected], 0 }; startDialog(key, MORE_ITEMS[mMore.selected]); }
      }
      break;
    case SC_WARM:
      if (e.type == board::EV_TURN) turnChoices(e.delta);
      else if (e.type == board::EV_PANEL) toMore();
      else if (e.type == board::EV_PRESS) { if (ch.sel == 1) startDialog("N", "N  Warm reset"); else toMore(); }
      break;
    case SC_INFO:
      if (e.type == board::EV_PANEL && session.op() == Session::OP_IDLE) toMenu();
      break;
    case SC_MONITOR:
      if (e.type == board::EV_PANEL) { screen = SC_STOPPING; ui::banner("Stopping ...", ui::DIM); session.stopMonitor(); }
      break;
    case SC_STOPPING:
      break;
    case SC_DUMP_RUN:
      if (e.type == board::EV_PANEL) { session.cancelDump(); ui::banner("Cancelling ...", ui::DIM); }
      break;
    case SC_DUMP_VIEW:
      if (e.type == board::EV_TURN) { if (turnDump(e.delta)) board::beep(2400, 2); }
      else if (e.type == board::EV_PRESS && session.dumpCount()) { sendCsv(); say("Sent over USB (CSV, same layout as the ST51 page)", ui::OK); }
      else if (e.type == board::EV_PANEL) toMenu();
      break;
    case SC_DIALOG:
      dialogInput(e);
      break;
  }
}

}  // namespace

const App appSt51 = { "ST51 (FC88)", enter, leave, run, input,
                      []() { return screen == SC_CONNECT || screen == SC_MODE_ASK || screen == SC_FAIL || screen == SC_MENU; } };
