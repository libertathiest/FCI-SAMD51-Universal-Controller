// Host test: the ST51 session logic against the simulated meter, over a throttled loopback "serial port".
//   cd firmware/controller && c++ -std=c++11 -Wall -Isrc tools/test_st51_session.cpp src/st51_session.cpp src/st51_parse.cpp \
//       src/st51_meter_model.cpp -o /tmp/test_st51s -lm && /tmp/test_st51s
#include "st51_session.h"
#include "st51_meter_model.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
using namespace st51;

struct Loop {
  st51sim::Meter meter; uint32_t clock = 0, lastByte = 0;
  Loop(const st51sim::Config &c) : meter(c) {}
};
static size_t rd(void *c, char *b, size_t max) {            // 1 byte per millisecond, like 9600 baud
  Loop *l = (Loop *)c; if (l->clock - l->lastByte < 1) return 0;
  char t[1]; size_t n = l->meter.take(t, 1, l->clock); if (n) { b[0] = t[0]; l->lastByte = l->clock; } (void)max; return n;
}
static void wr(void *c, const char *b, size_t n) { Loop *l = (Loop *)c; for (size_t i = 0; i < n; i++) l->meter.feed(b[i], l->clock); }
static uint32_t nowf(void *c) { return ((Loop *)c)->clock; }

static int fails = 0;
#define CHECK(cond, ...) do { bool ok_ = (cond); printf("%s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

static bool run(Loop &l, Session &s, uint32_t maxMs) {      // until the operation finishes
  for (uint32_t t = 0; t < maxMs; t++) { l.clock++; s.service(); if (s.op() == Session::OP_IDLE) return true; }
  return false;
}
static void runFor(Loop &l, Session &s, uint32_t ms) { for (uint32_t t = 0; t < ms; t++) { l.clock++; s.service(); } }
static Io portOf(Loop &l) { Io p; p.ctx = &l; p.read = rd; p.write = wr; p.now = nowf; return p; }

