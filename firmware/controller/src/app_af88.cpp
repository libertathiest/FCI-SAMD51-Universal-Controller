// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// AF88 / AF89 meter, READ ONLY: live flow (T) and the diagnostics dump (D), saved as a CSV on the FCI-UC drive.
// Protocol work is in af88_session.* (host test: tests/run_af88_session_test.sh). Written from FCI manual 003182 Rev. A;
// not yet tried on a real meter (2026-12-21).
// The meter is left in normal operation (T) whenever this product is idle or closed.

#include "app.h"
#include "af88_session.h"
#include "dump_store.h"
#include "fetch_proto.h"
#include "rtt_tee.h"
#include "ui.h"
#include "usb_drive.h"
#include <stdio.h>
#include <string.h>

namespace {
using namespace af88;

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
Session &session() { static Session s(Io{ nullptr, portRead, portWrite, portNow }, st51::sharedDumpBuffer()); return s; }

enum Screen : uint8_t { SC_CONNECT, SC_FAIL, SC_MENU, SC_LIVE, SC_RUN, SC_VIEW };
Screen screen = SC_CONNECT;
bool saved = false, isSt51 = false;
unsigned savedSeq = 0;
int sel = 0, top = 0, shownRows = -1;
uint32_t lastDraw = 0;

const char *const ITEMS[] = { "Live flow (T)", "Diagnostics dump (D)" };
ui::Menu menu = { ITEMS, 2, 0, 0, true, 0 };

ui::Field fFlow = { 8, 50, 0, 0, ui::FG, "", ui::FNT_BIG, 304, 46, ui::AL_LEFT };
ui::Field fInfo = { 8, 110, 0, 0, ui::FG, "", ui::FNT_BOLD, 304, 30, ui::AL_LEFT };

void startConnect() {
  screen = SC_CONNECT;
  ui::clear(); ui::header("AF88 / AF89", "RS-232", ui::OK);
  ui::banner("Connecting ...", ui::DIM);
  ui::status("Panel: back to products", ui::DIM);
  session().connect();
}

void toMenu() {
  screen = SC_MENU;
  ui::clear(); ui::header("AF88 / AF89", "READ ONLY", ui::OK);
  ui::menuDraw(menu, true);
  ui::status("Push: open   Panel: products", ui::DIM);
}

void failScreen() {
  screen = SC_FAIL; isSt51 = session().conn() == Session::C_ST51;
  const char *l1 = "No answer from the meter";
  const char *l2 = "Check the cable (RJ11 jack P1 on the AF88 board) and that the meter has power. If the meter was just switched on, "
                   "give it a few seconds.";
  switch (session().conn()) {
    case Session::C_ST51: l1 = "This is an ST51 type meter"; l2 = "It answered with the ST51 menu prompt. Push to open the ST51 product."; break;
    case Session::C_QUESTION: l1 = "Meter is at a question";
      l2 = "A menu was left half-finished. Nothing was answered from here, because the answer could change the calibration. Finish it with "
           "the FC88, or switch the meter's power off and on."; break;
    case Session::C_ODD: l1 = "Unexpected reply"; l2 = "Something answered, but not with \"Input mode?\". It may be another meter type."; break;
    default: break;
  }
  ui::clear(); ui::header("AF88 / AF89", isSt51 ? "ST51" : "NO LINK", isSt51 ? ui::WARN : ui::BAD);
  ui::put(ui::FNT_BOLD, 12, 34, 296, 24, l1, ui::FG, ui::AL_LEFT);
  ui::wrap(ui::FNT_TEXT, 12, 66, 296, 18, 6, l2, 0xC618);
  ui::status(isSt51 ? "Push: open ST51   Panel: products" : "Push: try again   Panel: products", ui::DIM);
}

// ---- live: the meter's own text
void startLive() {
  screen = SC_LIVE;
  ui::clear(); ui::header("Live flow (T)", "", ui::OK);
  ui::fieldReset(fFlow); ui::fieldReset(fInfo);
  ui::status("Panel: back", ui::DIM);
  session().startMonitor();
}
void updateLive() {
  const Session &s = session();
  ui::field(fFlow, s.flowLine()[0] ? s.flowLine() : "--");
  ui::field(fInfo, s.lines() ? s.infoLine() : "waiting for the meter ...");
  if (millis() - s.lastLineMs() > 5000) ui::status("No data from the meter for 5 s", ui::WARN); else ui::status("Panel: back", ui::DIM);
}

// ---- dump
void startRun() {
  screen = SC_RUN; shownRows = -1;
  ui::clear(); ui::header("Diagnostics dump", "READING", ui::WARN);
  ui::tft.drawRect(11, 90, 298, 14, ui::PANEL);
  ui::wrap(ui::FNT_TEXT, 12, 146, 296, 18, 3, "The meter runs its heater self test first. It does not meter flow or totalize during the dump.", ui::DIM);
  ui::status("Panel: cancel", ui::DIM);
  session().startDump();
}
void updateRun() {
  int n = session().rowCount();
  if (n == shownRows) return;
  shownRows = n;
  char b[32]; if (n) snprintf(b, sizeof b, "%d values read", n); else strcpy(b, "Starting ...");
  ui::put(ui::FNT_BOLD, 12, 46, 296, 26, b, ui::FG, ui::AL_LEFT, ui::BG);
  int w = n * 296 / N_EXPECTED; if (w > 296) w = 296;
  ui::tft.fillRect(12, 91, w, 12, ui::ACCENT);
}

struct CsvCtx { char when[24]; };
void str(dump_store::Sink sink, void *sc, const char *t) { sink(sc, t, strlen(t)); }
void quoted(dump_store::Sink sink, void *sc, const char *t) {
  bool q = strchr(t, ',') || strchr(t, '"');
  if (q) sink(sc, "\"", 1);
  for (; *t; t++) { if (*t == '"') sink(sc, "\"", 1); sink(sc, t, 1); }
  if (q) sink(sc, "\"", 1);
}
void generateCsv(dump_store::Sink sink, void *sc, void *gc) {      // the ST51 file's layout, so the same tools can read it
  const Session &s = session();
  str(sink, sc, "AF88 / AF89 - Diagnostic Test Sequence (D)\r\nExported,\""); str(sink, sc, ((const CsvCtx *)gc)->when);
  str(sink, sc, "\"\r\nSource,Live instrument (9600 8N1)\r\nSerial No.,not reported by the meter\r\nManual names not reported,\"");
  bool first = true;
  for (int i = 0; i < N_EXPECTED; i++) if (!s.reported(expectedName(i))) { if (!first) str(sink, sc, " "); str(sink, sc, expectedName(i)); first = false; }
  str(sink, sc, "\"\r\n\r\nResponse,Label,Value\r\n");
  for (int i = 0; i < s.rowCount(); i++) {
    char num[12]; snprintf(num, sizeof num, "%d,", i + 1); str(sink, sc, num);
    quoted(sink, sc, s.row(i).name); str(sink, sc, ","); quoted(sink, sc, s.row(i).value); str(sink, sc, "\r\n");
  }
}
void saveDump() {
  CsvCtx c; board::Time t = board::now();
  if (t.valid && t.year >= 2024) snprintf(c.when, sizeof c.when, "%04u-%02u-%02u %02u:%02u:%02u", t.year % 10000u, t.mon % 100u, t.day % 100u, t.h % 100u, t.m % 100u, t.s % 100u);
  else strcpy(c.when, "clock not set");
  saved = dump_store::save(dump_store::AF88_TAG, c.when, generateCsv, &c);
  if (!saved) return;
  usb_drive::noteNewDump();
  dump_store::Entry e; if (dump_store::list(&e, 1) == 1) savedSeq = (unsigned)e.seq;
}

constexpr int ROWS = 6; constexpr int16_t Y0 = 30, RH = 21;
void drawRows() {
  const Session &s = session();
  ui::tft.fillRect(0, Y0, 320, ui::STATUS_Y - Y0, ui::BG);
  for (int i = 0; i < ROWS && top + i < s.rowCount(); i++) {
    const DumpEntry &e = s.row(top + i); int16_t y = Y0 + i * RH; bool on = top + i == sel;
    if (on) ui::tft.fillRect(0, y, 312, RH, ui::ACCENT);
    ui::put(ui::FNT_TEXTB, 6, y, 120, RH, e.name, on ? 0xFFE0 : ui::DARK_YELLOW, ui::AL_LEFT);
    ui::put(ui::FNT_TEXTB, 130, y, 176, RH, e.value, ui::FG, ui::AL_RIGHT);
  }
  int n = s.rowCount();
  if (n > ROWS) {
    int16_t h = ROWS * RH, th = h * ROWS / n; if (th < 10) th = 10;
    ui::tft.fillRect(314, Y0, 4, h, ui::PANEL); ui::tft.fillRect(314, Y0 + (int32_t)(h - th) * top / (n - ROWS), 4, th, ui::DIM);
  }
  if (sel < n) { const char *t = help(s.row(sel).name); ui::wrap(ui::FNT_TEXT, 6, Y0 + ROWS * RH + 3, 306, 20, 2, t ? t : "(not described in the manual)", t ? 0x07FF : ui::DIM); }
}
void drawView() {
  const Session &s = session();
  screen = SC_VIEW; sel = top = 0;
  char tag[16]; snprintf(tag, sizeof tag, "%d VALUES", s.rowCount());
  ui::clear(); ui::header("AF88 dump", s.complete() ? tag : "INCOMPLETE", s.complete() ? ui::OK : ui::BAD);
  if (s.rowCount()) drawRows(); else ui::banner("No values read", ui::BAD);
  char b[60];
  if (!s.complete()) snprintf(b, sizeof b, "Not saved: %s", s.note());
  else if (!saved) strcpy(b, "Could not save the file.  Panel: back");
  else if (s.missing()) snprintf(b, sizeof b, "Saved #%u. %d of the manual's names missing", savedSeq, s.missing());
  else snprintf(b, sizeof b, "Saved as #%u.  Panel: back", savedSeq);
  ui::status(b, s.complete() && saved && !s.missing() ? ui::OK : ui::WARN);
}

// ---------------------------------------------------------------- App hooks
void enter() {
  Serial1.begin(9600, SERIAL_8N1);
  rtt_tee::begin(); rtt_tee::meterTag("AF>");
  menu.selected = menu.top = 0;
  startConnect();
}

void leave() {
  Session &s = session();
  if (s.op() == Session::OP_DUMP) {              // knob + panel held during a dump: step the meter out of D before letting go of it
    s.cancelDump();
    ui::banner("Restoring the meter", ui::DIM); ui::flushAll();
    for (uint32_t t0 = millis(); s.op() != Session::OP_IDLE && millis() - t0 < 30000; ) { board::service(); s.service(); yield(); }
  } else if (s.op() == Session::OP_CONNECT) portWrite(nullptr, "T\r", 2);   // the ENTER already sent may have stopped the metering
  s.stopMonitor();
  Serial1.flush(); delay(3);                      // end() drops bytes still going out, and flush() returns before the last one has left
  Serial1.end();
  board::led(false, false, false);
}

void run() {
  fetch_proto::service();
  rtt_tee::service();
  Session &s = session();
  s.service();
  uint32_t now = millis();
  switch (screen) {
    case SC_CONNECT: if (s.op() == Session::OP_IDLE) { if (s.conn() == Session::C_READY) toMenu(); else failScreen(); } break;
    case SC_LIVE: if (now - lastDraw >= 200) { lastDraw = now; updateLive(); } break;
    case SC_RUN:
      if (s.op() != Session::OP_IDLE) { if (now - lastDraw >= 200) { lastDraw = now; if (!s.cancelled()) updateRun(); } break; }
      if (s.cancelled()) { toMenu(); break; }
      if (!s.complete() && s.conn() != Session::C_READY) { failScreen(); break; }   // no prompt: D was never sent
      saved = false; if (s.complete()) saveDump();
      if (s.complete()) board::beep2(1200, 1800, 80, 30); else board::beep(300, 200);
      drawView();
      break;
    default: break;
  }
}

void input(board::Event e) {
  switch (screen) {
    case SC_FAIL:
      if (e.type == board::EV_PRESS) { board::beep(1500, 30); if (isSt51) openProduct(PRODUCT_ST51); else startConnect(); }
      break;
    case SC_MENU:
      if (e.type == board::EV_TURN) { if (ui::menuTurn(menu, e.clicks)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS) { board::beep(1500, 30); if (menu.selected == 0) startLive(); else startRun(); }
      break;
    case SC_LIVE: if (e.type == board::EV_PANEL) { session().stopMonitor(); toMenu(); } break;
    case SC_RUN:
      if (e.type == board::EV_PANEL && !session().cancelled()) { session().cancelDump(); ui::banner("Cancelling: finishing the list ...", ui::DIM); ui::status("The meter has no way out of D but the end", ui::DIM); }
      break;
    case SC_VIEW:
      if (e.type == board::EV_PANEL) toMenu();
      else if (e.type == board::EV_TURN && session().rowCount()) {
        int s = sel + e.clicks, n = session().rowCount(); if (s < 0) s = 0; if (s >= n) s = n - 1;
        if (s != sel) { sel = s; if (sel < top) top = sel; if (sel >= top + ROWS) top = sel - ROWS + 1; drawRows(); board::beep(2400, 2); }
      }
      break;
    default: break;
  }
}

}  // namespace

const App appAf88 = { "AF88 / AF89", enter, leave, run, input,
                      []() { return screen == SC_CONNECT || screen == SC_FAIL || screen == SC_MENU; } };
