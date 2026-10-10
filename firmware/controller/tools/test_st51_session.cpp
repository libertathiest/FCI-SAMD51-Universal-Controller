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

  // 10. cancel a dump part way
  { Loop l{st51sim::Config()}; Session s(portOf(l)); s.connect(); run(l, s, 3000); s.startDump(); runFor(l, s, 1500); s.cancelDump(); bool d = run(l, s, 8000);
    CHECK(d && s.conn() == Session::C_READY && s.dumpCount() > 5 && s.dumpCount() < 104, "cancelled dump after %d parameters, back at menu", s.dumpCount()); }

  // 11. the (invented) Z dialog driven by prompt kinds only
  { Loop l{st51sim::Config()}; Session s(portOf(l)); s.connect(); run(l, s, 3000);
    s.send("Z"); run(l, s, 3000);  CHECK(s.reply().kind == K_PASSCODE, "Z -> %s", kindName(s.reply().kind));
    s.send("357"); run(l, s, 3000); CHECK(s.reply().kind == K_MENU && s.reply().nOptions == 10, "357 -> %s with %d options", kindName(s.reply().kind), s.reply().nOptions);
    s.send("3"); run(l, s, 3000);  CHECK(s.reply().kind == K_VALUE, "units choice -> %s [%s]", kindName(s.reply().kind), s.reply().prompt);
    s.send("12"); run(l, s, 3000); CHECK(s.reply().kind == K_VALUE, "line size -> %s [%s]", kindName(s.reply().kind), s.reply().prompt);
    s.send("200"); run(l, s, 3000); CHECK(s.reply().kind == K_VALUE, "Cmin -> %s [%s]", kindName(s.reply().kind), s.reply().prompt);
    s.send("3000"); run(l, s, 3000); CHECK(s.reply().kind == K_YESNO, "Cmax -> %s [%s]", kindName(s.reply().kind), s.reply().prompt);
    s.send("Y"); run(l, s, 3000);  CHECK(s.reply().kind == K_PROMPT && s.conn() == Session::C_READY, "Y -> %s", kindName(s.reply().kind));
    CHECK(l.meter.zWrites() == 1 && l.meter.unitsCode() == 2 && fabsf(l.meter.cmin() - 200) < 1e-3f && fabsf(l.meter.cmax() - 3000) < 1e-2f && fabsf(l.meter.lineSize() - 12) < 1e-3f,
          "  meter now: units %s, line %.1f, range %.0f .. %.0f", l.meter.unitName(), l.meter.lineSize(), l.meter.cmin(), l.meter.cmax()); }

  // 11b. the same dialog with decimal values (the meter echoes "12.5" before its next prompt)
  { Loop l{st51sim::Config()}; Session s(portOf(l)); s.connect(); run(l, s, 3000);
    const char *seq[] = { "Z", "357", "5", "12.5", "200.5", "3000.5", "Y" }; Kind want[] = { K_PASSCODE, K_MENU, K_VALUE, K_VALUE, K_VALUE, K_YESNO, K_PROMPT };
    bool ok = true;
    for (int i = 0; i < 7; i++) { s.send(seq[i]); run(l, s, 3000); if (s.reply().kind != want[i]) { ok = false; printf("      step %s -> %s (wanted %s)\n", seq[i], kindName(s.reply().kind), kindName(want[i])); } }
    CHECK(ok, "Z dialog with decimal answers: every prompt recognised despite the echo");
    CHECK(l.meter.zWrites() == 1 && fabsf(l.meter.lineSize() - 12.5f) < 1e-3f && fabsf(l.meter.cmin() - 200.5f) < 1e-3f && fabsf(l.meter.cmax() - 3000.5f) < 1e-2f,
          "  meter now: line %.1f, range %.1f .. %.1f", l.meter.lineSize(), l.meter.cmin(), l.meter.cmax()); }

  // 12. a Z dialog abandoned with N leaves the meter unchanged
  { Loop l{st51sim::Config()}; Session s(portOf(l)); s.connect(); run(l, s, 3000);
    const char *seq[] = { "Z", "357", "5", "8", "10", "20", "N" };
    for (const char *k : seq) { s.send(k); run(l, s, 3000); }
    CHECK(s.reply().kind == K_PROMPT && l.meter.zWrites() == 0 && fabsf(l.meter.cmin() - 100) < 1e-3f, "Z answered N: nothing written, range still %.0f .. %.0f", l.meter.cmin(), l.meter.cmax()); }

  printf("\n%d failure(s)\n", fails);
  return fails ? 1 : 0;
}