int main() {
  // 1. already at the letter menu
  { Loop l{st51sim::Config()}; Session s(portOf(l)); s.connect(); bool d = run(l, s, 3000);
    CHECK(d && s.conn() == Session::C_READY && s.result() == Session::R_OK, "connect at letter menu -> READY (%lu ms)", (unsigned long)l.clock); }

  // 2. meter in HART/Modbus (silent): ESC then ENTER shows the mode menu; agree to RS-232
  { st51sim::Config c; c.startAtLetterMenu = false; Loop l{c}; Session s(portOf(l)); s.connect(); bool d = run(l, s, 5000);
    CHECK(d && s.conn() == Session::C_MODE_MENU, "silent meter -> ESC,ENTER -> mode menu (%lu ms)", (unsigned long)l.clock);
    CHECK(s.reply().kind == K_MENU && s.reply().nOptions == 5, "  mode menu has 5 options (got %d)", s.reply().nOptions);
    s.chooseRs232(); d = run(l, s, 5000);
    CHECK(d && s.conn() == Session::C_READY && l.meter.state() == st51sim::Meter::S_LETTER, "  choose RS-232 -> letter menu (%lu ms)", (unsigned long)l.clock); }

  // 3. mode menu is already showing (first ENTER prints it)
  { st51sim::Config c; c.startAtLetterMenu = false; Loop l{c}; Session s(portOf(l));
    l.meter.feed(0x1B, 0); s.connect(); bool d = run(l, s, 3000);
    CHECK(d && s.conn() == Session::C_MODE_MENU, "meter already at mode menu -> MODE_MENU"); }

  // 4. meter left streaming T by a previous session
  { Loop l{st51sim::Config()}; Session s(portOf(l)); wr(&l, "T\r", 2); runFor(l, s, 100); s.connect(); bool d = run(l, s, 5000);
    CHECK(d && s.conn() == Session::C_READY, "meter was streaming T -> ENTER walks back -> READY (%lu ms)", (unsigned long)l.clock); }

  // 5. meter left in the middle of D
  { Loop l{st51sim::Config()}; Session s(portOf(l)); wr(&l, "D\r", 2); runFor(l, s, 300); s.connect(); bool d = run(l, s, 8000);
    CHECK(d && s.conn() == Session::C_READY, "meter was mid-D -> READY (%lu ms, state %d)", (unsigned long)l.clock, (int)l.meter.state()); }

  // 6. no answer at all and no mode menu
  { st51sim::Config c; c.startAtLetterMenu = false; Loop l{c}; l.meter.feed('x', 0); Session s(portOf(l));
    // a meter that ignores even ESC would be a dead cable; the model always answers ESC, so cut the wire instead
    Io p = portOf(l); p.read = [](void *, char *, size_t) -> size_t { return 0; };
    Session dead(p); dead.connect(); bool d = run(l, dead, 6000);
    CHECK(d && dead.conn() == Session::C_NO_REPLY && dead.result() == Session::R_FAILED, "dead line -> NO_REPLY (%lu ms)", (unsigned long)l.clock); }

  // 7. identity through the command line
  { Loop l{st51sim::Config()}; Session s(portOf(l)); s.connect(); run(l, s, 3000); s.readIdentity(); bool d = run(l, s, 8000);
    const Identity &id = s.identity();
    CHECK(d && s.result() == Session::R_OK, "identity read finished (%lu ms)", (unsigned long)l.clock);
    CHECK(id.haveSerial && !strcmp(id.serial, "000000-A"), "  serial [%s]", id.serial);
    CHECK(id.haveUnits && id.unitsCode == 1 && !strcmp(unitsName(id.unitsCode), "SCFM"), "  units %d = %s", id.unitsCode, unitsName(id.unitsCode));
    CHECK(id.haveLine && fabsf(id.lineSize - 16.0f) < 1e-3f, "  line size %.3f", id.lineSize);
    CHECK(id.haveCmin && fabsf(id.cmin - 100.0f) < 1e-3f && id.haveCmax && fabsf(id.cmax - 4300.0f) < 1e-2f, "  4-20 mA range %.1f .. %.1f", id.cmin, id.cmax);
    CHECK(s.conn() == Session::C_READY && l.meter.state() == st51sim::Meter::S_LETTER, "  back at the letter menu"); }

  // 7b. the Cal Flow Data fields, read only (the simulator's values are invented; the real answers are checked on the meter)
  { Loop l{st51sim::Config()}; Session s(portOf(l)); s.connect(); run(l, s, 3000); s.readCal(); bool d = run(l, s, 12000);
    CHECK(d && s.result() == Session::R_OK && s.calDone(), "cal read finished (%lu ms)", (unsigned long)l.clock);
    bool all = true; for (int i = 0; i < Session::CAL_N; i++) if (!s.calValue(i)[0] || s.calValue(i)[0] == '?') all = false;
    CHECK(all, "  all %d fields have a value", Session::CAL_N);
    CHECK(!strcmp(s.calLabel(0), "MinFlow") && !strcmp(s.calValue(0), "13.884269") && !strcmp(s.calLabel(13), "C2[5]") && !strcmp(s.calValue(13), "0.625000"),
          "  first %s = %s, last %s = %s", s.calLabel(0), s.calValue(0), s.calLabel(13), s.calValue(13));
    CHECK(l.meter.zWrites() == 0 && l.meter.state() == st51sim::Meter::S_LETTER && s.conn() == Session::C_READY, "  nothing written, meter back at the letter menu"); }

  // 8. monitor (T stream), then leave
  { Loop l{st51sim::Config()}; Session s(portOf(l)); s.connect(); run(l, s, 3000); s.startMonitor(); runFor(l, s, 6000);
    const Monitor &m = s.monitor();
    CHECK(m.groups >= 10 && m.groups <= 14, "monitor saw %lu groups in 6 s (about 2 per second)", (unsigned long)m.groups);
    CHECK(!strcmp(m.unit, "SCFM") && m.flow > 500 && m.flow < 4000, "  flow %.3f %s", m.flow, m.unit);
    CHECK(m.temp > 85 && m.temp < 87, "  temperature %.1f", m.temp);
    CHECK(m.total > 228, "  totalizer %.1f", m.total);
    CHECK(!s.monitorStale(2000), "  stream is fresh");
    s.stopMonitor(); bool d = run(l, s, 5000);
    CHECK(d && s.conn() == Session::C_READY && l.meter.state() == st51sim::Meter::S_LETTER, "  one ENTER leaves T -> menu (%lu ms)", (unsigned long)l.clock); }

  // 9. the whole D dump
  { Loop l{st51sim::Config()}; Session s(portOf(l)); s.connect(); run(l, s, 3000); uint32_t t0 = l.clock; s.startDump(); bool d = run(l, s, 60000);
    CHECK(d && s.dumpDone() && s.result() == Session::R_OK, "dump finished in %lu ms of simulated time", (unsigned long)(l.clock - t0));
    CHECK(s.dumpCount() == 104, "  %d parameters read (expected 104)", s.dumpCount());
    CHECK(s.dumpCount() > 0 && !strcmp(s.dumpEntry(0).name, "S/W Version") && !strcmp(s.dumpEntry(0).value, "6.05"), "  first: [%s] = [%s]", s.dumpEntry(0).name, s.dumpEntry(0).value);
    CHECK(s.dumpCount() == 104 && !strcmp(s.dumpEntry(2).name, "Cmin Flow") && !strcmp(s.dumpEntry(2).value, "100.00000"), "  third: [%s] = [%s]", s.dumpEntry(2).name, s.dumpEntry(2).value);
    CHECK(s.dumpCount() == 104 && !strcmp(s.dumpEntry(103).name, "Model #"), "  last: [%s] = [%s]", s.dumpEntry(103).name, s.dumpEntry(103).value);
    CHECK(s.dumpCount() == 104 && !strcmp(s.dumpEntry(102).value, "000000-A"), "  serial field NUL padding stripped: [%s]", s.dumpEntry(102).value);
    CHECK(s.conn() == Session::C_READY && l.meter.state() == st51sim::Meter::S_LETTER, "  meter back at the letter menu"); }

  // 9b. the real meter's first T group can come late after the last parameter: that is the end of the dump, not "stopped answering"
  { st51sim::Config c; c.tDelayMs = 900; Loop l{c}; Session s(portOf(l)); s.connect(); run(l, s, 3000); s.startDump(); bool d = run(l, s, 60000);
    CHECK(d && s.result() == Session::R_OK && s.dumpCount() == 104 && !s.dumpNote()[0] && s.conn() == Session::C_READY, "dump with a late first T group: %d parameters, note [%s], back at the menu", s.dumpCount(), s.dumpNote()); }

  // 10. cancel a dump part way
  { Loop l{st51sim::Config()}; Session s(portOf(l)); s.connect(); run(l, s, 3000); s.startDump(); runFor(l, s, 1500); s.cancelDump(); bool d = run(l, s, 8000);
    CHECK(d && s.conn() == Session::C_READY && s.dumpCount() > 5 && s.dumpCount() < 104, "cancelled dump after %d parameters, back at menu", s.dumpCount()); }

  // 11. the Z dialog as recorded on a real ST75 (password 639), answered No to everything: only the units step writes, and it zeroes CMaxflow
  { Loop l{st51sim::Config()}; Session s(portOf(l)); s.connect(); run(l, s, 3000);
    s.send("Z"); run(l, s, 3000);   CHECK(s.reply().kind == K_PASSCODE, "Z -> %s", kindName(s.reply().kind));
    s.send("639"); run(l, s, 3000); CHECK(s.reply().kind == K_UNKNOWN && s.reply().nLines == 3, "639 -> the warning (%s, %d lines)", kindName(s.reply().kind), s.reply().nLines);
    s.clearReplyFlag(); runFor(l, s, 5000);
    CHECK(s.replyFresh() && s.reply().kind == K_MENU && s.reply().nOptions == 2, "  4 s later the E/M question -> %s, %d options", kindName(s.reply().kind), s.reply().nOptions);
    s.send("M"); run(l, s, 3000);   CHECK(s.reply().kind == K_MENU && s.reply().nOptions == 8 && !strcmp(s.reply().options[6].key, "11") && !strcmp(s.reply().options[6].label, "NMPS"),
                                         "M -> metric units list, %d options, [%s]=%s", s.reply().nOptions, s.reply().options[6].key, s.reply().options[6].label);
    s.send("11"); run(l, s, 3000);  CHECK(s.reply().kind == K_YESNO && !s.reply().enterIsNo, "11 -> %s [%s]", kindName(s.reply().kind), s.reply().prompt);
    s.send("N"); run(l, s, 3000);   CHECK(s.reply().kind == K_CONTINUE, "N -> %s [%s]", kindName(s.reply().kind), s.reply().prompt);
    s.sendEnter(); run(l, s, 3000); CHECK(s.reply().kind == K_YESNO && strstr(s.reply().prompt, "CMaxflow: 0.00"), "ENTER -> [%s] (zeroed by the units step)", s.reply().prompt);
    s.send("N"); run(l, s, 3000);   CHECK(s.reply().kind == K_YESNO && strstr(s.reply().prompt, "CMintemp"), "N -> [%s]", s.reply().prompt);
    s.send("N"); run(l, s, 3000);   CHECK(s.reply().kind == K_YESNO && strstr(s.reply().prompt, "CMaxtemp"), "N -> [%s]", s.reply().prompt);
    s.send("N"); run(l, s, 3000);   CHECK(s.reply().kind == K_YESNO && s.reply().enterIsNo, "N -> [%s] (bare yes/no: ENTER = No)", s.reply().prompt);
    s.sendEnter(); run(l, s, 3000); CHECK(s.reply().kind == K_READING, "ENTER -> live reading, the dialog is over (%s)", kindName(s.reply().kind));
    s.sendEnter(); run(l, s, 3000); CHECK(s.reply().kind == K_PROMPT && s.conn() == Session::C_READY, "ENTER -> %s", kindName(s.reply().kind));
    CHECK(l.meter.zWrites() == 1 && l.meter.unitsCode() == 11 && l.meter.cmax() == 0.0f && fabsf(l.meter.cmin() - 100) < 1e-3f,
          "  meter now: units %s, range %.0f .. %.1f (units step wrote once)", l.meter.unitName(), l.meter.cmin(), l.meter.cmax()); }

  // 11b. restoring the 20 mA point: Yes at CMaxflow, the meter asks for a number with a lone '#'
  { Loop l{st51sim::Config()}; Session s(portOf(l)); s.connect(); run(l, s, 3000);
    const char *seq[] = { "Z", "639" }; for (const char *k : seq) { s.send(k); run(l, s, 3000); }
    runFor(l, s, 5000); s.send("M"); run(l, s, 3000); s.send("11"); run(l, s, 3000);
    s.send("N"); run(l, s, 3000); s.sendEnter(); run(l, s, 3000);          // now at CMaxflow
    s.send("Y"); run(l, s, 3000);   CHECK(s.reply().kind == K_VALUE, "Yes at CMaxflow -> %s [%s]", kindName(s.reply().kind), s.reply().prompt);
    s.send("2.4909172"); run(l, s, 3000); CHECK(s.reply().kind == K_YESNO && strstr(s.reply().prompt, "CMintemp"), "number sent -> next question [%s]", s.reply().prompt);
    CHECK(fabsf(l.meter.cmax() - 2.4909172f) < 1e-5f && l.meter.zWrites() == 2, "  CMaxflow stored: %.7f (writes %d)", l.meter.cmax(), l.meter.zWrites()); }

  // 12. a wrong password drops the meter back to live flow and changes nothing
  { Loop l{st51sim::Config()}; Session s(portOf(l)); s.connect(); run(l, s, 3000);
    s.send("Z"); run(l, s, 3000); s.send("357"); run(l, s, 3000);
    CHECK(l.meter.zWrites() == 0 && l.meter.state() == st51sim::Meter::S_T, "Z with 357: meter fell back to live flow, nothing written (reply %s)", kindName(s.reply().kind)); }

  // 13. a meter stuck on "ESC 04 @@@" (a dialog left half-finished): detected at connect, no retry storm, cleared by a power cycle
  { Loop l{st51sim::Config()}; Session s(portOf(l)); s.connect(); run(l, s, 3000);
    s.send("Z"); run(l, s, 3000); s.send("357"); run(l, s, 3000);     // into the Z dialog, then leave it half-finished
    l.meter.stick();
    s.connect(); uint32_t t0 = l.clock; bool d = run(l, s, 8000);
    CHECK(d && s.conn() == Session::C_STUCK && s.result() == Session::R_FAILED, "stuck meter at connect -> STUCK, failed (%lu ms)", (unsigned long)(l.clock - t0));
    CHECK(l.clock - t0 < 1500, "  decided quickly, no ENTER/ESC retry loop");
    s.send("Z"); d = run(l, s, 3000);
    CHECK(d && s.conn() == Session::C_STUCK, "  a dialog command on the stuck meter -> STUCK too");
    l.meter.reset(true);                                              // the user powers the meter off and on
    s.connect(); d = run(l, s, 3000);
    CHECK(d && s.conn() == Session::C_READY && s.result() == Session::R_OK, "  after the power cycle -> READY"); }

  // 14. recorded 2026-10-21 (ST75, Z password 639): a warning, then 4 s later the E/M question. Both must show.
  { struct Script { uint32_t clock; size_t pos; } sc = { 0, 0 };
    static const struct { uint32_t at; const char *text; } feed[] = {
      { 20, "639\r\nChanging Units\r\nresets Totalizer\r\nand Rollover" }, { 4000, "\r\nE for English\r\nM for Metric >" } };
    static size_t fi, fo; fi = 0; fo = 0;
    Io p; p.ctx = &sc;
    p.read = [](void *c, char *b, size_t) -> size_t { Script *x = (Script *)c;
      if (fi < 2 && x->clock >= feed[fi].at) { if (fo < strlen(feed[fi].text)) { b[0] = feed[fi].text[fo++]; return 1; } fi++; fo = 0; } return 0; };
    p.write = [](void *, const char *, size_t) {};
    p.now = [](void *c) -> uint32_t { return ((Script *)c)->clock; };
    Session s(p); s.send("639");
    for (uint32_t t = 0; t < 2000; t++) { sc.clock++; s.service(); }      // a dialog reply without a prompt waits 1.5 s of silence
    CHECK(s.op() == Session::OP_IDLE && s.reply().kind == K_UNKNOWN && s.reply().nLines == 3, "Z warning arrives first (%s, %d lines)", kindName(s.reply().kind), s.reply().nLines);
    s.clearReplyFlag();
    for (uint32_t t = 0; t < 4000; t++) { sc.clock++; s.service(); }
    CHECK(s.replyFresh() && s.reply().kind == K_MENU && s.reply().nOptions == 2 && !strcmp(s.reply().options[0].key, "E") && !strcmp(s.reply().options[1].key, "M"),
          "  the question 4 s later shows as a menu: E=%s M=%s", s.reply().options[0].label, s.reply().options[1].label); }

  // 15. recorded 2026-10-26 (F, K-factor, password 639): the warning, then the first question 0.8 s later. Both must be one reply,
  //     so Continue (ENTER) can never answer KFactor1 before it is on screen.
  { struct Script { uint32_t clock; size_t pos; } sc = { 0, 0 };
    static const struct { uint32_t at; const char *text; } feed[] = {
      { 20, "639\r\nChanging KFactor\r\nresets Totalizer\r\nand Rollover\r\n" }, { 800, "KFactor1: \r\n 0.0000\r\nChange? (Y/N)>" } };
    static size_t fi, fo; fi = 0; fo = 0;
    Io p; p.ctx = &sc;
    p.read = [](void *c, char *b, size_t) -> size_t { Script *x = (Script *)c;
      if (fi < 2 && x->clock >= feed[fi].at) { if (fo < strlen(feed[fi].text)) { b[0] = feed[fi].text[fo++]; return 1; } fi++; fo = 0; } return 0; };
    p.write = [](void *, const char *, size_t) {};
    p.now = [](void *c) -> uint32_t { return ((Script *)c)->clock; };
    Session s(p); s.send("639");
    for (uint32_t t = 0; t < 3000; t++) { sc.clock++; s.service(); }
    CHECK(s.op() == Session::OP_IDLE && s.reply().kind == K_YESNO && !strcmp(s.reply().name, "") && strstr(s.reply().prompt, "KFactor1") != nullptr,
          "F: warning and KFactor1 are one reply, first question is KFactor1 (%s)", s.reply().prompt);
    CHECK(s.reply().nLines >= 2 && !strncmp(s.reply().lines[0], "Changing KFactor", 16), "  the warning stays above the question (%d lines)", s.reply().nLines); }

  printf("\n%d failure(s)\n", fails);
  return fails ? 1 : 0;
}
