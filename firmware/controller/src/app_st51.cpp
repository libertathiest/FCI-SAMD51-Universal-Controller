// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// ST51 / ST75 meter: FC88 replacement. Talks to the meter's RS-232 service port (Serial1, 9600 8N1).
//
// All protocol work is in st51_session.* (tested on a PC against a simulated meter); this file is the screens:
//   connect   finds the mode: ENTER, else ESC then ENTER for the mode menu; asks before switching to RS-232
//   Live flow         T stream: flow, temperature, totalizer, strip chart. The serial number (read once) is in the banner
//   Diagnostics dump  D menu read into RAM, scroll it, push to send the CSV over USB
//   Flow set-up (Z) and the commands below it   a meter-driven dialog: whatever the meter prints is classified (menu / Y-N /
//                     value / passcode / continue) and shown with the matching control. The user supplies every
//                     answer; the controller never answers for them (a passcode is only pre-filled).
// Panel button = up one level.

#include "app.h"
#include "numeric_step.h"
#include "dump_store.h"
#include "fetch_proto.h"
#include "usb_drive.h"
#include "ui.h"
#include "st51_session.h"
#include "st51_dump_help.h"
#include "rtt_tee.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

namespace {

using namespace st51;

// ---------------------------------------------------------------- serial port for the session
// Both directions are copied to the RTT log (tools/fs10_log.sh): UC> what we send, ST> what the meter answers.
size_t portRead(void *, char *b, size_t max) {
  size_t n = 0;
  while (n < max && Serial1.available()) { b[n] = (char)Serial1.read(); rtt_tee::byte(rtt_tee::FS, (uint8_t)b[n]); n++; }
  return n;
}
void portWrite(void *, const char *b, size_t n) {
  Serial1.write((const uint8_t *)b, n);
  for (size_t i = 0; i < n; i++) rtt_tee::byte(rtt_tee::UC, (uint8_t)b[i]);
  board::flash(false, false, true, 20);
}
uint32_t portNow(void *) { return millis(); }

Session session(Io{ nullptr, portRead, portWrite, portNow });

// ---------------------------------------------------------------- state
enum Screen : uint8_t { SC_CONNECT, SC_MODE_ASK, SC_FAIL, SC_MENU, SC_MONITOR, SC_DELTA, SC_LIVE_WAIT, SC_TECH_LIST, SC_TECH_BUSY, SC_TECH_VALUE, SC_TECH_CONFIRM, SC_TECH_RESULT, SC_TECH_TYPE, SC_STOPPING,
                        SC_DUMP_RUN, SC_DUMP_VIEW, SC_DIALOG, SC_WARM, SC_MODE_SET, SC_LEFT, SC_CAL, SC_SAVED, SC_SAVED_VIEW, SC_AF88 };
enum DView : uint8_t { DV_WAIT, DV_MENU, DV_YESNO, DV_EDIT, DV_TEXT, DV_ABANDON, DV_PASS, DV_CHOOSE, DV_TRIM };

Screen screen = SC_CONNECT;
DView dview = DV_WAIT;
bool rs232Agreed = false;                       // the user agreed to switch to RS-232 this session
char origMode = 0;                              // what the meter was in before we switched it: 'H' HART, 'M' Modbus, 0 not sure
bool modeChanged = false;                       // we switched the meter to RS-232: offer to put it back when the user leaves
bool modeFromExit = false;                      // the "leave the meter in" screen came from the panel button (not from the menu)
char setModeKey = 0;                            // '2' Modbus / '3' HART while the controller walks to the meter's mode menu
bool backPending = false; uint32_t backAt = 0;     // Panel pressed while a read was still running: go back as soon as it ends (or give up after 6 s)
bool leftCanTalk = false;                       // SC_LEFT: the meter still answers (push goes back to the menu)
bool escSent = false;                           // abandon: ESC sent, reconnect next
uint32_t lastDraw = 0;
bool csvSent = false;

// ---------------------------------------------------------------- full-screen menus (ui::Menu)
// Read-only items first. Then the items that can write, by risk: no password, then 639, then the calibration items.
const char *const MAIN_ITEMS[] = { "Live flow (T)", "Diagnostics dump (D)", "Delta R (B)", "Calibration Data (C)", "Saved dumps",
                                  "Output Config (V)", "Meter comms mode", "Warm Reset (N)", "Flow set-up (Z)", "Totalizer Menu (S)", "Totalizer (W)",
                                  "K-factor (F)", "Output trim 4-20mA (L)", "Cal Parameters (K)", "Advanced (Y)" };
// 'O' is the meter's L (output trim, password 639): our own 'L' key is Live flow, so the menu uses 'O' for it.
const char MAIN_KEYS[] = { 'L', 'D', 'B', 'C', '#', 'V', 'M', 'N', 'Z', 'S', 'W', 'F', 'O', 'K', 'Y' };     // the letter in each label is the meter's own command (Saved dumps and Meter mode are ours)   // K is the meter's own factory-level menu (password 357 or 639); M and C are ours (leave the meter in HART / Modbus; read the Cal Flow Data)
ui::Menu mMain = { MAIN_ITEMS, 15, 0, 0, true, 0 };


char optText[MAX_OPTIONS][30];                  // the meter's own numbered menu
const char *optPtr[MAX_OPTIONS];
char optKey[MAX_OPTIONS][8];                    // a menu row sends this text (room for a 3-digit password and the NUL)
ui::Menu mDlg = { optPtr, 0, 0, 0, true, 0 };

// the dump list is drawn straight from the stored entries (no second copy as text)
constexpr uint8_t DUMP_ROWS = 6; constexpr int16_t DUMP_Y = 30, DUMP_RH = 21;   // 6 rows: the highlighted value's description goes under them (2026-11-19)
int dumpSel = 0, dumpTop = 0;

// ---------------------------------------------------------------- short choice lists drawn under some text
struct Choices { const char *const *items; uint8_t n, sel; int16_t y0, h; };
Choices ch = { nullptr, 0, 0, 0, 0 };

void drawChoices() {
  for (uint8_t i = 0; i < ch.n; i++) {
    int16_t y = ch.y0 + i * (ch.h + 4); bool on = i == ch.sel;
    ui::tft.fillRoundRect(8, y, 304, ch.h, 5, on ? ui::ACCENT : ui::PANEL);
    ui::put(ui::FNT_BOLD, 8, y, 304, ch.h, ch.items[i], on ? ui::FG : 0xC618, ui::AL_CENTER);
  }
}
void setChoices(const char *const *items, uint8_t n, uint8_t sel, int16_t y0, int16_t h) {
  ch.items = items; ch.n = n; ch.sel = sel; ch.y0 = y0; ch.h = h; drawChoices();
}
bool turnChoices(int16_t clicks) {                          // one choice per click
  int s = ch.sel + clicks; if (s < 0) s = 0; if (s >= ch.n) s = ch.n - 1;
  if (s == ch.sel) return false;
  ch.sel = (uint8_t)s; drawChoices(); return true;
}

const char *const YN_ITEMS[] = { "Yes", "No" };
char dlgTitle[24] = "";
char dlgCmd = 0;                            // the meter command of the running dialog (its letter)                            // the running dialog's title

// The banner colour says how risky the command is: blue = no password or read only, orange = the 639 password
// (Z, S, W), red = calibration changes (F K-factor, K coefficients).
// Banner colour by the password the command needs: none = blue, 639 = orange, 357 = darker orange.
constexpr uint16_t DARK_ORANGE = 0xC280;
uint16_t riskBar(char cmd) {
  if (cmd == 'K' || cmd == 'Y') return DARK_ORANGE;                 // 357
  if (cmd == 'Z' || cmd == 'S' || cmd == 'W' || cmd == 'F' || cmd == 'O') return ui::WARN;   // 639 ('O' = the meter's L)
  return ui::ACCENT;
}
uint16_t dlgBar = ui::ACCENT;                // banner of the open dialog
// The meter ignores ESC on V, K, Z and L: every question must be answered to the end. The screens say so instead of offering ESC or abandon.
bool noEsc() { return dlgCmd == 'V' || dlgCmd == 'K' || dlgCmd == 'Z' || dlgCmd == 'L'; }   // L (output trim): no ESC either, per the user (2026-11-19)
// The note sits in the body of the screen (not the status bar at the bottom), bold, two lines.
void noEscNote() {
  ui::tft.fillRect(0, 150, 320, 52, ui::BG);
  ui::wrap(ui::FNT_BOLD, 12, 150, 296, 22, 2, "Meter has no ESC here: answer every question.", ui::WARN);
}

// FC88 style answer row:  "Change?   (Y)  (N)"  with the highlight on (N) by default; the pills sit at the right of the question line
int16_t ynY = 0;
void drawYn() {                                              // (Y) (N) (ESC) along the right edge; ESC is what the FC88's own key would send
  static const char *const LBL[3] = { "(Y)", "(N)", "(ESC)" };
  static const int16_t X[3] = { 140, 190, 240 }, W[3] = { 46, 46, 72 };
  for (int i = 0; i < ch.n; i++) {                           // ch.n is 2 in V (ESC does nothing there), else 3
    bool on = i == ch.sel;
    ui::tft.fillRoundRect(X[i], ynY, W[i], 26, 5, on ? ui::ACCENT : ui::PANEL);
    ui::put(ui::FNT_BOLD, X[i], ynY, W[i], 26, LBL[i], on ? ui::FG : 0xC618, ui::AL_CENTER);
  }
}
bool turnYn(int16_t clicks) {                                // (Y) left, (N) middle, (ESC) right
  int s = ch.sel + clicks; if (s < 0) s = 0; if (s > ch.n - 1) s = ch.n - 1;
  if (s == ch.sel) return false;
  ch.sel = (uint8_t)s; drawYn(); return true;
}
// "Enter to continue" style pages: (Continue) highlighted by default, (ESC) at the right
int16_t contY = 150;
void drawCont() {
  static const char *const LBL[2] = { "(Continue)", "(ESC)" };
  static const int16_t X[2] = { 96, 240 }, W[2] = { 138, 72 };
  for (int i = 0; i < (noEsc() ? 1 : 2); i++) {
    bool on = i == ch.sel;
    ui::tft.fillRoundRect(X[i], contY, W[i], 26, 5, on ? ui::ACCENT : ui::PANEL);
    ui::put(ui::FNT_BOLD, X[i], contY, W[i], 26, LBL[i], on ? ui::FG : 0xC618, ui::AL_CENTER);
  }
}
bool turnCont(int16_t clicks) {
  int s = ch.sel + clicks; if (s < 0) s = 0; if (s > (noEsc() ? 0 : 1)) s = noEsc() ? 0 : 1;
  if (s == ch.sel) return false;
  ch.sel = (uint8_t)s; drawCont(); return true;
}
// the meter's lines, then the last one with "(Y/N)>" cut off and the (Y) (N) pills beside it (below it when it is long)
void drawYnLines(const Info &r, int maxLines) {
  int first = r.nLines > maxLines ? r.nLines - maxLines : 0; int16_t y = 34;
  for (int i = first; i < r.nLines; i++) {
    char b[LINE_LEN]; strncpy(b, r.lines[i], sizeof b - 1); b[sizeof b - 1] = 0;
    size_t l = strlen(b); if (l && b[l - 1] == '>') b[--l] = 0;
    bool last = i == r.nLines - 1;
    if (last) {
      char *yn = strstr(b, "(Y/N)"); if (yn) *yn = 0;
      for (l = strlen(b); l && b[l - 1] == ' '; ) b[--l] = 0;
      int16_t tw = ui::textWidth(ui::FNT_TEXTB, b);
      if (l) ui::put(ui::FNT_TEXTB, 12, y, tw > 120 ? 296 : 124, 24, b, ui::FG, ui::AL_LEFT);
      if (tw > 120) y += 26;
      ynY = y - 1;
    } else ui::put(ui::FNT_TEXTB, 12, y, 296, 18, b, ui::FG, ui::AL_LEFT);
    y += last ? 0 : 19;
  }
  ch.items = YN_ITEMS; ch.n = noEsc() ? 2 : 3; ch.sel = 1;   // the highlight starts on (N), the safe answer; V and K have no ESC (the meter ignores it there)
  drawYn();
}

const char *const ASK_ITEMS[] = { "Switch: it is in HART", "Switch: it is in Modbus", "Switch: not sure", "No, do not switch" };
const char *const MODESET_ITEMS[] = { "Back to HART", "Back to Modbus", "Stay in RS-232" };
const char *const FAIL_ITEMS[] = { "Try again", "Saved dumps" };   // saved dumps live in the controller: no meter needed to read them
const char *failL1 = "", *failL2 = ""; bool savedFromFail = false;
const char *passItems[3];                          // the password choices drawn under the meter's own question
char ynCtx[LINE_LEN * 2] = "";                    // the meter's own line(s) above its last Y/N question, e.g. "KFactor2: 5.0000": shown on the value screen that follows a Yes
void sendAnswer(const char *text);                 // defined below
bool kAutoPass = false;                            // the K menu's password (357) has been sent for this dialog
char pickKey[4]; bool pickMode = false;            // a V-style "Enter 2 to make the selection" shown as Yes / No: Yes sends pickKey, No sends ENTER
const char *const WARM_ITEMS[] = { "Keep the meter running", "Warm reset now" };
const char *const TRIM_ITEMS[] = { "Back to the menu", "Start the output trim" };
const char *const KWARN_ITEMS[] = { "Go back", "Continue to the K menu" };
char warnKey = 0;                               // which command the SC_WARM confirmation is for: 'N' warm reset, 'K' cal parameters
const char *const TEXT_ITEMS[] = { "Send ENTER", "Back to meter menu (ESC)" };
const char *const READING_ITEMS[] = { "Back to meter menu" };
const char *const Z_BACK_ITEMS[] = { "Back to main menu" };   // Z finished: the meter keeps streaming; this button ends the stream and goes to the main menu      // the meter is streaming live flow: only ENTER leaves it, ESC leaves it silent until a power cycle
const char *const ABANDON_ITEMS[] = { "Keep going", "(ESC)  Leave the dialog" };   // the same as the (ESC) choice on the Y/N rows

// ---------------------------------------------------------------- dialog state
bool passMenu = false;                         // the menu on screen is the password pick-list (its last row types a code)
Info lastReply;                                 // the reply being shown (to redraw after the abandon question)
char ed[20]; uint8_t edLen = 0; uint8_t palSel = 0;
bool spinMode = false; float spinV = 0;              // numeric prompts: spin the knob (0.1 per detent)
constexpr float SPIN_MAX = 99999.9f;
const char *const PAL[] = { "SEND", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ".", "-", "DEL" };
constexpr uint8_t NPAL = sizeof PAL / sizeof PAL[0];

// ---------------------------------------------------------------- live flow
ui::Field fFlow  = { 8, 32, 0, 0, ui::FG, "", ui::FNT_HUGE, 200, 46, ui::AL_LEFT };
ui::Field fTemp  = { 8, 84, 0, 0, ui::FG, "", ui::FNT_BOLD, 300, 24, ui::AL_LEFT };
ui::Field fTotal = { 8, 110, 0, 0, ui::FG, "", ui::FNT_BOLD, 300, 24, ui::AL_LEFT };
constexpr int CH_N = 60;                        // chart history
float hist[CH_N]; uint8_t histN = 0; uint32_t lastGroups = 0;
constexpr int16_t CX = 8, CY = 158, CW = 304, CHH = 44;

// On a dialog where the meter has no ESC, Panel does nothing, so no hint may promise it: the status line keeps the note instead.
void say(const char *s, uint16_t c = ui::DIM) {
  // (not on the trim screen, where Panel does stop the auto adjust)
  if (screen == SC_DIALOG && noEsc() && dview != DV_TRIM && strstr(s, "Panel")) { s = "No ESC here: answer each question."; c = ui::WARN; }
  ui::status(s, c);
}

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

// The highlighted row takes the banner colour of the item it lands on: blue, orange (639) or darker orange (357).
void mainMenuColour() { mMain.selColour = riskBar(MAIN_KEYS[mMain.selected]); }

void toMenu() {
  screen = SC_MENU; savedFromFail = false;
  mainMenuColour();
  drawList(mMain, "ST51 / FC88", "", "Turn: choose   Push: open   Panel: products");
}


void failScreen(const char *l1, const char *l2) {
  screen = SC_FAIL; failL1 = l1; failL2 = l2;
  ui::clear();
  ui::header("ST51 / ST75", "NO LINK", ui::BAD);
  ui::put(ui::FNT_TEXTB, 12, 32, 296, 22, l1, ui::FG, ui::AL_LEFT);
  int y = 58 + ui::wrap(ui::FNT_SMALL, 12, 58, 296, 12, 2, l2, ui::FG) * 12 + 8;
  ui::wrap(ui::FNT_SMALL, 12, y, 296, 12, 7,
           "If it worked a moment ago, the meter may be stuck at a prompt: turn the meter's power OFF, wait 5 seconds, "
           "ON, then push Try again. Otherwise check the cable (RJ12 to J5) and that the meter is in RS-232 mode "
           "(HART and Modbus modes stay silent).", ui::DIM);
  setChoices(FAIL_ITEMS, 2, 0, 158, 21);
  say("Push: open   Panel: back to products");
}

// The meter answers every ENTER with its error code until it is powered off: tell the user exactly what to do.
void stuckScreen() {
  screen = SC_FAIL;
  ui::clear();
  ui::header("ST51 / ST75", "METER STUCK", ui::WARN);
  ui::put(ui::FNT_BOLD, 12, 32, 296, 22, "The meter is stuck", ui::FG, ui::AL_LEFT);
  ui::wrap(ui::FNT_TEXT, 12, 58, 296, 15, 2, "This happens when a menu is left half-finished. Restart the meter:", ui::DIM);
  static const char *const step[4] = { "1.  Turn the meter's power OFF", "2.  Wait 5 seconds", "3.  Turn the meter's power ON", "4.  Push here to try again" };
  for (uint8_t i = 0; i < 4; i++) ui::put(ui::FNT_TEXTB, 12, 96 + i * 19, 296, 18, step[i], ui::FG, ui::AL_LEFT);
  setChoices(FAIL_ITEMS, 1, 0, 176, 24);
  say("Push: try again  Panel: products");
  board::beep(500, 120);
}

void drawModeAsk() {
  screen = SC_MODE_ASK;
  ui::clear();
  ui::header("Meter comms mode", "ASK", ui::WARN);
  int y = 32 + ui::wrap(ui::FNT_BOLD, 12, 32, 296, 22, 2, "The meter is not in RS-232 mode.", ui::FG) * 22 + 2;
  y += ui::wrap(ui::FNT_TEXTB, 12, y, 296, 18, 1, "Switch it for this session? It is in:", ui::WARN) * 18 + 4;
  setChoices(ASK_ITEMS, 4, 0, y, 22);
  say("Push: confirm   Panel: products");
}

// ---- calibration data (read only): the Cal Flow Data fields of the Delta R Data Sheet, read through the command line
constexpr int CAL_ROWS = 8; int calTop = 0; bool calShown = false;
void drawCalRows() {
  for (int i = 0; i < CAL_ROWS; i++) {
    int k = calTop + i; int16_t y = 30 + i * 21;
    ui::tft.fillRect(0, y, 320, 21, ui::BG);
    if (k >= Session::CAL_N) continue;
    const char *v = session.calValue(k);
    ui::put(ui::FNT_TEXTB, 6, y, 130, 21, session.calLabel(k), ui::DARK_YELLOW, ui::AL_LEFT);
    ui::put(ui::FNT_TEXTB, 140, y, 172, 21, !v[0] ? "--" : v[0] == '?' ? "not available" : v, v[0] == '?' || !v[0] ? ui::DIM : ui::FG, ui::AL_RIGHT);
  }
  if (Session::CAL_N > CAL_ROWS) {                                         // scroll bar
    int16_t h = CAL_ROWS * 21, th = h * CAL_ROWS / Session::CAL_N;
    int16_t ty = 30 + (int32_t)(h - th) * calTop / (Session::CAL_N - CAL_ROWS);
    ui::tft.fillRect(314, 30, 4, h, ui::PANEL); ui::tft.fillRect(314, ty, 4, th, ui::DIM);
  }
}
void startCal() {
  screen = SC_CAL; calTop = 0; calShown = false;
  ui::clear(); ui::header("Calibration data", "READ", ui::OK);
  say("Reading the meter ...");
  session.readCal();
}

// ---- leave the meter in another mode (after a switch to RS-232, or any time from the menu)
void drawModeSet() {
  screen = SC_MODE_SET;
  ui::clear();
  ui::header("Meter comms mode", "LEAVE", ui::WARN);
  ui::put(ui::FNT_BOLD, 12, 32, 296, 22, "Leave the meter in:", ui::FG, ui::AL_LEFT);
  setChoices(MODESET_ITEMS, 3, origMode == 'H' ? 0 : origMode == 'M' ? 1 : 2, 60, 28);      // the mode it came in comes first
  ui::wrap(ui::FNT_SMALL, 12, 160, 296, 11, 4, "HART and Modbus stop answering here: to talk to the meter again, switch it back to RS-232 from the meter's mode menu.", ui::DIM);
  say("Push: confirm   Panel: cancel");
}

void drawLeft(const char *l1, const char *l2, bool canTalk) {
  screen = SC_LEFT; leftCanTalk = canTalk;
  ui::clear();
  ui::header("Meter comms mode", "DONE", ui::OK);
  ui::put(ui::FNT_BOLD, 12, 32, 296, 22, l1, ui::FG, ui::AL_LEFT);
  ui::wrap(ui::FNT_TEXT, 12, 62, 296, 16, 5, l2, ui::DIM);
  say(canTalk ? "Push: back to the menu" : "Panel: back to products");
}

// ---- live flow
void drawMonitorStatic();
void startLive() { screen = SC_MONITOR; drawMonitorStatic(); histN = 0; lastGroups = 0; session.startMonitor(); }

void drawMonitorStatic() {
  ui::clear();
  const Identity &id = session.identity();
  char title[40];                                                          // the serial number, once read, sits in the banner next to the title
  if (id.haveSerial) snprintf(title, sizeof title, "Live flow  %s", id.serial); else strcpy(title, "Live flow");
  ui::header(title, "", ui::OK);
  ui::fieldReset(fFlow); ui::fieldReset(fTemp); ui::fieldReset(fTotal);
  ui::tft.drawRect(CX - 1, CY - 1, CW + 2, CHH + 2, ui::PANEL);
  say("Panel: stop and go back");
}

void drawChart() {
  ui::tft.fillRect(CX, CY, CW, CHH, ui::BG);
  ui::tft.fillRect(186, 142, 126, 8, ui::BG);
  if (histN < 2) return;
  float lo = hist[0], hi = hist[0];                                        // autorange: the span of the history on screen
  for (int i = 1; i < histN; i++) { if (hist[i] < lo) lo = hist[i]; if (hist[i] > hi) hi = hist[i]; }
  float big = fabsf(lo) > fabsf(hi) ? fabsf(lo) : fabsf(hi);
  float minSpan = big * 0.02f > 0.1f ? big * 0.02f : 0.1f;                  // do not blow noise up to full height
  if (hi - lo < minSpan) { float mid = 0.5f * (hi + lo); lo = mid - 0.5f * minSpan; hi = mid + 0.5f * minSpan; }
  float pad = 0.1f * (hi - lo); lo -= pad; hi += pad;
  char sc[24]; snprintf(sc, sizeof sc, "graph %.4g..%.4g", lo, hi);
  ui::label(312 - (int16_t)strlen(sc) * 6, 142, sc, 1, ui::DIM);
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
  ui::put(ui::FNT_BOLD, 214, 44, 98, 30, m.unit, ui::DIM, ui::AL_LEFT, ui::BG);
  snprintf(b, sizeof b, "%.1f %s", m.temp, m.tunit[0] ? m.tunit : "Degrees F"); ui::field(fTemp, b);
  if (m.hasTotal) snprintf(b, sizeof b, "Total %.1f", m.total); else b[0] = 0;
  ui::field(fTotal, b);
  if (m.groups != lastGroups) {
    lastGroups = m.groups;
    if (histN < CH_N) hist[histN++] = m.flow; else { memmove(hist, hist + 1, (CH_N - 1) * sizeof(float)); hist[CH_N - 1] = m.flow; }
    drawChart();
  }
  if (session.monitorStale(4000)) say("No data from the meter for 4 s", ui::WARN);
  else say("Panel: stop and go back");
}

// ---- Delta R (B): its own screen, because the meter streams this instead of the live flow
void drawDelta() {
  screen = SC_DELTA;
  ui::clear();
  ui::header("Delta R", "B", ui::OK);
  ui::put(ui::FNT_TEXTB, 12, 40, 200, 22, "Delta_r", ui::DARK_YELLOW, ui::AL_LEFT, ui::BG);
  ui::put(ui::FNT_TEXTB, 12, 120, 200, 22, "Ref_r", ui::DARK_YELLOW, ui::AL_LEFT, ui::BG);
  say("Panel: stop and go back");
}

void updateDelta() {
  const Delta &d = session.delta();
  char b[24];
  if (!d.rows) { ui::put(ui::FNT_BOLD, 12, 66, 296, 30, "waiting for the meter ...", ui::DIM, ui::AL_LEFT, ui::BG); return; }
  snprintf(b, sizeof b, "%.2f", d.delta); ui::put(ui::FNT_BOLD, 12, 66, 296, 40, b, ui::FG, ui::AL_LEFT, ui::BG);
  snprintf(b, sizeof b, "%.2f", d.ref);   ui::put(ui::FNT_BOLD, 12, 146, 296, 40, b, ui::FG, ui::AL_LEFT, ui::BG);
  if (millis() - d.lastMs > 4000) say("No data from the meter for 4 s", ui::WARN);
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
  ui::put(ui::FNT_BOLD, 12, 46, 296, 26, b, ui::FG, ui::AL_LEFT, ui::BG);
  int w = session.dumpCount() * 296 / 110; if (w > 296) w = 296;
  ui::tft.fillRect(12, 91, w, 12, ui::ACCENT);
  if (session.dumpCount()) ui::put(ui::FNT_TEXT, 12, 112, 296, 20, session.dumpEntry(session.dumpCount() - 1).name, ui::DIM, ui::AL_LEFT, ui::BG);
}

// The dump list shows either the dump just read (session) or a saved file read back from the flash ring (2026-11-19:
// push on a saved dump opens it here for review; Panel goes back one level, to the saved list).
bool viewSaved = false, svFromDump = false;                    // svFromDump: opened from the dump screen, Panel goes back there
const char *svText = nullptr; uint32_t svLen = 0;               // the saved file's CSV text, in flash
uint32_t svRows = 0; int svN = 0;                               // where the data rows start, how many (no index: RAM is tight)
// One CSV field from p (quoted or not) into out; returns the position after it (at ',' or the line end).
uint32_t csvField(uint32_t p, char *out, size_t n) {
  size_t k = 0; bool q = p < svLen && svText[p] == '"';
  if (q) p++;
  while (p < svLen) {
    char c = svText[p];
    if (q) { if (c == '"') { if (p + 1 < svLen && svText[p + 1] == '"') { p++; } else { p++; q = false; continue; } } }
    else if (c == ',' || c == '\r' || c == '\n') break;
    if (k + 1 < n) out[k++] = c;
    p++;
  }
  out[k] = 0; return p;
}
void indexSaved(const dump_store::Entry &e) {                  // rows follow the "Response,Label,Value" heading: "n,label,value"
  svText = (const char *)dump_store::data(e); svLen = e.len; svN = 0;
  const char *h = "Response,Label,Value"; size_t hl = strlen(h); uint32_t p = 0;
  for (; p + hl <= svLen; p++) if (!memcmp(svText + p, h, hl)) break;
  if (p + hl > svLen) return;
  while (p < svLen && svText[p] != '\n') p++;
  svRows = ++p;
  for (; p < svLen && svN < DUMP_MAX; ) {
    if (svText[p] >= '0' && svText[p] <= '9') svN++;
    while (p < svLen && svText[p] != '\n') p++;
    p++;
  }
}
uint32_t svRowStart(int i) {                                    // the i-th data row: a short scan of a 2.5 KB file
  for (uint32_t p = svRows; p < svLen; ) {
    if (svText[p] >= '0' && svText[p] <= '9' && i-- == 0) return p;
    while (p < svLen && svText[p] != '\n') p++;
    p++;
  }
  return svLen;
}
int dumpN() { return viewSaved ? svN : session.dumpCount(); }
void dumpRowAt(int i, DumpEntry &out) {
  if (!viewSaved) { out = session.dumpEntry(i); return; }
  char num[8]; uint32_t p = csvField(svRowStart(i), num, sizeof num);
  if (p < svLen && svText[p] == ',') p++;
  p = csvField(p, out.name, sizeof out.name);
  if (p < svLen && svText[p] == ',') p++;
  csvField(p, out.value, sizeof out.value);
}

void drawDumpRow(int i) {
  int16_t y = DUMP_Y + (i - dumpTop) * DUMP_RH;
  bool on = i == dumpSel;
  ui::tft.fillRect(0, y, 312, DUMP_RH, on ? ui::ACCENT : ui::BG);
  if (i < dumpN()) {
    DumpEntry e; dumpRowAt(i, e);
    int16_t vw = ui::textWidth(ui::FNT_TEXTB, e.value); if (vw > 190) vw = 190;
    ui::put(ui::FNT_TEXTB, 6, y, 300 - vw - 8, DUMP_RH, e.name, on ? 0xFFE0 : ui::DARK_YELLOW, ui::AL_LEFT);   // labels yellow (bright on the selected blue row)
    ui::put(ui::FNT_TEXTB, 306 - vw, y, vw, DUMP_RH, e.value, ui::FG, ui::AL_RIGHT);
  }
}

// Under the list: what the highlighted value is, in plain words (st51_dump_help.h), two lines.
void drawDumpHelp() {
  ui::tft.fillRect(0, DUMP_Y + DUMP_ROWS * DUMP_RH, 320, ui::STATUS_Y - (DUMP_Y + DUMP_ROWS * DUMP_RH), ui::BG);
  if (dumpSel >= dumpN()) return;
  DumpEntry e; dumpRowAt(dumpSel, e);
  const char *h = st51Help(e.name);
  ui::wrap(ui::FNT_TEXT, 6, DUMP_Y + DUMP_ROWS * DUMP_RH + 3, 306, 20, 2, h ? h : "(no description for this value)", h ? 0x07FF : ui::DIM);
}
void drawDumpRows() {
  ui::tft.fillRect(0, DUMP_Y, 320, DUMP_ROWS * DUMP_RH, ui::BG);
  for (int i = dumpTop; i < dumpTop + DUMP_ROWS && i < dumpN(); i++) drawDumpRow(i);
  // scroll bar
  int n = dumpN();
  if (n > DUMP_ROWS) {
    int16_t h = DUMP_ROWS * DUMP_RH, th = h * DUMP_ROWS / n; if (th < 10) th = 10;
    int16_t ty = DUMP_Y + (int32_t)(h - th) * dumpTop / (n - DUMP_ROWS);
    ui::tft.fillRect(314, DUMP_Y, 4, h, ui::PANEL); ui::tft.fillRect(314, ty, 4, th, ui::DIM);
  }
}

bool turnDump(int16_t clicks) {                             // one row per click
  int n = dumpN(); if (!n) return false;
  int s = dumpSel + clicks; if (s < 0) s = 0; if (s >= n) s = n - 1;
  if (s == dumpSel) return false;
  int old = dumpSel, top = dumpTop;
  dumpSel = s;
  if (dumpSel < dumpTop) dumpTop = dumpSel;
  if (dumpSel >= dumpTop + DUMP_ROWS) dumpTop = dumpSel - DUMP_ROWS + 1;
  if (dumpTop == top) { drawDumpRow(old); drawDumpRow(dumpSel); }   // no scroll: only the two rows that change
  else drawDumpRows();
  drawDumpHelp();
  return true;
}

bool dumpSaved = false; int lastSavedSeq = 0;   // the dump on screen was saved to the ring as #lastSavedSeq
void sayDumpSaved() { char b[60]; snprintf(b, sizeof b, "Saved as #%d.  Panel: back", lastSavedSeq); say(b, ui::OK); }
void drawDumpView() {
  screen = SC_DUMP_VIEW; viewSaved = false;
  dumpSel = dumpTop = 0;
  char tag[16]; snprintf(tag, sizeof tag, "%d VALUES", session.dumpCount());
  ui::clear();
  ui::header("Diagnostics", tag, ui::OK);
  if (!session.dumpCount()) ui::banner("No values read", ui::BAD); else { drawDumpRows(); drawDumpHelp(); }
  if (dumpSaved) sayDumpSaved(); else say("Turn: scroll   Panel: back");
}

// The diagnostics CSV in the ST51 page's layout, written through a sink: the same bytes go to USB and into the flash ring.
struct CsvCtx { char ser[20]; char when[32]; };
void serialSink(void *, const char *t, size_t n) { Serial.write((const uint8_t *)t, n); }
void sinkStr(dump_store::Sink sink, void *sc, const char *t) { sink(sc, t, strlen(t)); }
void sinkField(dump_store::Sink sink, void *sc, const char *t) {
  bool q = strchr(t, ',') || strchr(t, '"');
  if (q) sink(sc, "\"", 1);
  for (; *t; t++) { if (*t == '"') sink(sc, "\"", 1); sink(sc, t, 1); }
  if (q) sink(sc, "\"", 1);
}
void generateCsv(dump_store::Sink sink, void *sc, void *gc) {
  const CsvCtx &c = *(const CsvCtx *)gc;
  sinkStr(sink, sc, "ST51 Series Controller - Table 24 Diagnostic Test Sequence\r\nExported,\""); sinkStr(sink, sc, c.when);
  sinkStr(sink, sc, "\"\r\nSource,Live instrument (9600 8N1)\r\nSerial No."); sinkStr(sink, sc, ","); sinkStr(sink, sc, c.ser);
  sinkStr(sink, sc, "\r\n\r\nResponse,Label,Value\r\n");
  for (int i = 0; i < session.dumpCount(); i++) {
    char num[12]; snprintf(num, sizeof num, "%d,", i + 1); sinkStr(sink, sc, num);
    sinkField(sink, sc, session.dumpEntry(i).name); sinkStr(sink, sc, ","); sinkField(sink, sc, session.dumpEntry(i).value); sinkStr(sink, sc, "\r\n");
  }
}
void csvContext(CsvCtx &c) {
  const Identity &id = session.identity();
  strcpy(c.ser, "unknown");
  if (id.haveSerial) strncpy(c.ser, id.serial, sizeof c.ser - 1);
  else for (int i = 0; i < session.dumpCount(); i++) {
    if (!strncmp(session.dumpEntry(i).name, "Serial", 6)) { strncpy(c.ser, session.dumpEntry(i).value, sizeof c.ser - 1); break; }
  }
  c.ser[sizeof c.ser - 1] = 0;
  board::Time t = board::now();
  if (t.valid && t.year >= 2024) snprintf(c.when, sizeof c.when, "%04u-%02u-%02u %02u:%02u:%02u", t.year, t.mon, t.day, t.h, t.m, t.s);
  else strcpy(c.when, "clock not set");                         // a clock that restarted at 2000-01-01 is not a time
}

void sendCsv() {                                // push in the dump list: stream the CSV over USB (only while a program on the PC has the port open)
  CsvCtx c; csvContext(c);
  generateCsv(serialSink, nullptr, &c);
  csvSent = true;
  board::beep2(1200, 1800, 80, 30);
}

// Every finished dump is also kept in the flash ring (named by the meter's serial number) so it can be sent later.
bool saveDump() {
  CsvCtx c; csvContext(c);
  if (!dump_store::save(c.ser, c.when, generateCsv, &c)) return false;
  usb_drive::noteNewDump();                  // the USB drive shows the new file
  dump_store::Entry e; if (dump_store::list(&e, 1) == 1) lastSavedSeq = (int)e.seq;
  return true;
}

// ---- saved dumps: the ring's files, newest first; push sends the highlighted one over USB
dump_store::Entry *const saved = dump_store::sharedList();   // shared with the fetch command and the USB drive (same files, RAM is tight)
int nSaved = 0, savedSel = 0, savedTop = 0;
uint8_t svMap[dump_store::MAX_FILES];   // row -> index in saved[]: ST51 dumps only (FS10 settings files skipped; saved[] is shared with the USB drive, so it is never reordered)
constexpr int SAVED_ROWS = 8;
int savedDrawnSel = -1;                          // the row drawn highlighted last time
void drawSavedRows(bool onlyChanged = false) {     // onlyChanged: no scroll, redraw the old and new highlighted rows only
  for (int i = 0; i < SAVED_ROWS; i++) {
    int k = savedTop + i; int16_t y = 30 + i * 21; bool on = k == savedSel;
    if (onlyChanged && k != savedSel && k != savedDrawnSel) continue;
    ui::tft.fillRect(0, y, 312, 21, on ? ui::ACCENT : ui::BG);
    if (k >= nSaved) continue;
    char r[32]; snprintf(r, sizeof r, "#%u  %.16s", (unsigned)saved[svMap[k]].seq, saved[svMap[k]].when);
    ui::put(ui::FNT_TEXTB, 6, y, 96, 21, saved[svMap[k]].serial, on ? 0xFFE0 : ui::DARK_YELLOW, ui::AL_LEFT);
    ui::put(ui::FNT_TEXTB, 100, y, 206, 21, r, ui::FG, ui::AL_RIGHT);
  }
  if (nSaved > SAVED_ROWS) {
    int16_t h = SAVED_ROWS * 21, th = h * SAVED_ROWS / nSaved; if (th < 10) th = 10;
    int16_t ty = 30 + (int32_t)(h - th) * savedTop / (nSaved - SAVED_ROWS);
    ui::tft.fillRect(314, 30, 4, h, ui::PANEL); ui::tft.fillRect(314, ty, 4, th, ui::DIM);
  }
  savedDrawnSel = savedSel;
}
void startSaved(bool keepSel = false) {
  screen = SC_SAVED; viewSaved = false;
  int sel = savedSel, top = savedTop;
  { int n = dump_store::list(saved, dump_store::MAX_FILES); nSaved = 0;
    for (int i = 0; i < n; i++) if (dump_store::isSt51(saved[i])) svMap[nSaved++] = (uint8_t)i; }
  savedSel = savedTop = 0;
  if (keepSel && sel < nSaved) { savedSel = sel; savedTop = top; }
  char tag[16]; snprintf(tag, sizeof tag, "%d FILES", nSaved);
  ui::clear(); ui::header("Saved dumps", tag, ui::OK);
  if (!nSaved) { ui::banner("No saved dumps yet", ui::DIM); say("No dumps yet.  Panel: back"); }
  else { drawSavedRows(); say("Push: review   Panel: back"); }
}
void openSaved() {                                              // push on a saved dump: its values, as the dump screen shows them
  const dump_store::Entry &e = saved[svMap[savedSel]];
  indexSaved(e); viewSaved = true;
  screen = SC_SAVED_VIEW; dumpSel = dumpTop = 0;
  char title[32]; snprintf(title, sizeof title, "#%u  %s", (unsigned)e.seq, e.serial);
  char tag[16]; snprintf(tag, sizeof tag, "%d VALUES", svN);
  ui::clear(); ui::header(title, tag, ui::OK);
  if (!svN) ui::banner("No values in this file", ui::BAD); else { drawDumpRows(); drawDumpHelp(); }
  say("Turn: scroll   Panel: back");
}

// ---- dialog
void drawEditValue() {
  char b[24]; snprintf(b, sizeof b, "%s_", ed);
  ui::put(ui::FNT_HUGE, 12, 72, 296, 50, b, ui::FG, ui::AL_LEFT, ui::BG);
  uint8_t p = (palSel + NPAL - 1) % NPAL, n = (palSel + 1) % NPAL;      // palette: previous, current (boxed), next
  ui::tft.fillRect(0, 134, 320, 56, ui::BG);
  ui::tft.fillRoundRect(112, 136, 96, 48, 8, ui::ACCENT);
  ui::put(ui::FNT_BIG, 112, 136, 96, 48, PAL[palSel], ui::FG, ui::AL_CENTER);
  ui::put(ui::FNT_BOLD, 20, 142, 84, 36, PAL[p], ui::DIM, ui::AL_RIGHT);
  ui::put(ui::FNT_BOLD, 216, 142, 84, 36, PAL[n], ui::DIM, ui::AL_LEFT);
}

void spinText(char *b, size_t n) { snprintf(b, n, "%.1f", spinV); }

void drawSpinValue() {
  char b[16]; spinText(b, sizeof b);
  ui::tft.fillRoundRect(8, 78, 304, 60, 8, ui::PANEL);
  ui::put(ui::FNT_HUGE, 8, 78, 304, 60, b, ui::FG, ui::AL_CENTER);
}

void drawDialogSpin() {
  dview = DV_EDIT; spinMode = true;
  ui::clear(); ui::header(dlgTitle, "VALUE", ui::FG, dlgBar);
  if (ynCtx[0]) {                                            // what the value is now, then the label for the number below
    ui::put(ui::FNT_BOLD, 12, 28, 296, 24, ynCtx, ui::FG, ui::AL_LEFT);
    ui::put(ui::FNT_TEXTB, 12, 54, 296, 20, "New value:", ui::DARK_YELLOW, ui::AL_LEFT);
  } else ui::wrap(ui::FNT_BOLD, 12, 32, 296, 22, 2, lastReply.prompt, ui::FG);
  drawSpinValue();
  ui::wrap(ui::FNT_TEXT, 12, 148, 296, 16, 3, "Slow turns change the value by 0.1. Spin faster for bigger steps. Hold the knob to type digits instead.", ui::DIM);
  say("Turn: set   Push: send   Panel: cancel");
}

void drawDialogDigits() {
  dview = DV_EDIT; spinMode = false;
  ui::clear(); ui::header(dlgTitle, lastReply.kind == K_PASSCODE ? "CODE" : "DIGITS", ui::FG, dlgBar);
  if (ynCtx[0] && lastReply.kind == K_VALUE) ui::put(ui::FNT_BOLD, 12, 28, 296, 24, ynCtx, ui::FG, ui::AL_LEFT);
  else ui::wrap(ui::FNT_BOLD, 12, 32, 296, 22, 1, lastReply.prompt, ui::FG);
  drawEditValue();
  say(lastReply.kind == K_PASSCODE ? "Push: add or SEND   Panel: cancel" : "Push: add/SEND   Hold: spin");
}

void askAbandon();
// Panel on a dialog: the leave question, unless the meter has no ESC there (V, K, Z); then the note.
void leaveOrNote() {
  if (!noEsc()) { askAbandon(); return; }
  if (dview == DV_YESNO) noEscNote(); else ui::status("No ESC here: answer each question.", ui::WARN);
}

void drawDialogWait() {
  dview = DV_WAIT;
  ui::clear();
  ui::header(dlgTitle, "WAIT", ui::FG, dlgBar);
  ui::banner("Waiting for the meter ...", ui::DIM);
  say("Panel: abandon");
}

// Output trim (the meter's L, 2026-11-19): while the meter says "Hit 'U' to inc / Hit 'P' to dec", the knob sends
// U (clockwise) or P, one per detent, and a push sends ENTER (keep the value). From the FCI cal procedure
// 19EN000050 Appendix 2 (firmware 3.x); not yet seen on a 6.05 meter.
bool replyHas(const Info &r, const char *needle) {
  for (int i = 0; i < r.nLines; i++) if (strstr(r.lines[i], needle)) return true;
  return strstr(r.prompt, needle) != nullptr;
}
// Which DAC the meter is trimming, from its "SpanDAC0: 3260" style line: 20 mA (span) or 4 mA (zero) on DAC0 (the 4-20 mA
// output, flow or temperature set); DAC1 is the 0-10 V output, which this input cannot measure (NAN).
char trimDac[16] = ""; float trimTarget = NAN;   // trimDac e.g. "SpanIDAC0"
bool autoTrim = false; uint16_t autoSteps = 0; uint32_t trimReplyMs = 0, trimDrawMs = 0;
constexpr float TRIM_TOL = 0.004f;              // mA: one DAC count is about 0.006 mA
constexpr uint16_t TRIM_SETTLE_MS = 500, TRIM_MAX_STEPS = 400;
void noteTrimDac(const Info &r) {
  // 6.05 names them SpanIDAC0 ... TZeroIDAC1 (D dump); the 3.x procedure says SpanDAC0 ...: both are matched, T first.
  static const char *const DACS[] = { "TSpanIDAC0", "TZeroIDAC0", "TSpanIDAC1", "TZeroIDAC1", "SpanIDAC0", "ZeroIDAC0", "SpanIDAC1", "ZeroIDAC1",
                                      "TSpanDAC0", "TZeroDAC0", "TSpanDAC1", "TZeroDAC1", "SpanDAC0", "ZeroDAC0", "SpanDAC1", "ZeroDAC1" };
  for (const char *d : DACS) if (replyHas(r, d)) {
    strncpy(trimDac, d, sizeof trimDac - 1);
    trimTarget = strstr(d, "DAC1") ? NAN : strstr(d, "Span") ? 20.0f : 4.0f;
    return;
  }
}
void trimModeLine(int state, const char *msg = nullptr);
void drawTrimLive() {
  char b[40];
  float ma = board::loopmA();
  snprintf(b, sizeof b, "%.3f mA", ma);
  ui::put(ui::FNT_HUGE, 12, 96, 296, 50, isnan(trimTarget) ? "-- V" : b, ui::FG, ui::AL_LEFT, ui::BG);
  if (isnan(trimTarget)) snprintf(b, sizeof b, "0-10 V output: not measured here");
  else snprintf(b, sizeof b, "Target %.3f mA   error %+.3f", trimTarget, ma - trimTarget);
  bool ok = !isnan(trimTarget) && fabsf(ma - trimTarget) <= TRIM_TOL;
  ui::put(ui::FNT_TEXTB, 12, 150, 296, 18, b, ok ? ui::OK : ui::DIM, ui::AL_LEFT, ui::BG);
}
void drawTrim(const Info &r) {
  dview = DV_TRIM;
  trimReplyMs = millis();
  ui::clear(); ui::header(dlgTitle, autoTrim ? "AUTO" : "TRIM", ui::FG, dlgBar);
  char b[48];
  snprintf(b, sizeof b, "%s%s", trimDac[0] ? trimDac : "Output", trimDac[0] == 'T' ? "  (temperature)" : trimDac[0] ? "  (flow)" : "");
  ui::put(ui::FNT_BOLD, 12, 34, 296, 22, b, ui::FG, ui::AL_LEFT);
  ui::put(ui::FNT_TEXT, 12, 60, 296, 16, board::settings().calValid ? "M12 4-20 mA input (calibrated)"
                                                                     : "M12 input NOT calibrated (Service)", 
          board::settings().calValid ? ui::DIM : ui::WARN, ui::AL_LEFT);
  drawTrimLive();
  trimModeLine(autoTrim ? 1 : 0);
}
// 2026-11-19 (user: "AUTO is not obvious"): a large line says what the knob does now, and the status line under it.
// state 0 = by hand, 1 = auto adjusting, 2 = on target, 3 = stopped (msg)
void trimModeLine(int state, const char *msg) {
  const char *big; uint16_t c; const char *st;
  if (isnan(trimTarget)) { big = "0-10 V: not measured here"; c = ui::DIM; st = "Push: keep, then answer No"; }
  else switch (state) {
    case 1:  big = "Auto adjusting ...";        c = ui::WARN; st = "Panel: stop"; break;
    case 2:  big = "On target";                 c = ui::OK;   st = "Push: keep"; break;
    case 3:  big = msg;                          c = ui::BAD;  st = "Hold: auto adjust   Turn: U / P   Push: keep"; break;
    default: big = "Hold knob: auto adjust"; c = ui::FG;   st = "Turn: U / P by hand   Push: keep"; break;
  }
  ui::put(ui::FNT_BOLD, 12, 174, 296, 24, big, c, ui::AL_LEFT, ui::BG);
  say(st, state == 2 ? ui::OK : ui::DIM);
}
// Called from run(): live reading, and the automatic trim (one U or P per meter reply, after it settles).
void serviceTrim() {
  uint32_t t = millis();
  if (t - trimDrawMs >= 250) { trimDrawMs = t; drawTrimLive(); }
  if (!autoTrim || isnan(trimTarget) || t - trimReplyMs < TRIM_SETTLE_MS) return;
  float err = board::loopmA() - trimTarget;
  if (fabsf(err) <= TRIM_TOL) { autoTrim = false; board::beep(1800, 60); drawTrim(lastReply); trimModeLine(2); return; }
  if (++autoSteps > TRIM_MAX_STEPS) { autoTrim = false; board::beep(300, 200); trimModeLine(3, "Stopped: check the adapter"); return; }
  if (board::loopmA() < 1.0f) { autoTrim = false; board::beep(300, 200); trimModeLine(3, "No current on M12: check it"); return; }
  session.sendKey(err < 0 ? 'U' : 'P'); trimReplyMs = t;   // raw key: the meter steps at once (no CR, which would end the trim)
}

void showReply(const Info &r) {                 // the meter said something: show the matching control
  passMenu = false;
  if (dlgCmd == 'L') noteTrimDac(r);
  if (dlgCmd == 'L' && (replyHas(r, "Hit 'U'") || replyHas(r, "Hit 'P'") || replyHas(r, "to inc") || replyHas(r, "to dec"))) {
    if (dview != DV_TRIM) {
      drawTrim(r);
      // 2026-11-19 (bench): after Y the meter keeps driving the flow value (4 mA at no flow) until the first U / P, then
      // jumps to the DAC being trimmed. U then P (net zero counts) makes it switch now, so the screen shows the real
      // starting current and the first click is a real step. 4-20 mA values only (a P at the bottom of 0-10 V could clip).
      if (!isnan(trimTarget)) { session.sendKey('U'); session.sendKey('P'); }
      trimReplyMs = millis();
    } else trimReplyMs = millis();   // already trimming: the meter repeating its hint after a key
    return;
  }
  // 2026-11-19 (hardware): while trimming, anything that is not a new question (the echo of U / P, a value line) keeps the trim screen
  if (dlgCmd == 'L' && dview == DV_TRIM && r.kind != K_YESNO && r.kind != K_PROMPT && r.kind != K_MENU && r.kind != K_CONTINUE &&
      r.kind != K_VALUE && r.kind != K_PASSCODE) return;
  if (r.kind != K_YESNO && r.kind != K_VALUE) ynCtx[0] = 0;
  switch (r.kind) {
    case K_PROMPT:                              // back at the letter menu: the dialog is over
      toMenu(); return;
    case K_MENU:
      if (r.nOptions >= 2 && r.nOptions <= 3) {              // a short menu (E/M ...): the meter's own text first, then the choices
        for (int i = 0; i < r.nOptions; i++) {
          snprintf(optText[i], sizeof optText[i], "%s  %s", r.options[i].key, r.options[i].label);
          strcpy(optKey[i], r.options[i].key); passItems[i] = optText[i];
        }
        dview = DV_CHOOSE;
        ui::clear(); ui::header(dlgTitle, "MENU", ui::FG, dlgBar);
        int first_ = r.nLines > 4 ? r.nLines - 4 : 0; int16_t y = 34;
        for (int i = first_; i < r.nLines; i++, y += 22) {
          char b[LINE_LEN]; strncpy(b, r.lines[i], sizeof b - 1); b[sizeof b - 1] = 0;
          size_t l = strlen(b); if (l && b[l - 1] == '>') b[l - 1] = 0;
          ui::put(ui::FNT_BOLD, 12, y, 296, 22, b, ui::FG, ui::AL_LEFT);
        }
        setChoices(passItems, r.nOptions, 0, y + 6 < 96 ? 96 : y + 6, 28);
        say("Turn: choose   Push: send   Panel: cancel");
        return;
      }
      for (int i = 0; i < r.nOptions; i++) {
        snprintf(optText[i], sizeof optText[i], "%s  %s", r.options[i].key, r.options[i].label);
        strcpy(optKey[i], r.options[i].key); optPtr[i] = optText[i];
      }
      mDlg.count = r.nOptions; mDlg.selected = 0; mDlg.top = 0;
      dview = DV_MENU;
      ui::clear(); ui::header(dlgTitle, "MENU", ui::FG, dlgBar); ui::menuDraw(mDlg, true);
      say(r.prompt[0] ? r.prompt : "Turn: choose   Push: send   Panel: cancel");
      return;
    case K_YESNO:
      pickMode = false; dview = DV_YESNO;
      ynCtx[0] = 0;
      for (int i = 0; i + 1 < r.nLines; i++) {                // everything above the question line itself
        if (i) strncat(ynCtx, " ", sizeof ynCtx - strlen(ynCtx) - 1);
        strncat(ynCtx, r.lines[i], sizeof ynCtx - strlen(ynCtx) - 1);
      }
      ui::clear(); ui::header(dlgTitle, "Y/N", ui::FG, dlgBar);
      drawYnLines(r, 5);                                      // every line the meter printed (a menu may show the current setting above its question)
      if (noEsc()) { noEscNote(); say("Turn: (Y) (N)  Push: send"); } else say("(Y) (N) (ESC)  Push: send  Panel: cancel");
      return;
    case K_PASSCODE: {
      if (!kAutoPass && (dlgCmd == 'Z' || dlgCmd == 'F' || dlgCmd == 'S' || dlgCmd == 'W' || dlgCmd == 'K' || dlgCmd == 'Y' || dlgCmd == 'L')) {
        kAutoPass = true;                                      // the command was chosen, so its password is no choice: Z F S W L take 639, K Y take 357
        sendAnswer(dlgCmd == 'K' || dlgCmd == 'Y' ? "357" : "639"); return;
      }
      static const struct { const char *code, *what; } KNOWN[2] = { { "639", "Flow set-up (Z)" }, { "357", "Command line (Y)" } };
      uint8_t first = dlgCmd == 'Z' ? 0 : 1;                // the one that belongs to this command comes first
      for (int i = 0; i < 2; i++) {
        const auto &k = KNOWN[(first + i) % 2];
        snprintf(optText[i], sizeof optText[i], "%s  %s", k.code, (dlgCmd == 'K' && i == 0) ? "Cal parameters (K)" : k.what);
        strcpy(optKey[i], k.code); optPtr[i] = optText[i];
      }
      strcpy(optText[2], "Type another code ..."); optKey[2][0] = 0; optPtr[2] = optText[2];
      dview = DV_PASS;
      ui::clear(); ui::header(dlgTitle, "CODE", ui::FG, dlgBar);
      {                                                       // what the meter printed, as it printed it
        int first_ = r.nLines > 3 ? r.nLines - 3 : 0; int16_t y = 34;
        for (int i = first_; i < r.nLines; i++, y += 22) ui::put(ui::FNT_BOLD, 12, y, 296, 22, r.lines[i], ui::FG, ui::AL_LEFT);
        passItems[0] = optText[0]; passItems[1] = optText[1]; passItems[2] = optText[2];
        setChoices(passItems, 3, 0, y + 6 < 84 ? 84 : y + 6, 28);
      }
      if (dlgCmd == 'K') ui::status("Leaving K can reset the Z set-up", ui::WARN);   // seen on the ST75 (not on every meter): units, line size, 4-20 mA go to defaults even if every answer is No
      else say("Password asked.  Push: send");
      return;
    }
    case K_VALUE: {
      int pick = 0; const char *at = strstr(r.prompt, "Enter ");
      if (at && strstr(r.prompt, " to make") && sscanf(at, "Enter %d to make", &pick) == 1) {   // V: "<the option>  Enter 2 to make the selection#" (ENTER shows the next option)
        snprintf(pickKey, sizeof pickKey, "%d", pick); pickMode = true;
        dview = DV_YESNO;                                                 // same look as every Y/N: the highlight starts on (N) (it changes nothing)
        ui::clear(); ui::header(dlgTitle, "PICK", ui::FG, dlgBar);
        int16_t y = 34;
        for (int i = 0; i < r.nLines && i < 4; i++) {
          if (!strncmp(r.lines[i], "Enter ", 6)) break;
          ui::put(ui::FNT_BOLD, 12, y, 296, 24, r.lines[i], ui::FG, ui::AL_LEFT); y += 26;
        }
        ui::put(ui::FNT_TEXTB, 12, y, 124, 24, "Use this one?", ui::FG, ui::AL_LEFT);
        ynY = y - 1; ch.items = YN_ITEMS; ch.n = noEsc() ? 2 : 3; ch.sel = 1; drawYn();
        if (noEsc()) { noEscNote(); say("Turn: (Y) (N)  Push: send"); } else say("(Y) (N) (ESC)  Push: send  Panel: cancel");
        return;
      }
      spinV = 0; edLen = 0; ed[0] = 0; palSel = 1;
      drawDialogSpin();
      return;
    }
    default:                                    // continue / reading / pair / unknown / empty: show the text and actions
      dview = DV_TEXT;
      ui::clear();
      ui::header(dlgTitle, r.kind == K_EMPTY ? "NO REPLY" : "TEXT", ui::FG, dlgBar);
      if (r.kind == K_EMPTY) ui::put(ui::FNT_BOLD, 12, 34, 296, 24, "No reply from the meter.", ui::BAD, ui::AL_LEFT);
      else if (r.kind == K_READING) {              // the meter went back to live flow: the dialog is over
        ui::put(ui::FNT_BOLD, 12, 34, 296, 24, dlgCmd == 'Z' ? "Completed Z entry." : "Done: live flow again", ui::FG, ui::AL_LEFT);
        if (dlgCmd == 'Z') {                                  // the live stream the meter goes to after Z: boxed and labelled
          ui::put(ui::FNT_TEXTB, 12, 62, 296, 16, "Live stream", ui::DARK_YELLOW, ui::AL_LEFT);
          ui::tft.drawRoundRect(8, 80, 304, 66, 6, ui::ACCENT);
        }
        for (int i = 0; i < r.nReadings && i < 3; i++) { char b[40]; snprintf(b, sizeof b, "%.3f %s", r.readings[i].value, r.readings[i].unit); ui::put(ui::FNT_TEXTB, 12, (dlgCmd == 'Z' ? 88 : 84) + i * 20, 296, 20, b, ui::DIM, ui::AL_LEFT); }
      }
      else if (r.kind == K_CONTINUE) ui::wrap(ui::FNT_BOLD, 12, 34, 296, 22, 3, r.prompt, ui::FG);
      else for (int i = 0; i < r.nLines && i < 5; i++) ui::put(ui::FNT_TEXTB, 12, 34 + i * 20, 296, 20, r.lines[i], ui::FG, ui::AL_LEFT);
      if (r.kind == K_READING && dlgCmd == 'Z') setChoices(Z_BACK_ITEMS, 1, 0, 150, 24);
      else if (r.kind == K_READING) setChoices(READING_ITEMS, 1, 0, 150, 24);
      else { ch.items = TEXT_ITEMS; ch.n = noEsc() ? 1 : 2; ch.sel = 0; contY = 160; drawCont(); }
      say(r.kind == K_READING && dlgCmd == 'Z' ? "Push: back to main menu" : r.kind == K_READING ? "Push: back to the meter menu" : "Push: send   Panel: cancel");
      return;
  }
}

void askAbandon() {
  dview = DV_ABANDON;
  ui::clear(); ui::header("Leave this dialog?", "ASK", ui::FG, dlgBar);
  ui::wrap(ui::FNT_TEXTB, 12, 34, 296, 20, 4, "The meter keeps the settings it already has. Nothing more is sent except ESC.", ui::FG);
  setChoices(ABANDON_ITEMS, 2, 0, 130, 28);
  say("Turn: choose   Push: confirm");
}

void startDialog(const char *cmd, const char *title) {
  screen = SC_DIALOG;
  kAutoPass = false; ynCtx[0] = 0;
  strncpy(dlgTitle, title, sizeof dlgTitle - 1); dlgTitle[sizeof dlgTitle - 1] = 0;
  dlgCmd = cmd[0]; dlgBar = cmd[0] == 'L' ? ui::WARN : riskBar(cmd[0]);   // the meter's L (output trim) is a 639 item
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

// "Input mode?" instead of "menu: >": an older FCI meter. The session has already put it back in normal operation.
const char *const AF88_ITEMS[] = { "Yes, open AF88 / AF89", "No, go back" };
void drawAf88Found() {
  screen = SC_AF88;
  ui::clear(); ui::header("Not an ST51", "FOUND", ui::WARN);
  ui::put(ui::FNT_BOLD, 12, 32, 296, 24, "Is this an AF88 or AF89?", ui::FG, ui::AL_LEFT);
  ui::wrap(ui::FNT_TEXT, 12, 60, 296, 17, 3, "It answered \"Input mode?\". Other older meters, such as the ST98, use the same prompt: check the label.", 0xC618);
  setChoices(AF88_ITEMS, 2, 0, 124, 28);
  say("Push: confirm   Panel: products");
}

void afterConnect() {
  switch (session.conn()) {
    case Session::C_INPUT_MODE: setModeKey = 0; drawAf88Found(); board::beep2(1200, 1800, 80, 30); break;
    case Session::C_READY:
      if (setModeKey) { setModeKey = 0; drawLeft("No mode menu", "This meter did not show a mode menu, so it was left as it is.", true); }
      else toMenu();
      break;
    case Session::C_MODE_MENU:
      if (setModeKey) {                                       // the mode menu is up: send the chosen mode; the meter then stops answering
        char k[2] = { setModeKey, 0 }; bool hart = setModeKey == '3'; setModeKey = 0;
        session.send(k);
        modeChanged = false; origMode = 0;
        drawLeft(hart ? "Meter left in HART" : "Meter left in Modbus", "It no longer answers on this port. Switch it back to RS-232 from its mode menu to talk to it again.", false);
      }
      else if (rs232Agreed) { drawConnect("Switching to RS-232 ..."); session.chooseRs232(); }
      else drawModeAsk();
      break;
    case Session::C_STUCK: stuckScreen(); break;
    case Session::C_NO_REPLY:
      failScreen("No answer from the meter", "Nothing came back to ENTER, or to ESC then ENTER."); break;
    default:                                                  // the meter is in the middle of a dialog (the board restarted, or the user left): pick it up where it is
      if (session.reply().kind != K_EMPTY && session.reply().nLines) {
        strncpy(dlgTitle, "Meter dialog", sizeof dlgTitle - 1); screen = SC_DIALOG; lastReply = session.reply(); showReply(lastReply);
      } else failScreen("Unexpected reply", "(no text)");
      break;
  }
}

// ---------------------------------------------------------------- App hooks
#ifdef FCI_DEV
bool devExtra(const char *line);
#endif
void enter() {
  Serial1.begin(9600, SERIAL_8N1);
  rtt_tee::begin(); rtt_tee::meterTag("ST>");      // so the J-Link logger can attach before any traffic
  csvSent = false; histN = 0; lastGroups = 0;
#ifdef FCI_DEV
  fetch_proto::setExtra(devExtra);
#endif
  backPending = false;
  mMain.selected = mMain.top = 0;      // every visit starts at the top of the menus
  startConnect();
}

void leave() {
  if (session.op() == Session::OP_MONITOR) { Serial1.write('\r'); rtt_tee::byte(rtt_tee::UC, '\r'); }   // best effort: stop the T stream
  Serial1.flush(); delay(3);                  // end() drops bytes still going out, and flush() returns before the last one has left
  Serial1.end();
  board::led(false, false, false);
}

#ifdef FCI_DEV
// DEVELOPMENT BUILDS ONLY (-DFCI_DEV): "CLI <command>" over USB runs one raw command-line command on the meter and prints its reply.
bool devWaiting = false;
bool devExtra(const char *line) {
  if (strncasecmp(line, "CLI ", 4)) return false;
  if (session.op() != Session::OP_IDLE || screen != SC_MENU) { Serial.print("CLIREPLY BUSY (the controller must be on the ST51 menu)\r\nEND\r\n"); return true; }
  session.cliCommand(line + 4); devWaiting = true; return true;
}
#endif

void techDone();                  // Advanced: defined with the Advanced screens
void run() {
#ifdef FCI_DEV
  if (devWaiting && session.op() == Session::OP_IDLE) { devWaiting = false; Serial.print("CLIREPLY "); Serial.print(session.cliText()); Serial.print("\r\nEND\r\n"); }
#endif
  fetch_proto::service();                    // a PC can list and fetch the saved dumps over USB
  rtt_tee::service();                       // closes RTT log lines that have gone quiet
  session.service();
  uint32_t now = millis();
  if (session.conn() == Session::C_STUCK && session.op() == Session::OP_IDLE && screen != SC_FAIL) { stuckScreen(); return; }   // from any screen
  if (backPending) {                                                                           // Panel pressed during a read
    if (session.op() == Session::OP_IDLE) { backPending = false; if (screen == SC_CAL) toMenu(); else toMenu(); return; }
    if (millis() - backAt > 6000) { backPending = false; session.abort(); startConnect(); return; }   // the meter never finished: reconnect (ENTER leaves the command line)
  }
  switch (screen) {
    case SC_CONNECT:
      if (session.op() != Session::OP_IDLE) break;
      if (escSent) { escSent = false; session.clearReplyFlag(); session.connect(); break; }     // ESC went out: now ENTER
      if (session.result() != Session::R_NONE) afterConnect();
      break;
    case SC_MONITOR:
      if (now - lastDraw >= 200) { lastDraw = now; updateMonitor(); }
      break;
    case SC_DELTA:
      if (now - lastDraw >= 200) { lastDraw = now; updateDelta(); }
      break;
    case SC_STOPPING:
      if (session.op() == Session::OP_IDLE) toMenu();
      break;
    case SC_CAL:
      if (!calShown && session.op() == Session::OP_IDLE && session.result() != Session::R_NONE) {
        calShown = true;
        if (session.result() == Session::R_OK) { drawCalRows(); say("Read only.  Turn: scroll  Panel: back", ui::DIM); }
        else say("No answer from the CLI.  Panel: back", ui::WARN);
      }
      break;
    case SC_TECH_BUSY:
      if (session.op() == Session::OP_IDLE && session.result() != Session::R_NONE) techDone();
      break;
    case SC_LIVE_WAIT:                                                    // the serial is read once, before the first Live flow
      if (session.op() == Session::OP_IDLE && session.result() != Session::R_NONE) startLive();
      break;
    case SC_DUMP_RUN:
      if (now - lastDraw >= 150) { lastDraw = now; updateDumpRun(); }
      if (session.op() == Session::OP_IDLE && session.dumpDone()) {
        csvSent = false; dumpSaved = false; drawDumpView();
        if (session.dumpNote()[0]) { char b[50]; snprintf(b, sizeof b, "Stopped: %s", session.dumpNote()); say(b, ui::WARN); }
        else if (session.dumpCount() > 0) {                                         // a finished dump is kept in the flash ring
          if (saveDump()) { dumpSaved = true; sayDumpSaved(); }   // just says so: reviewing is done from Saved dumps   // the file on the USB drive ends in _<number>.csv
          else say("Could not save to drive", ui::WARN);
        }
      }
      break;
    case SC_DIALOG:
      if (session.op() == Session::OP_IDLE && session.replyFresh()) {      // also a later part of a reply (the meter's warning, then its question)
        lastReply = session.reply(); session.clearReplyFlag(); showReply(lastReply);
      }
      else if (dview == DV_TRIM && session.op() == Session::OP_IDLE) serviceTrim();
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
      if (e.type == board::EV_TURN) { if (ui::menuTurn(mDlg, e.clicks)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS && mDlg.count) {
        board::beep(1500, 30);
        if (passMenu && mDlg.selected == mDlg.count - 1) { passMenu = false; edLen = 0; ed[0] = 0; palSel = 1; drawDialogDigits(); }   // type another code
        else sendAnswer(optKey[mDlg.selected]);
      }
      else if (e.type == board::EV_PANEL) leaveOrNote();
      break;
    case DV_YESNO:
      if (e.type == board::EV_TURN) { if (turnYn(e.clicks)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS) { board::beep(1500, 30); if (ch.sel == 2) { abandon(); break; } sendAnswer(pickMode ? (ch.sel == 0 ? pickKey : "") : ch.sel == 0 ? "Y" : lastReply.enterIsNo ? "" : "N"); }
      else if (e.type == board::EV_PANEL) leaveOrNote();
      break;
    case DV_PASS:
      if (e.type == board::EV_TURN) { if (turnChoices(e.clicks)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS) {
        board::beep(1500, 30);
        if (ch.sel == 2) { edLen = 0; ed[0] = 0; palSel = 1; drawDialogDigits(); }       // type another code
        else sendAnswer(optKey[ch.sel]);
      }
      else if (e.type == board::EV_PANEL) leaveOrNote();
      break;
    case DV_CHOOSE:
      if (e.type == board::EV_TURN) { if (turnChoices(e.clicks)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS) { board::beep(1500, 30); sendAnswer(optKey[ch.sel]); }
      else if (e.type == board::EV_PANEL) leaveOrNote();
      break;
    case DV_EDIT:
      if (spinMode) {
        if (e.type == board::EV_FINE) {
          // Slow turns retain 0.1 precision; faster turns cover larger ranges.
          float v = spinV + e.clicks * numericStep(e.rate, false);
          v = roundf(v * 10.0f) / 10.0f;                                                   // always on the 0.1 grid
          if (v > SPIN_MAX) v = SPIN_MAX;
          if (v < 0) v = 0;                                                                  // Z items are never negative
          spinV = v; drawSpinValue();
        } else if (e.type == board::EV_PRESS) { char b[16]; spinText(b, sizeof b); board::beep(1500, 30); sendAnswer(b); }
        else if (e.type == board::EV_LONG) { spinText(ed, sizeof ed); edLen = (uint8_t)strlen(ed); palSel = 0; board::beep(1800, 20); drawDialogDigits(); }
        else if (e.type == board::EV_PANEL) leaveOrNote();
        break;
      }
      if (e.type == board::EV_LONG && lastReply.kind == K_VALUE) {                          // back to spinning
        char *end; float v = strtof(ed, &end); spinV = (edLen && end != ed) ? roundf(v * 10.0f) / 10.0f : 0.0f;
        board::beep(1800, 20); drawDialogSpin(); break;
      }
      if (e.type == board::EV_TURN) { int p = ((int)palSel + e.clicks) % NPAL; if (p < 0) p += NPAL; palSel = (uint8_t)p; drawEditValue(); board::beep(2400, 2); }
      else if (e.type == board::EV_PRESS) {
        const char *it = PAL[palSel];
        if (!strcmp(it, "SEND")) { if (edLen) { board::beep(1500, 30); sendAnswer(ed); } else board::beep(300, 100); }
        else if (!strcmp(it, "DEL")) { if (edLen) ed[--edLen] = 0; drawEditValue(); }
        else if (edLen < sizeof ed - 1) { ed[edLen++] = it[0]; ed[edLen] = 0; drawEditValue(); board::beep(1800, 10); }
      } else if (e.type == board::EV_PANEL) leaveOrNote();
      break;
    case DV_TEXT:
      if (e.type == board::EV_TURN) { if (lastReply.kind == K_READING ? turnChoices(e.clicks) : turnCont(e.clicks)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS) { board::beep(1500, 30); if (ch.sel == 0) sendAnswer(""); else abandon(); }
      else if (e.type == board::EV_PANEL) { if (lastReply.kind == K_READING) sendAnswer(""); else leaveOrNote(); }   // live flow: ENTER, never ESC
      break;
    case DV_TRIM:                                                           // one U or P per event; the next waits for the meter's reply
      if (autoTrim) { if (e.type == board::EV_PANEL) { autoTrim = false; drawTrim(lastReply); } break; }
      if (e.type == board::EV_LONG && !isnan(trimTarget)) { autoTrim = true; autoSteps = 0; board::beep(1800, 30); drawTrim(lastReply); }
      else if (e.type == board::EV_TURN && e.clicks) {                     // one raw U / P per detent, no CR (a CR keeps the value and ends the trim)
        board::beep(2400, 3);
        for (int i = 0; i < abs(e.clicks) && i < 10; i++) session.sendKey(e.clicks > 0 ? 'U' : 'P');
        trimReplyMs = millis();
      }
      else if (e.type == board::EV_PRESS) { board::beep(1500, 30); autoTrim = false; sendAnswer(""); }
      else if (e.type == board::EV_PANEL) leaveOrNote();
      break;
    case DV_ABANDON:
      if (e.type == board::EV_TURN) { if (turnChoices(e.clicks)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS) { if (ch.sel == 1) abandon(); else showReply(lastReply); }
      else if (e.type == board::EV_PANEL) showReply(lastReply);
      break;
  }
}

// ---- Advanced (Y): the flow factor and the Delta R slope and offset, written through the command line
// (Y, 357, then one command). Read the value, set it with the knob (it accelerates), confirm Yes, write it, read it back.
const char *const TECH_ITEMS[] = { "Flow factor (FF)", "DeltaR slope (DS)", "DeltaR offset (DF)" };
ui::Menu mTech = { TECH_ITEMS, 3, 0, 0, true, 0 };
struct TechVar { const char *name, *read, *write; bool negative; };
const TechVar TECH[3] = {
  { "Flow factor",    "RFF", "WFF", false },             // never negative
  { "DeltaR slope",   "RDS", "WDS", true },
  { "DeltaR offset",  "RDF", "WDF", true } };
const char *const TECH_YN[] = { "Yes, write it", "No, go back" };
const char *const TECH_BACK[] = { "Back to the list" };
enum TechOp : uint8_t { TO_READ, TO_WRITE, TO_VERIFY };
TechOp techOp = TO_READ;
int techIdx = 0;
float techCur = 0, techNew = 0, techGot = 0;
bool techOk = false;
char techMsg[64] = "";

// The first number in a command-line reply ("13.884269 | Enter Cmd:"); false if there is none.
bool parseFloatReply(const char *t, float &out) {
  for (const char *p = t; *p; p++) {
    if (!(isdigit((unsigned char)*p) || *p == '-' || *p == '.')) continue;
    if (p > t && isalnum((unsigned char)p[-1])) continue;
    char *e; float v = strtof(p, &e);
    if (e != p) { out = v; return true; }
  }
  return false;
}

void drawTechList() {                                   // red alert: the Advanced items change calibration values
  screen = SC_TECH_LIST;
  mTech.selColour = ui::BAD;
  ui::clear(); ui::header("Advanced (Y)", "", ui::OK, ui::BAD);
  ui::menuDraw(mTech, true);
  say("Turn: choose   Push: open   Panel: back");
}

void drawTechValue() {
  const TechVar &v = TECH[techIdx];
  screen = SC_TECH_VALUE;
  ui::clear(); ui::header(v.name, "VALUE", ui::FG, ui::WARN);
  char b[24];
  // the current value: dim, no box (it is not being changed)
  ui::put(ui::FNT_TEXTB, 12, 34, 150, 22, "Now", ui::DIM, ui::AL_LEFT, ui::BG);
  snprintf(b, sizeof b, "%.5f", techCur); ui::put(ui::FNT_BOLD, 150, 30, 158, 30, b, ui::DIM, ui::AL_RIGHT, ui::BG);
  // the new value: the field being changed, boxed with the active border, like the number editor
  ui::put(ui::FNT_TEXTB, 12, 78, 296, 20, "New value:", ui::DARK_YELLOW, ui::AL_LEFT, ui::BG);
  ui::tft.fillRoundRect(8, 100, 304, 60, 8, ui::PANEL);
  ui::tft.drawRoundRect(8, 100, 304, 60, 8, ui::ACCENT);
  ui::tft.drawRoundRect(9, 101, 302, 58, 7, ui::ACCENT);
  snprintf(b, sizeof b, "%.5f", techNew); ui::put(ui::FNT_HUGE, 8, 100, 304, 60, b, ui::FG, ui::AL_CENTER);
  say("Turn: change   Push: next   Panel: back");
}

void drawTechType() {
  screen = SC_TECH_TYPE;
  ui::clear(); ui::header(TECH[techIdx].name, "TYPE", ui::FG, ui::WARN);
  edLen = 0; ed[0] = 0; palSel = 1;                                      // start empty, on the first digit
  drawEditValue();
  say("Push: add or SEND   Panel: cancel");
}

void drawTechConfirm() {
  const TechVar &v = TECH[techIdx];
  screen = SC_TECH_CONFIRM;
  ui::clear(); ui::header(v.name, "CONFIRM", ui::FG, ui::WARN);
  char b[64]; snprintf(b, sizeof b, "Write %.5f to the meter? It was %.5f.", techNew, techCur);
  ui::wrap(ui::FNT_BOLD, 12, 34, 296, 22, 2, b, ui::FG);
  setChoices(TECH_YN, 2, 1, 110, 28);                  // (No) is the highlight: the safe answer
  say("Turn: choose   Push: send   Panel: back");
}

void drawTechResult() {
  screen = SC_TECH_RESULT;
  ui::clear(); ui::header(TECH[techIdx].name, techOk ? "DONE" : "CHECK", ui::FG, ui::WARN);
  ui::wrap(ui::FNT_BOLD, 12, 34, 296, 22, 3, techMsg, techOk ? ui::OK : ui::WARN);
  setChoices(TECH_BACK, 1, 0, 150, 28);
  say("Push: back to the list");
}

void techFail(const char *msg) {
  techOk = false; snprintf(techMsg, sizeof techMsg, "%s", msg);
  drawTechResult();
}

void techStart(int i) {
  techIdx = i; techOp = TO_READ; screen = SC_TECH_BUSY;
  ui::clear(); ui::header(TECH[i].name, "READ", ui::FG, ui::WARN);
  say("Reading the meter ...");
  session.cliCommand(TECH[i].read);
}

void techWrite() {
  char cmd[32]; snprintf(cmd, sizeof cmd, "%s %.7f", TECH[techIdx].write, techNew);   // 7 decimals: a read value written back is not changed
  techOp = TO_WRITE; screen = SC_TECH_BUSY;
  ui::clear(); ui::header(TECH[techIdx].name, "WRITE", ui::FG, ui::WARN);
  say("Writing to the meter ...");
  session.cliWriteWithPassword(cmd, "639");                    // the meter asks a password before a write; 639 is tried first
}

// The command-line operation has finished: decide the next step.
void techDone() {
  const TechVar &v = TECH[techIdx];
  float got = 0;
  if (techOp == TO_READ) {
    if (session.result() != Session::R_OK || !parseFloatReply(session.cliText(), got)) { techFail("No value from the meter."); return; }
    techCur = techNew = got;
    drawTechValue();
    return;
  }
  if (techOp == TO_WRITE) {
    if (session.result() != Session::R_OK) { techFail("The meter did not answer the write. Nothing was confirmed."); return; }
    if (session.cliPasswordRefused()) { techFail("The meter refused password 639 for the write. Nothing was written."); return; }   // a read-back would only show the old value
    techOp = TO_VERIFY; screen = SC_TECH_BUSY;
    ui::clear(); ui::header(v.name, "CHECK", ui::FG, ui::WARN);
    say("Reading it back ...");
    session.cliCommand(v.read);
    return;
  }
  // TO_VERIFY: the read-back must match what was written (the meter's number format differs in the last digit)
  bool read = session.result() == Session::R_OK && parseFloatReply(session.cliText(), got);
  techGot = read ? got : 0;
  techOk = read && fabsf(got - techNew) <= 1e-4f + 1e-5f * fabsf(techNew);
  if (techOk) { techCur = techNew; snprintf(techMsg, sizeof techMsg, "Written. The meter reads %.5f.", got); }
  else if (read) snprintf(techMsg, sizeof techMsg, "Mismatch: the meter reads %.5f, not %.5f.", got, techNew);
  else snprintf(techMsg, sizeof techMsg, "Written, but the read-back did not answer.");
  drawTechResult();
}

// One menu key. L Live flow, D Diagnostics dump, Z Flow set-up; the rest are the meter's own commands or ours (see MAIN_KEYS).
void pressMenuKey(char k, const char *title) {
  switch (k) {
    case 'L':
      if (session.identity().haveSerial) startLive();
      else { screen = SC_LIVE_WAIT; drawConnect("Reading the serial number ..."); session.readIdentity(); }
      break;
    case 'D': screen = SC_DUMP_RUN; drawDumpRun(); session.startDump(); break;
    case 'K': startDialog("K", "Cal Parameters (K)"); break;
    case 'Y': drawTechList(); break;                // straight to the meter's own question; the Z-reset warning sits on the password screen
    case '#': startSaved(); break;
    case 'C': startCal(); break;
    case 'B': drawDelta(); session.startDelta(); break;
    case 'M': modeFromExit = false; drawModeSet(); break;
    case 'N':                                                              // warm reset: confirm first, the meter may not ask
      screen = SC_WARM; warnKey = 'N';
      ui::clear(); ui::header("Warm reset", "CONFIRM", ui::WARN);
      ui::wrap(ui::FNT_BOLD, 12, 34, 296, 22, 2, "Re-initialises the meter.", ui::FG);
      setChoices(WARM_ITEMS, 2, 0, 110, 28);
      say("Push: confirm   Panel: back");
      break;
    case 'O':                                                              // the meter's L: what it does and what to connect, first
      screen = SC_WARM; warnKey = 'O';
      ui::clear(); ui::header("Output trim (L)", "639", ui::FG, ui::WARN);
      ui::wrap(ui::FNT_TEXT, 12, 32, 296, 16, 7,
               "Trims the meter's 4-20 mA output (flow, then temperature) on this controller's 4-20 mA "
               "input. Connect the meter's 4-20 mA output to the M12 port with the trim adapter. "
               "Hold = auto, turn = by hand, push = keep.", ui::FG);
      setChoices(TRIM_ITEMS, 2, 0, 150, 28);
      say("Push: confirm   Panel: back");
      break;
    default: { char key[2] = { k, 0 }; startDialog(key, title); } break;   // Z, S, W, V, F
  }
}

void input(board::Event e) {
  switch (screen) {
    case SC_CONNECT:
      break;                                                   // wait; the panel button leaves the product (main.cpp)
    case SC_AF88:
      if (e.type == board::EV_TURN) { if (turnChoices(e.clicks)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS) { board::beep(1500, 30); if (ch.sel == 0) openProduct(PRODUCT_AF88); else failScreen("Not an ST51", "The meter answered \"Input mode?\" and was put back in normal operation."); }
      break;
    case SC_MODE_ASK:
      if (e.type == board::EV_TURN) turnChoices(e.clicks);
      else if (e.type == board::EV_PRESS) {
        if (ch.sel <= 2) {
          origMode = ch.sel == 0 ? 'H' : ch.sel == 1 ? 'M' : 0;
          rs232Agreed = true; modeChanged = true; screen = SC_CONNECT; drawConnect("Switching to RS-232 ..."); session.chooseRs232();
        }
        else failScreen("Not in RS-232 mode", "Nothing was changed on the meter.");
      }
      break;
    case SC_FAIL:
      if (e.type == board::EV_TURN) { if (turnChoices(e.clicks)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS) { if (ch.sel == 1) { savedFromFail = true; startSaved(); } else startConnect(); }
      break;
    case SC_MODE_SET:
      if (e.type == board::EV_TURN) turnChoices(e.clicks);
      else if (e.type == board::EV_PANEL) { if (modeFromExit) toMenu(); else toMenu(); }
      else if (e.type == board::EV_PRESS) {
        board::beep(1500, 30);
        if (ch.sel == 2) {                                                  // stay in RS-232
          modeChanged = false;
          if (modeFromExit) drawLeft("Meter left in RS-232", "It keeps answering here.", false); else toMenu();
        } else {
          setModeKey = ch.sel == 0 ? '3' : '2';
          escSent = true; screen = SC_CONNECT; drawConnect("Setting the meter mode ..."); session.sendEsc();
        }
      }
      break;
    case SC_LEFT:
      if (e.type == board::EV_PRESS && leftCanTalk) toMenu();
      break;
    case SC_SAVED:
      if (e.type == board::EV_TURN && nSaved) {
        int t = savedSel + e.clicks; if (t < 0) t = 0; if (t >= nSaved) t = nSaved - 1;
        if (t != savedSel) {
          int top = savedTop;
          savedSel = t; if (savedSel < savedTop) savedTop = savedSel; if (savedSel >= savedTop + SAVED_ROWS) savedTop = savedSel - SAVED_ROWS + 1;
          drawSavedRows(top == savedTop); board::beep(2400, 3);
        }
      } else if (e.type == board::EV_PRESS && nSaved) {
        board::beep(1500, 30); openSaved();
      } else if (e.type == board::EV_PANEL) { if (savedFromFail) { savedFromFail = false; failScreen(failL1, failL2); } else toMenu(); }
      break;
    case SC_CAL:
      if (e.type == board::EV_TURN) {
        int t = calTop + e.clicks; if (t < 0) t = 0; if (t > Session::CAL_N - CAL_ROWS) t = Session::CAL_N - CAL_ROWS;
        if (t != calTop && session.op() == Session::OP_IDLE) { calTop = t; drawCalRows(); board::beep(2400, 3); }
      } else if (e.type == board::EV_PANEL) { if (session.op() == Session::OP_IDLE) toMenu(); else { backPending = true; backAt = millis(); say("Leaving ...", ui::DIM); } }
      break;
    case SC_MENU:
      if (e.type == board::EV_PANEL) { modeFromExit = true; drawModeSet(); }   // only reaches here when the meter was switched to RS-232 (atTop is false then): offer to put it back
      else if (e.type == board::EV_TURN) { if (ui::menuTurn(mMain, e.clicks)) { mainMenuColour(); ui::menuDraw(mMain, true); board::beep(2400, 3); } }
      else if (e.type == board::EV_PRESS && session.op() == Session::OP_IDLE) {
        board::beep(1500, 30);
        pressMenuKey(MAIN_KEYS[mMain.selected], MAIN_ITEMS[mMain.selected]);
      }
      break;
    case SC_WARM:
      if (e.type == board::EV_TURN) turnChoices(e.clicks);
      else if (e.type == board::EV_PANEL) toMenu();
      else if (e.type == board::EV_PRESS) {
        if (ch.sel != 1) toMenu();
        else if (warnKey == 'K') startDialog("K", "Cal Parameters (K)");
        else if (warnKey == 'O') { trimDac[0] = 0; trimTarget = NAN; autoTrim = false; startDialog("L", "Output trim (L)"); }
        else startDialog("N", "Warm Reset (N)");
      }
      break;
    case SC_LIVE_WAIT:
      if (e.type == board::EV_PANEL && session.op() == Session::OP_IDLE) toMenu();
      break;
    case SC_TECH_LIST:
      if (e.type == board::EV_TURN) { if (ui::menuTurn(mTech, e.clicks)) board::beep(2400, 3); }
      else if (e.type == board::EV_PANEL) toMenu();
      else if (e.type == board::EV_PRESS && session.op() == Session::OP_IDLE) {
        board::beep(1500, 30);
        techStart(mTech.selected);
      }
      break;
    case SC_TECH_BUSY:
      break;                                                   // a few seconds; Panel waits for the meter
    case SC_TECH_VALUE:
      if (e.type == board::EV_TURN) {
        const TechVar &v = TECH[techIdx];
        techNew += e.clicks * numericStep(e.rate, true); // fine trim through whole-unit changes
        techNew = roundf(techNew * 100000.0f) / 100000.0f;               // stay on the 0.00001 grid
        if (!v.negative && techNew < 0) techNew = 0;
        if (techNew > 9999.0f) techNew = 9999.0f;
        if (techNew < -9999.0f) techNew = -9999.0f;
        drawTechValue(); board::beep(2400, 2);
      }
      else if (e.type == board::EV_PRESS) { board::beep(1500, 30); drawTechConfirm(); }
      else if (e.type == board::EV_LONG) { board::beep(1800, 20); drawTechType(); }
      else if (e.type == board::EV_PANEL) drawTechList();
      break;
    case SC_TECH_TYPE:
      if (e.type == board::EV_TURN) { int p = ((int)palSel + e.clicks) % NPAL; if (p < 0) p += NPAL; palSel = (uint8_t)p; drawEditValue(); board::beep(2400, 2); }
      else if (e.type == board::EV_PRESS) {
        const char *it = PAL[palSel];
        if (!strcmp(it, "SEND")) {
          char *end; float v = strtof(ed, &end);
          if (!edLen || end == ed) { board::beep(300, 100); return; }
          if (!TECH[techIdx].negative && v < 0) v = 0;
          if (v > 9999.0f) v = 9999.0f; if (v < -9999.0f) v = -9999.0f;
          techNew = roundf(v * 100000.0f) / 100000.0f;
          board::beep(1500, 30); drawTechValue();
        }
        else if (!strcmp(it, "DEL")) { if (edLen) ed[--edLen] = 0; drawEditValue(); }
        else if (edLen < sizeof ed - 1) { ed[edLen++] = it[0]; ed[edLen] = 0; drawEditValue(); board::beep(1800, 10); }
      }
      else if (e.type == board::EV_PANEL) drawTechValue();                  // leave the typed value unchanged
      break;
    case SC_TECH_CONFIRM:
      if (e.type == board::EV_TURN) { if (turnChoices(e.clicks)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS) { board::beep(1500, 30); if (ch.sel == 0) techWrite(); else drawTechValue(); }
      else if (e.type == board::EV_PANEL) drawTechValue();
      break;
    case SC_TECH_RESULT:
      if (e.type == board::EV_PRESS || e.type == board::EV_PANEL) drawTechList();
      break;
    case SC_MONITOR:
      if (e.type == board::EV_PANEL) { screen = SC_STOPPING; ui::banner("Stopping ...", ui::DIM); session.stopMonitor(); }
      break;
    case SC_DELTA:
      if (e.type == board::EV_PANEL) { screen = SC_STOPPING; ui::banner("Stopping ...", ui::DIM); session.stopDelta(); }
      break;
    case SC_STOPPING:
      break;
    case SC_DUMP_RUN:
      if (e.type == board::EV_PANEL) { session.cancelDump(); ui::banner("Cancelling ...", ui::DIM); }
      break;
    case SC_SAVED_VIEW:                                                   // reviewing a saved dump: Panel goes back one level
      if (e.type == board::EV_TURN) { if (turnDump(e.clicks)) board::beep(2400, 2); }
      else if (e.type == board::EV_PANEL) { if (svFromDump) { svFromDump = false; drawDumpView(); } else startSaved(true); }
      break;
    case SC_DUMP_VIEW:
      if (e.type == board::EV_TURN) { if (turnDump(e.clicks)) board::beep(2400, 2); }
      else if (e.type == board::EV_PANEL) toMenu();
      break;
    case SC_DIALOG:
      dialogInput(e);
      break;
  }
}

}  // namespace

const App appSt51 = { "ST51 (FC88)", enter, leave, run, input,
                      []() { return screen == SC_CONNECT || screen == SC_MODE_ASK || screen == SC_AF88 || screen == SC_FAIL || screen == SC_LEFT || (screen == SC_MENU && !modeChanged); } };

st51::DumpEntry *st51::sharedDumpBuffer() { return session.dumpBuffer(); }
