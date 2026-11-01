// FS10 flow switch: power-supply monitor, USB bridge and programmer.
//
// Ported from the ATmega32U4 FS10 OLED firmware (build 2026-09-23 13:12), keeping
// its protocol and rules, checked against the FS10 manual 06EN003394 Rev M
// ("FS10 Serial Interface", Tables 8 and 9):
//  - FS10 serial is Serial1 (RS-232 via the MAX3232, M12 connector), 9600 8N1.
//    Commands are "*NNN" or "*meas" followed by CR, upper or lower case.
//    Replies are lines "NNN=value" or "NNN>value", with a bank prefix when one
//    was asked for ("7:85>5.053665E-02"). *meas lists items 220..238.
//  - Writes: "*PASSWD 19113" (level 2, field password, published in the
//    manual), "*NNN=value" into the active (RAM) set, then "*EXIT", which drops
//    the password level and saves the active set to bank 0.
//  - USB cable present  -> USB BRIDGE: PC traffic is forwarded byte-for-byte in
//    both directions; the screen only observes FS10 replies, never injects requests.
//  - USB cable absent   -> STAND ALONE: reads the configuration items once
//    (107, 108, 112, 238, 227, 032; at most 4 passes) then polls *meas.
//  - Relay contacts (NO = PA22 / J9.6, NC = PA23 / J10.4, pulled up, closed = low):
//    NC high + NO low = HI, NO high + NC low = LO, anything else = unknown.
//    Unknown for 600 ms = cable fault. Without 24 V everything pauses.
// New on this board: the FS10's 4-20 mA loop is measured directly (R1, 150 ohm).

#include "app.h"
#include "ui.h"
#include "rtt_tee.h"
#include "fs10_banks.h"
#include <math.h>

namespace {
fs10banks::Session banks;

constexpr uint32_t FS10_BAUD = 9600;
constexpr uint16_t MEAS_MS = 500, CONFIG_MS = 250, QUIET_MS = 100;
constexpr uint16_t CABLE_FAULT_MS = 600, PC_IDLE_MS = 5000, DRAW_MS = 250;
constexpr uint8_t CONFIG_PASSES = 4;
constexpr uint8_t LINE_LEN = 64;

// item numbers read during configuration
constexpr int ITEM_SERIAL = 32, ITEM_MIN = 107, ITEM_MAX = 108, ITEM_LIMIT = 112;
constexpr int ITEM_DR = 227, ITEM_FLOW_OUT = 232, ITEM_REFTEMP = 238;
constexpr int ITEM_SIM = 123;     // alarm simulation: 1 = normal, 0 = loop forced to 4 mA, 1e7 = forced to 20 mA (saved by *EXIT)
const char *const CONFIG_CMDS[] = { "*123", "*107", "*108", "*112", "*238", "*227", "*032" };
constexpr uint8_t N_CONFIG_CMDS = sizeof CONFIG_CMDS / sizeof CONFIG_CMDS[0];

// ---------------------------------------------------------------- readings
struct Readings {
  float flowPct, flow, temp, dr, minFlow, maxFlow, limit, sim;
  char serial[16];
};
Readings rd;

void clearReadings() {
  rd.flowPct = rd.flow = rd.temp = rd.dr = rd.minFlow = rd.maxFlow = rd.limit = rd.sim = NAN;
  strcpy(rd.serial, "--");
}

bool configComplete() {
  return strcmp(rd.serial, "--") != 0 && !isnan(rd.temp) && !isnan(rd.dr) &&
         !isnan(rd.minFlow) && !isnan(rd.maxFlow) && !isnan(rd.limit);
}

// percent of the customer span #107..#108 (the span the 4-20 mA output uses)
float spanPct(float v) {
  if (isnan(v) || isnan(rd.minFlow) || isnan(rd.maxFlow) || rd.maxFlow == rd.minFlow) return NAN;
  float p = (v - rd.minFlow) * 100.0f / (rd.maxFlow - rd.minFlow);
  return constrain(p, 0.0f, 100.0f);
}
float switchPointPct() { return spanPct(rd.limit); }

// ---------------------------------------------------------------- state
uint8_t configIndex = 0, configPasses = 0;
uint32_t lastConfigMs = 0, lastMeasMs = 0, lastActivityMs = 0, lastPcMs = 0;
uint32_t relayUnknownSince = 0, lastDrawMs = 0;
bool usbMode = false, supplyOk = false, cableFault = false, pcIdle = false;
bool needStatic = true, dirty = true;
float vinShown = -100.0f;                // 24 V reading as shown, in 0.1 V steps
uint32_t lastVinMs = 0;
constexpr uint16_t VIN_MS = 500;
int8_t shownRelay = -2, lastValidRelay = -1;
uint8_t bridgeBuf[256]; uint16_t bridgePending = 0;
char line[LINE_LEN]; uint8_t lineLen = 0;

// trend graph: flow % history
constexpr int16_t GX = 8, GY = 84, GW = 180, GH = 28;
uint8_t trend[GW]; uint8_t trendN = 0;
// The 4-20 mA loop is sampled every 50 ms; the serial flow reading arrives only every MEAS_MS (500 ms).
// While the loop is live (3-21.5 mA) the graph is drawn from it, one column per TREND_MS (18 s across);
// without a loop signal it falls back to the serial readings.  The big % number stays the serial value.
constexpr uint32_t TREND_MS = 100;
bool trendFromLoop = false; uint32_t lastTrendMs = 0;

// ---------------------------------------------------------------- relay contacts
int8_t relayState() {
  bool no = digitalRead(PIN_RELAY_NO), nc = digitalRead(PIN_RELAY_NC);
  if (nc && !no) return 1;     // HI
  if (no && !nc) return 0;     // LO
  return -1;                   // unknown: cable unplugged or wiring fault
}

// ---------------------------------------------------------------- parsing
bool parseNumber(const char *p, float *out) {
  while (*p == ' ' || *p == ':' || *p == '=' || *p == '>') p++;
  char *end;
  float v = strtof(p, &end);
  if (end == p) return false;
  *out = v;
  return true;
}

void addTrend(float pct);
void programmerSaw(int item, float v);

// "NNN=value", "NNN>value" or "B:NNN>value" (the item number may follow other text)
bool parseItem(const char *s) {
  const char *sep = strpbrk(s, "=>");
  if (!sep) return false;
  const char *a = sep;
  while (a > s && isdigit((unsigned char)a[-1])) a--;
  if (a == sep) return false;
  // Stored-bank reads belong to the bank screen, never to live readings.
  if (a > s && a[-1] == ':') return false;
  int item = atoi(a);
  float v;
  if (!parseNumber(sep + 1, &v)) return false;
  programmerSaw(item, v);
  switch (item) {
    case ITEM_SERIAL:  snprintf(rd.serial, sizeof rd.serial, "%ld", lroundf(v)); break;
    case ITEM_MIN:     rd.minFlow = v; break;
    case ITEM_MAX:     rd.maxFlow = v; break;
    case ITEM_LIMIT:   rd.limit = v; break;
    case ITEM_SIM:     rd.sim = v; break;
    case ITEM_DR:      rd.dr = v; break;
    case ITEM_FLOW_OUT:            // flow used for the analog output, in the #107/#108 units
      rd.flow = v; rd.flowPct = spanPct(v);
      if (!isnan(rd.flowPct) && !trendFromLoop) addTrend(rd.flowPct);
      break;
    case ITEM_REFTEMP: rd.temp = v; break;
    default: return false;
  }
  return true;
}

bool parseKey(const char *s, const char *key, float *out) {
  const char *p = strstr(s, key);
  return p && parseNumber(p + strlen(key), out);
}

void addTrend(float pct) {
  uint8_t y = (uint8_t)constrain(lroundf(pct * (GH - 1) / 100.0f), 0L, (long)GH - 1);
  if (trendN < GW) trend[trendN++] = y;
  else { memmove(trend, trend + 1, GW - 1); trend[GW - 1] = y; }
}

// Live 24 V number: sampled every VIN_MS, shown to 0.1 V; the screen is redrawn only when the shown value
// changes, and it moves a step only when the reading is more than 0.07 V away (no flicker on a boundary).
void sampleVin() {
  uint32_t t = millis();
  if (t - lastVinMs < VIN_MS) return;
  lastVinMs = t;
  float raw = board::vin() * 10.0f;
  if (fabsf(raw - vinShown * 10.0f) > 0.7f) { vinShown = roundf(raw) / 10.0f; dirty = true; }
}

void sampleLoopTrend() {
  float ma = board::loopmA();
  trendFromLoop = ma >= 3.0f && ma <= 21.5f;
  uint32_t t = millis();
  if (trendFromLoop && t - lastTrendMs >= TREND_MS) {
    lastTrendMs = t;
    addTrend(constrain((ma - 4.0f) * 100.0f / 16.0f, 0.0f, 100.0f));
    dirty = true;
  }
}

void parseLine(const char *s) {
  if (*s == '*') return;                      // our own command echoed back, not a reply
  banks.line(s);
  bool changed = parseItem(s);
  float v;
  if (parseKey(s, "FLOW %", &v) || parseKey(s, "FLOW", &v)) {
    rd.flowPct = constrain(v, 0.0f, 100.0f); if (!trendFromLoop) addTrend(rd.flowPct); changed = true;
  }
  if (parseKey(s, "TEMP", &v)) { rd.temp = v; changed = true; }
  const char *sn = strstr(s, "SERIAL");
  if (sn) {                                   // "SERIAL NUM: 12345" style
    sn += 6; while (*sn && !isdigit((unsigned char)*sn)) sn++;
    if (*sn) { snprintf(rd.serial, sizeof rd.serial, "%.*s", (int)strcspn(sn, " ,;"), sn); changed = true; }
  }
  if (changed) dirty = true;
}

// Observe a copy of each FS10 byte; the forwarded stream is never altered.
void watchByte(char c) {
  rtt_tee::byte(rtt_tee::FS, (uint8_t)c);
  if (c == '\r' || c == '\n') {
    if (lineLen) { line[lineLen] = 0; parseLine(line); lineLen = 0; }
  } else if (lineLen < LINE_LEN - 1) {
    if (c >= 'a' && c <= 'z') c -= 32;
    line[lineLen++] = (c >= 32 && c <= 126) ? c : ' ';
  }
}

// ---------------------------------------------------------------- serial paths
bool quiet() { return millis() - lastActivityMs >= QUIET_MS; }

void send(const char *cmd) {          // stand-alone mode only: never in USB mode
  Serial1.print(cmd); Serial1.write('\r');
  rtt_tee::bytes(rtt_tee::UC, cmd); rtt_tee::byte(rtt_tee::UC, '\r');
  lastActivityMs = millis();
  board::flash(false, false, true, 30);
}

void serviceStandalone() {
  while (Serial1.available()) {
    watchByte((char)Serial1.read());
    lastActivityMs = millis();
  }
  if (cableFault) return;                       // keep receiving, stop asking
  uint32_t t = millis();
  if (!configComplete() && configPasses < CONFIG_PASSES &&
      (configIndex == 0 || t - lastConfigMs >= CONFIG_MS) && quiet()) {
    send(CONFIG_CMDS[configIndex]);
    if (++configIndex >= N_CONFIG_CMDS) { configIndex = 0; configPasses++; }
    lastConfigMs = lastMeasMs = t;
    return;
  }
  if (t - lastMeasMs >= MEAS_MS && quiet()) { send("*meas"); lastMeasMs = t; }
}

void serviceBridge() {
  // PC -> FS10: only as much as the UART can take right now.
  uint8_t n = 0;
  while (n < 64 && Serial.available() && Serial1.availableForWrite() > 0) {
    uint8_t b = (uint8_t)Serial.read();
    Serial1.write(b); rtt_tee::byte(rtt_tee::PC, b); n++;
  }
  if (n) { lastActivityMs = lastPcMs = millis(); board::flash(false, false, true, 30); }

  // FS10 -> PC: keep unsent bytes until the host accepts them.
  while (Serial1.available() && bridgePending < sizeof bridgeBuf) {
    uint8_t b = (uint8_t)Serial1.read();
    bridgeBuf[bridgePending++] = b;
    watchByte((char)b);
    lastActivityMs = millis();
  }
  // Send straight to the CDC endpoint.  Serial.write() drops everything unless the host has set
  // DTR, and the FS10 PC software never does (reads showed lineState 0 while it was connecting).
  if (bridgePending) {
#ifdef FB_HOST
    uint32_t w = Serial.write(bridgeBuf, min((uint16_t)64, bridgePending));   // PC preview: no USB hardware
#else
    uint32_t w = USBDevice.send(CDC_ENDPOINT_IN, bridgeBuf, min((uint16_t)64, bridgePending));
#endif
    if (w != (uint32_t)-1 && w > 0) {
      bridgePending -= w;
      memmove(bridgeBuf, bridgeBuf + w, bridgePending);
      board::flash(false, true, false, 30);
    }
  }
}

// ---------------------------------------------------------------- programmer
void restartPolling();
void openMenu();
// Stand-alone only (with the USB cable in, the PC software owns the FS10).
// Hold the knob to open. The list reads every item fresh from the FS10; push an
// item to edit it, push again to confirm. A write is:
//   *PASSWD 19113  ->  *NNN=value  ->  *NNN (read back, compare)  ->  *EXIT
// *EXIT saves the active set to bank 0. If the read-back does not match, *RCL 0
// restores the last saved set before *EXIT, so nothing half-written is kept.
// opts (optional): "|"-separated words for a choice item, in value order (value 0, 1, ...); shown and cycled instead of the number.
struct Param { int item; const char *name; const char *unit; float lo, hi, step; uint8_t dec; const char *opts; };
const Param PARAMS[] = {
  { 112, "Switch point", "SFPS", 0, 1000,  0.1f, 1 },
  { 113, "Hysteresis",   "% of span",              0, 50,    0.1f, 1 },
  { 114, "Hyst. side",   "relay hysteresis sits above or below the switch point", 0, 1, 1, 0, "BELOW|ABOVE" },
  { 115, "Relay polar.", "relay output active when the flow is high or low", 0, 1, 1, 0, "ACT LOW|ACT HIGH" },
  { 116, "On delay",     "seconds",                0, 65000, 1,    0 },
  { 117, "Off delay",    "seconds",                0, 65000, 1,    0 },
  { 119, "Filter",       "seconds (time constant)", 0, 255,  1,    0 },
  { 107, "Flow min",     "SFPS, flow at 4 mA",       0, 1000,  0.1f, 1 },
  { 108, "Flow max",     "SFPS, flow at 20 mA",      0, 1000,  0.1f, 1 },
  { 49,  "Temp units",   "temperature shown in Fahrenheit or Celsius", 0, 1, 1, 0, "F|C" },
  // #123 is the PC software's alarm simulation: 1 = normal, 0 = loop forced to 4 mA, 10000000 = forced to 20 mA.
  // It is saved with *EXIT, so a unit can be left stuck: the editor cycles three states (1, 0, 1e7) instead of counting.
  { 123, "Simulation",   "turn: NORMAL / SIM LOW (4 mA) / SIM HIGH (20 mA)", 0, 1e7f, 1, 0 },
};
constexpr uint8_t N_PARAMS = sizeof PARAMS / sizeof PARAMS[0];
constexpr uint16_t STEP_MS = 300, READBACK_MS = 1500;
const char *const PASSWORD = "19113";        // level 2 (field), from the FS10 manual

// MONITOR: live screen / USB bridge.  M_MENU: FS10 menu (turn or push from the monitor).
// G_*: guided setup of flow min, flow max, relay point and relay separation.
// P_*: the advanced list of every parameter.
enum Mode : uint8_t { MONITOR, M_MENU, G_LOAD, G_MIN, G_MAX, G_RELAY, G_SEP, G_REVIEW,
                      P_LIST, P_EDIT, P_CONFIRM, P_WRITING, P_RESULT,
                      B_SCREEN, B_CONFIRM, B_WORK, B_RESULT };
Mode mode = MONITOR;
float pv[N_PARAMS];                          // values read from the FS10 (NAN = not yet)
char rowText[N_PARAMS][28];
const char *rowPtr[N_PARAMS];
ui::Menu pmenu = { rowPtr, N_PARAMS, 0, 0, false, 0 };
uint8_t readIndex = 0, readPasses = 0;
bool listDirty = false;
float editValue = 0;

// write sequence
enum WStep : uint8_t { W_PASS, W_SET, W_READ, W_RESTORE, W_EXIT, W_DONE };
WStep wstep = W_DONE;
uint8_t wTries = 0;
uint32_t wSentMs = 0;
bool wGot = false, wOk = false;
float wGotValue = NAN;
struct WItem { int item; float value; uint8_t dec; };     // what a write session sends: up to 4 items
WItem wq[4];
uint8_t wn = 0, wi = 0;                                   // items queued / item being written
bool fromGuided = false;                                  // where the result screen returns to

int paramIndex(int item) {
  for (uint8_t i = 0; i < N_PARAMS; i++) if (PARAMS[i].item == item) return i;
  return -1;
}

// The simulation item (#123) is shown as words: it is a flow multiplier, 1 = normal.
const char *simText(float v, char *b, size_t n) {
  if (isnan(v)) snprintf(b, n, "--");
  else if (v == 1.0f) snprintf(b, n, "NORMAL");
  else if (v == 0.0f) snprintf(b, n, "SIM LOW");
  else if (v >= 1e6f) snprintf(b, n, "SIM HIGH");
  else snprintf(b, n, "x%g", v);
  return b;
}
// Word number idx (0-based) out of an "A|B|C" list; "?" if there is none.
void optWord(const char *opts, int idx, char *b, size_t n) {
  const char *w = opts;
  for (int i = 0; i < idx && w; i++) { w = strchr(w, '|'); if (w) w++; }
  if (!w || idx < 0) { snprintf(b, n, "?"); return; }
  size_t len = strcspn(w, "|");
  snprintf(b, n, "%.*s", (int)len, w);
}
int optCount(const char *opts) { int c = 1; for (const char *q = opts; *q; q++) if (*q == '|') c++; return c; }
void fmtParam(char *b, size_t n, const Param &p, float v) {
  if (p.item == ITEM_SIM) { simText(v, b, n); return; }
  if (p.opts) { if (isnan(v)) snprintf(b, n, "--"); else optWord(p.opts, (int)lroundf(v), b, n); return; }
  if (isnan(v)) snprintf(b, n, "--");
  else snprintf(b, n, "%.*f", p.dec, v);
}

void programmerSaw(int item, float v) {
  int i = paramIndex(item);
  if (i < 0) return;
  pv[i] = v; listDirty = true;
  if (wstep == W_READ && wi < wn && item == wq[wi].item) { wGot = true; wGotValue = v; }
}

void buildRows() {
  for (uint8_t i = 0; i < N_PARAMS; i++) {
    char v[12]; fmtParam(v, sizeof v, PARAMS[i], pv[i]);
    snprintf(rowText[i], sizeof rowText[i], "%-13s%8s", PARAMS[i].name, v);
    rowPtr[i] = rowText[i];
  }
}

void drawList() {
  ui::clear();
  ui::header("FS10 program", "STAND ALONE", ui::OK);
  buildRows();
  ui::menuDraw(pmenu, true);
  ui::status("Push: edit    Panel: back");
  listDirty = false;
}

void openList() {
  fromGuided = false;
  for (float &v : pv) v = NAN;
  readIndex = readPasses = 0;
  mode = P_LIST;
  drawList();
}

// FS10 screen text: never smaller than the status line (Sans Bold 9 pt). size 2 uses the bold 12 pt face.
static void fsLabel(int16_t x, int16_t y, const char *text, uint8_t size = 1, uint16_t colour = ui::DIM) {
  if (size >= 2) ui::put(ui::FNT_BOLD, x, y, 300, 26, text, colour, ui::AL_LEFT, ui::BG);
  else           ui::put(ui::FNT_TEXTB, x, y, 300, 20, text, colour, ui::AL_LEFT, ui::BG);
}
void drawEdit() {
  const Param &p = PARAMS[pmenu.selected];
  char b[40];
  ui::clear();
  snprintf(b, sizeof b, "#%d %s", p.item, p.name);
  ui::header(b, "EDIT", ui::WARN);
  fsLabel(12, 40, p.unit, 1, ui::DIM);
  fmtParam(b, sizeof b, p, pv[pmenu.selected]);
  char now[64]; snprintf(now, sizeof now, "In the FS10 now: %s", b);
  fsLabel(12, 150, now, 1, ui::DIM);
  if (p.dec) snprintf(b, sizeof b, "Range %.*f .. %.*f, step %.*f", p.dec, p.lo, p.dec, p.hi, p.dec, p.step);
  else snprintf(b, sizeof b, "Range %.0f .. %.0f", p.lo, p.hi);
  fsLabel(12, 166, b, 1, ui::DIM);
  ui::status("Turn: change    Push: write    Panel: cancel");
}

void drawEditValue() {
  const Param &p = PARAMS[pmenu.selected];
  char b[24], v[16];
  fmtParam(v, sizeof v, p, editValue);
  snprintf(b, sizeof b, "%s", v);
  ui::put(ui::FNT_HUGE, 12, 54, 296, 54, b, ui::FG, ui::AL_LEFT, ui::BG);
  if (p.item == ITEM_LIMIT || p.item == ITEM_MIN || p.item == ITEM_MAX) {
    float lo = p.item == ITEM_MIN ? editValue : rd.minFlow, hi = p.item == ITEM_MAX ? editValue : rd.maxFlow;
    float pct = (p.item == ITEM_LIMIT && !isnan(lo) && !isnan(hi) && hi != lo) ? (editValue - lo) * 100.0f / (hi - lo) : NAN;
    if (isnan(pct)) b[0] = 0;
    else snprintf(b, sizeof b, "= %.0f %% of span", pct);
    ui::put(ui::FNT_BOLD, 12, 112, 296, 26, b, ui::DIM, ui::AL_LEFT, ui::BG);
  }
}

void startWrite() {                            // wq[0..wn-1] holds the items
  mode = P_WRITING; wstep = W_PASS; wTries = 0; wGot = false; wOk = false; wi = 0;
  wSentMs = millis() - STEP_MS;
  ui::banner("Writing ...", ui::WARN);
  ui::status("Relay and 4-20 mA are not safety rated while writing", ui::WARN);
}

void showResult() {
  mode = P_RESULT;
  char b[40];
  if (wOk) { ui::banner("Saved and confirmed", ui::OK); board::beep2(1200, 1800, 80, 30); }
  else {
    if (isnan(wGotValue)) snprintf(b, sizeof b, "No reply: not saved");
    else snprintf(b, sizeof b, "#%d kept %.*f: not saved", wq[wi].item, wq[wi].dec, wGotValue);
    ui::banner(b, ui::BAD); board::beep2(450, 450, 180, 80);
  }
  ui::status(fromGuided ? "Any key: back to the menu" : "Any key: back to the list");
}

bool sameValue(float a, float b) { return fabsf(a - b) <= fmaxf(1e-3f, fabsf(b) * 1e-5f); }

void serviceWrite() {
  uint32_t t = millis();
  const WItem &w = wq[wi < wn ? wi : 0];
  char cmd[32];
  switch (wstep) {
    case W_PASS:
      if (t - wSentMs < STEP_MS || !quiet()) return;
      snprintf(cmd, sizeof cmd, "*PASSWD %s", PASSWORD); send(cmd);
      wSentMs = t; wstep = W_SET; return;
    case W_SET:
      if (t - wSentMs < STEP_MS || !quiet()) return;
      if (w.dec) snprintf(cmd, sizeof cmd, "*%d=%.6E", w.item, w.value);   // as in the manual: *228=1.100119E+03
      else snprintf(cmd, sizeof cmd, "*%d=%ld", w.item, lroundf(w.value));
      send(cmd);
      wSentMs = t; wstep = W_READ; wGot = false; wGotValue = NAN; wTries = 0;
      return;
    case W_READ:
      if (wGot) {
        if (!sameValue(wGotValue, w.value)) { wOk = false; wstep = W_RESTORE; return; }
        if (++wi < wn) { wstep = W_SET; return; }          // next item of the session
        wOk = true; wstep = W_EXIT; return;
      }
      if (wTries > 0 && t - wSentMs < READBACK_MS) return;
      if (wTries == 0 && (t - wSentMs < STEP_MS || !quiet())) return;
      if (wTries >= 3) { wOk = false; wstep = W_RESTORE; return; }
      if (!quiet()) return;
      snprintf(cmd, sizeof cmd, "*%03d", w.item); send(cmd);
      wSentMs = t; wTries++;
      return;
    case W_RESTORE:                            // drop every unconfirmed change of this session
      if (t - wSentMs < STEP_MS || !quiet()) return;
      send("*RCL 0"); wSentMs = t; wstep = W_EXIT; return;
    case W_EXIT:                               // leave level 2; saves the active set to bank 0
      if (t - wSentMs < STEP_MS || !quiet()) return;
      send("*EXIT"); wSentMs = t; wstep = W_DONE;
      readIndex = readPasses = 0;              // read the list again afterwards
      for (float &v : pv) v = NAN;
      showResult();
      return;
    case W_DONE:
      return;
  }
}

// Stand-alone serial service while the programmer is open (replaces *meas polling).
void serviceBanks();

void serviceProgrammer() {
  while (Serial1.available()) { watchByte((char)Serial1.read()); lastActivityMs = millis(); }
  if (mode >= B_SCREEN) { serviceBanks(); return; }
  if (cableFault || mode == M_MENU) return;     // the menu screen does not poll
  if (mode == P_WRITING) { serviceWrite(); return; }
  if (wstep != W_DONE) return;
  // fill in the list: ask for each item not yet known, at most 3 passes
  uint32_t t = millis();
  if (readPasses < 3 && t - lastConfigMs >= CONFIG_MS && quiet()) {
    while (readIndex < N_PARAMS && !isnan(pv[readIndex])) readIndex++;
    if (readIndex >= N_PARAMS) { readIndex = 0; readPasses++; return; }
    char cmd[8]; snprintf(cmd, sizeof cmd, "*%03d", PARAMS[readIndex].item);
    send(cmd); lastConfigMs = t; readIndex++;
  }
}

void closeProgrammer() {
  mode = MONITOR;
  clearReadings(); trendN = 0; restartPolling();
  needStatic = true;
}

// ---------------------------------------------------------------- FS10 menu
const char *const MENU_ITEMS[] = { "Monitor", "Set flow range, relay", "Advanced parameters", "Calibration banks" };
ui::Menu fmenu = { MENU_ITEMS, 4, 0, 0, true, 0 };

void drawMenu() {
  ui::clear();
  ui::header("FS10", "MENU", ui::OK);
  ui::menuDraw(fmenu, true);
  ui::status("Turn: choose   Push: open   Panel: monitor");
}

void openMenu() { mode = M_MENU; fromGuided = false; drawMenu(); }

void toMonitor() { closeProgrammer(); }

bool canProgram() {
  if (usbMode)         { board::beep(300, 120); ui::status("Unplug USB to program (the PC owns the FS10)", ui::WARN); return false; }
  if (!supplyOk)       { board::beep(300, 120); ui::status("No 24 V: the FS10 is off", ui::BAD); return false; }
  if (cableFault)      { board::beep(300, 120); ui::status("Check the FS10 cable first", ui::WARN); return false; }
  return true;
}

// ---------------------------------------------------------------- calibration banks
// No active-bank-number register is documented. Show #81 as an ID, without
// interpreting its user-editable text as a bank number.
uint8_t bankRow = 0;
bool bankSave = false;

// FS10 manual Table 6: what each bank holds. 1 and 3 are factory defaults, 5 and 6 are factory calibration:
// saving over them is blocked. 2 and 4 are for customer settings. 7 to 9 are not described in the manual.
const char *bankPurpose(int b) {
  switch (b) {
    case 0: return "active (saved on exit)";
    case 1: return "factory default (no save)";
    case 2: return "customer bank";
    case 3: return "factory default (no save)";
    case 4: return "customer bank";
    case 5: case 6: return "factory cal (no save)";
    default: return "not in manual";
  }
}
bool bankFactory(int b) { return b == 1 || b == 3 || b == 5 || b == 6; }

void drawBanks() {
  ui::clear(); ui::header("Calibration banks", "FS10", ui::OK);
  char b[48];
  snprintf(b, sizeof b, "Active: %s", banks.currentKnown ? banks.currentId : "--");
  fsLabel(10, 40, b, 1, ui::FG);
  snprintf(b, sizeof b, "%s Bank %d", bankRow == 0 ? ">" : " ", banks.target);
  fsLabel(10, 66, b, 2, bankRow == 0 ? ui::WARN : ui::FG);
  fsLabel(10, 94, banks.targetKnown ? banks.targetId : "Reading ID ...", 2, ui::DIM);
  snprintf(b, sizeof b, "%s Recall bank %d", bankRow == 1 ? ">" : " ", banks.target);
  fsLabel(10, 122, b, 2, bankRow == 1 ? ui::WARN : ui::FG);
  snprintf(b, sizeof b, "%s Save to bank %d", bankRow == 2 ? ">" : " ", banks.target);
  fsLabel(10, 150, b, 2, bankRow == 2 ? ui::WARN : ui::FG);
  fsLabel(10, 176, bankPurpose(banks.target), 2, ui::DIM);
  ui::status(bankRow == 0 ? "Turn: bank  Push: actions  Panel: menu" : "Turn: action  Push: choose  Panel: bank");
  banks.changed = false;
}
void openBanks() { bankRow = 0; banks.browse(1); mode = B_SCREEN; drawBanks(); }
void drawBankResult() {
  ui::clear(); ui::header("Calibration banks", "RESULT", banks.success ? ui::OK : ui::WARN);
  fsLabel(10, 70, banks.message, 1, banks.success ? ui::OK : ui::WARN);
  fsLabel(10, 104, "Checks: bank ID and public settings", 1, ui::DIM);
  fsLabel(10, 122, "Factory coefficients not verified", 1, ui::DIM);
  ui::status("Push: read banks again   Panel: menu");
}
void serviceBanks() {
  if (mode == B_CONFIRM || mode == B_RESULT) return;
  banks.tick(quiet(), send);
  if (!banks.changed) return;
  if (mode == B_SCREEN) drawBanks();
  else if (banks.state == fs10banks::Session::RESULT) {
    mode = B_RESULT; drawBankResult();
    clearReadings(); trendN = 0; restartPolling();
  } else {
    char b[48]; snprintf(b, sizeof b, "Checking setting %u / %u", banks.index + 1, fs10banks::COUNT);
    ui::put(ui::FNT_BOLD, 10, 90, 300, 30, b, ui::FG, ui::AL_LEFT, ui::BG);
    banks.changed = false;
  }
}
void bankInput(board::Event e) {
  if (mode == B_WORK) return;
  if (mode == B_RESULT) {
    if (e.type == board::EV_PANEL) { banks.state = fs10banks::Session::IDLE; openMenu(); }
    else if (e.type == board::EV_PRESS && canProgram()) { banks.browse(banks.target); mode = B_SCREEN; bankRow = 0; drawBanks(); }
    return;
  }
  if (mode == B_CONFIRM) {
    if (e.type == board::EV_PANEL) { mode = B_SCREEN; drawBanks(); }
    else if (e.type == board::EV_PRESS && canProgram()) {
      banks.start(bankSave);
      if (!banks.busy()) return;
      mode = B_WORK; ui::clear(); ui::header("Calibration banks", "WORKING", ui::WARN);
      fsLabel(10, 45, bankSave ? "Saving selected bank ..." : "Recalling selected bank ...", 1, ui::FG);
      ui::status("Keep power and cable connected", ui::WARN);
    }
    return;
  }
  if (e.type == board::EV_PANEL) {
    if (bankRow) { bankRow = 0; drawBanks(); }
    else { banks.state = fs10banks::Session::IDLE; openMenu(); }
  } else if (e.type == board::EV_TURN && e.clicks) {
    if (!bankRow) {
      int n = constrain(banks.target + e.clicks, 0, 9);
      if (n != banks.target) banks.browse(n);
    } else bankRow = bankRow == 1 ? 2 : 1;
    drawBanks();
  } else if (e.type == board::EV_PRESS) {
    if (banks.state != fs10banks::Session::READY || !banks.currentKnown || !banks.targetKnown) {
      banks.browse(banks.target); ui::status("Reading IDs: wait, then push again", ui::WARN); return;
    }
    if (!bankRow) { bankRow = 1; drawBanks(); return; }
    if (bankRow == 2 && bankFactory(banks.target)) {       // factory banks are never overwritten
      char m[48]; snprintf(m, sizeof m, "Bank %d is factory: save blocked", banks.target);
      ui::status(m, ui::BAD); return;
    }
    bankSave = bankRow == 2; mode = B_CONFIRM;
    char b[48]; snprintf(b, sizeof b, bankSave ? "Overwrite bank %d?" : "Recall bank %d?", banks.target);
    ui::clear(); ui::header("Calibration banks", "CONFIRM", ui::WARN);
    fsLabel(10, 48, b, 2, ui::WARN);
    fsLabel(10, 82, bankSave ? "Replaces this bank with active settings." : "Replaces active settings with this bank.", 1, ui::FG);
    fsLabel(10, 104, "Active settings are then saved to bank 0.", 1, ui::DIM);
    fsLabel(10, 126, bankSave ? "Customer bank: its saved settings are replaced." : "Heater, flow range and relay may change.", 1, ui::WARN);
    ui::status("Push: confirm   Panel: cancel", ui::WARN);
  }
}

// ---------------------------------------------------------------- guided setup
// 4 steps: flow min (#107), flow max (#108), relay point as % of the span (#112, stored in flow
// units), relay separation (#113, % of span). Each step shows the value that will be programmed:
// push keeps it and goes on, turn changes it. Only changed items are written, in one session.
constexpr int ITEM_HYST = 113, ITEM_HYST_SIDE = 114;
constexpr float DEFAULT_SEP = 2.0f;                           // % of span, when the FS10 gives none
float gMin, gMax, gPct, gSep;                                 // values to be programmed
float oMin, oMax, oLimit, oSep, oPct;                         // as read from the FS10
uint32_t gLoadMs = 0;

float pvOf(int item) { int i = paramIndex(item); return i >= 0 ? pv[i] : NAN; }

void openGuided() {
  for (float &v : pv) v = NAN;
  readIndex = readPasses = 0;
  fromGuided = true; mode = G_LOAD; gLoadMs = millis();
  ui::clear();
  ui::header("Flow range & relay", "READING", ui::WARN);
  ui::banner("Reading the FS10 ...", ui::DIM);
  ui::status("Panel: cancel");
}

const char *stepTitle(Mode m) {
  return m == G_MIN ? "4 mA flow (min)" : m == G_MAX ? "20 mA flow (max)" : m == G_RELAY ? "Relay point" : "Relay separation";
}

// Small picture of the 4-20 mA output against flow, with the relay point and the gap, to the right of the value.
// Screen only: it never changes what is written to the FS10.
void drawCurve() {
  constexpr int16_t X0 = 170, Y0 = 48, W = 142, H = 64;
  constexpr int16_t PX = X0 + 6, PW = W - 12, PY = Y0 + 12, PH = H - 24;   // plot area
  auto px = [&](float pct) { return (int16_t)(PX + constrain(pct, 0.0f, 100.0f) * PW / 100.0f + 0.5f); };
  ui::tft.fillRect(X0, Y0, W, H, ui::BG);
  ui::tft.drawRect(X0, Y0, W, H, ui::DIM);
  float side = pvOf(ITEM_HYST_SIDE);
  bool above = isnan(side) || side >= 0.5f;
  float lo = above ? gPct : gPct - gSep, hi = above ? gPct + gSep : gPct;
  int16_t xl = px(lo), xh = px(hi), xs = px(gPct);
  if (xh <= xl) xh = xl + 1;
  ui::tft.fillRect(xl, PY, xh - xl + 1, PH, 0x03BF);                      // the gap, blue
  ui::tft.drawLine(PX, PY + PH, PX + PW, PY, ui::ACCENT);                 // 4 mA at 0 %, 20 mA at 100 %
  ui::tft.drawFastVLine(xs, PY - 4, PH + 8, ui::WARN);                    // relay point
  fsLabel(X0 + 4, Y0 + 2, "20 mA", 1, ui::DIM);
  fsLabel(X0 + 4, Y0 + H - 11, "4 mA", 1, ui::DIM);
  char b[12]; snprintf(b, sizeof b, "%.1f mA", 4.0f + 16.0f * gPct / 100.0f);
  fsLabel(X0 + W - 52, Y0 + H - 11, b, 1, ui::WARN);
  fsLabel(X0 + W - 20, Y0 + 2, "HI", 1, ui::OK);
}

void drawStepValue() {
  char b[24], v[16];
  if (mode == G_MIN)        snprintf(v, sizeof v, "%.1f", gMin);
  else if (mode == G_MAX)   snprintf(v, sizeof v, "%.1f", gMax);
  else if (mode == G_RELAY) snprintf(v, sizeof v, "%.1f %%", gPct);
  else                      snprintf(v, sizeof v, "%.1f %%", gSep);
  snprintf(b, sizeof b, "%s", v);
  bool curve = mode == G_RELAY || mode == G_SEP;
  ui::put(ui::FNT_HUGE, 12, 54, curve ? 152 : 296, 54, b, ui::FG, ui::AL_LEFT, ui::BG);
  if (curve) drawCurve();
}

void drawStep() {
  char b[64], now[24];
  ui::clear();
  int n = mode - G_MIN + 1;
  snprintf(b, sizeof b, "STEP %d/4", n);
  ui::header(stepTitle(mode), b, ui::WARN);
  if (mode == G_MIN)        { snprintf(now, sizeof now, "%.1f", oMin);  fsLabel(12, 36, "Flow at 4 mA, in SFPS (4-20 mA low end)", 1, ui::DIM); }
  else if (mode == G_MAX)   { snprintf(now, sizeof now, "%.1f", oMax);  fsLabel(12, 36, "Flow at 20 mA, in SFPS (4-20 mA high end)", 1, ui::DIM); }
  else if (mode == G_RELAY) { snprintf(now, sizeof now, "%.1f %%", oPct); fsLabel(12, 36, "Relay switches at this % from low to high flow", 1, ui::DIM); }
  else {
    snprintf(now, sizeof now, "%s", isnan(oSep) ? "--" : "");
    if (!isnan(oSep)) snprintf(now, sizeof now, "%.1f %%", oSep);
    fsLabel(12, 36, "Gap between relay ON and OFF, % of span", 1, ui::DIM);
    float side = pvOf(ITEM_HYST_SIDE);
    snprintf(b, sizeof b, "The gap sits %s the relay point (set in Advanced)", isnan(side) ? "around" : side >= 0.5f ? "above" : "below");
    fsLabel(12, 168, b, 1, ui::DIM);
    snprintf(b, sizeof b, "Default separation %.0f %%", DEFAULT_SEP);
    fsLabel(12, 182, b, 1, ui::DIM);
  }
  snprintf(b, sizeof b, "In the FS10 now: %s", now);
  fsLabel(12, 150, b, 1, ui::DIM);
  fsLabel(12, 120, "The value shown is what will be programmed.", 1, ui::WARN);
  drawStepValue();
  ui::status(mode == G_MIN ? "Turn: change  Push: next  Panel: menu" : "Turn: change  Push: next  Panel: back");
}

void gotoStep(Mode m) { mode = m; drawStep(); }

float niceSnap(float v, float step) { return roundf(v / step) * step; }

void stepTurn(int16_t delta, int16_t clicks, int16_t rate) {
  // Slow turning = fine steps. delta is clicks times a boost from the smoothed turning speed. For flow values the
  // boost is stronger, chosen from the speed (detents per second), so 0 to 1000 takes about 125 fast detents.
  float *val; float lo, hi, change;
  float boost = rate > 40 ? 10.0f : rate > 20 ? 5.0f : rate > 10 ? 2.0f : 1.0f;
  if (mode == G_MIN)        { val = &gMin;  lo = 0;           hi = 999.9f; change = clicks * 0.1f * boost; }
  else if (mode == G_MAX)   { val = &gMax;  lo = gMin + 0.1f; hi = 1000;   change = clicks * 0.1f * boost; }
  else if (mode == G_RELAY) { val = &gPct;  lo = 0;           hi = 100;    change = delta * 0.5f; }
  else                      { val = &gSep;  lo = 0;           hi = 50;     change = delta * 0.1f; }
  float snap = (mode == G_RELAY) ? 0.5f : 0.1f;                // the value always lands on the fine grid
  *val = constrain(niceSnap(*val + change, snap), lo, hi);
  drawStepValue();
}

float finalLimit() { return gMin + gPct * (gMax - gMin) / 100.0f; }

void drawReview() {
  ui::clear();
  ui::header("Check, then program", "REVIEW", ui::WARN);
  const char *L[] = { "4 mA", "20 mA", "Relay", "Gap" };
  float was[4] = { oMin, oMax, oPct, isnan(oSep) ? NAN : oSep }, now[4] = { gMin, gMax, gPct, gSep };
  int rowItem[4] = { 107, 108, 112, ITEM_HYST };
  for (int r = 0; r < 4; r++) {
    bool ch = false;
    for (uint8_t i = 0; i < wn; i++) if (wq[i].item == rowItem[r]) ch = true;
    char w[12], nw[12];
    if (isnan(was[r])) strcpy(w, "--"); else snprintf(w, sizeof w, r < 2 ? "%.1f" : "%.1f%%", was[r]);
    snprintf(nw, sizeof nw, r < 2 ? "%.1f" : "%.1f%%", now[r]);
    int16_t y = 36 + r * 28; uint16_t col = ch ? ui::FG : ui::DIM;
    ui::put(ui::FNT_BOLD, 10, y, 78, 26, L[r], col, ui::AL_LEFT);
    ui::put(ui::FNT_BOLD, 88, y, 82, 26, w, col, ui::AL_RIGHT);
    ui::put(ui::FNT_BOLD, 178, y, 22, 26, ">", ui::DIM, ui::AL_CENTER);
    ui::put(ui::FNT_BOLD, 206, y, 84, 26, nw, col, ui::AL_RIGHT);
    if (ch) ui::put(ui::FNT_BOLD, 294, y, 20, 26, "*", ui::WARN, ui::AL_CENTER);
  }
  fsLabel(8, 160, "* = will be written into the FS10 and saved.", 1, ui::DIM);
  fsLabel(8, 174, "Relay is stored by the FS10 as a flow value; the", 1, ui::DIM);
  fsLabel(8, 186, "percent is from low flow (4 mA) to high flow (20 mA).", 1, ui::DIM);
  ui::status(wn ? "Push: program the FS10    Panel: back" : "Nothing to change.    Panel: back", wn ? ui::WARN : ui::DIM);
}

bool buildSession() {                                          // fills wq with what differs from the FS10
  wn = 0;
  if (!sameValue(gMin, oMin)) wq[wn++] = { ITEM_MIN, gMin, 1 };
  if (!sameValue(gMax, oMax)) wq[wn++] = { ITEM_MAX, gMax, 1 };
  float lim = finalLimit();
  if (!sameValue(lim, oLimit)) wq[wn++] = { ITEM_LIMIT, lim, 1 };
  if (isnan(oSep) || !sameValue(gSep, oSep)) wq[wn++] = { ITEM_HYST, gSep, 1 };
  return wn > 0;
}

void checkLoaded() {                                           // while mode == G_LOAD
  float a = pvOf(ITEM_MIN), b = pvOf(ITEM_MAX), l = pvOf(ITEM_LIMIT);
  if (!isnan(a) && !isnan(b) && !isnan(l) && (!isnan(pvOf(ITEM_HYST)) || readPasses >= 2)) {
    oMin = a; oMax = b; oLimit = l; oSep = pvOf(ITEM_HYST);
    oPct = b != a ? constrain((l - a) * 100.0f / (b - a), 0.0f, 100.0f) : 50.0f;
    gMin = oMin; gMax = oMax; gPct = oPct; gSep = isnan(oSep) ? DEFAULT_SEP : oSep;
    board::beep(1500, 30);
    gotoStep(G_MIN);
  } else if (readPasses >= 3 && quiet()) {
    board::beep(300, 200);
    openMenu();
    ui::status("No reply from the FS10 (check cable and power)", ui::BAD);
  }
}

void guidedInput(board::Event e) {
  switch (mode) {
    case G_LOAD:
      if (e.type == board::EV_PANEL) openMenu();
      break;
    case G_MIN: case G_MAX: case G_RELAY: case G_SEP:
      if (e.type == board::EV_FINE) stepTurn(e.delta, e.clicks, e.rate);
      else if (e.type == board::EV_PRESS) {
        board::beep(1500, 30);
        if (mode == G_MAX && gMax <= gMin) { board::beep(300, 200); ui::status("Max must be above min", ui::BAD); return; }
        if (mode == G_SEP) { buildSession(); mode = G_REVIEW; drawReview(); }
        else gotoStep((Mode)(mode + 1));
      } else if (e.type == board::EV_PANEL) {
        if (mode == G_MIN) openMenu(); else gotoStep((Mode)(mode - 1));
      }
      break;
    case G_REVIEW:
      if (e.type == board::EV_PRESS) {
        if (!buildSession()) { board::beep(300, 120); return; }
        if (gMax <= gMin) { board::beep(300, 200); gotoStep(G_MAX); ui::status("Max must be above min", ui::BAD); return; }
        fromGuided = true;
        startWrite();
      } else if (e.type == board::EV_PANEL) gotoStep(G_SEP);
      break;
    default: break;
  }
}

void programmerInput(board::Event e) {
  const Param &p = PARAMS[pmenu.selected];
  if (mode >= B_SCREEN) { bankInput(e); return; }
  switch (mode) {
    case M_MENU:
      if (e.type == board::EV_TURN) { if (ui::menuTurn(fmenu, e.clicks, true)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS) {
        board::beep(1500, 30);
        if (fmenu.selected == 0) toMonitor();
        else if (canProgram()) { if (fmenu.selected == 1) openGuided(); else if (fmenu.selected == 2) openList(); else openBanks(); }
      } else if (e.type == board::EV_PANEL) toMonitor();
      break;
    case G_LOAD: case G_MIN: case G_MAX: case G_RELAY: case G_SEP: case G_REVIEW:
      guidedInput(e);
      break;
    case P_LIST:
      if (e.type == board::EV_TURN) { if (ui::menuTurn(pmenu, e.clicks)) board::beep(2400, 3); }
      else if (e.type == board::EV_PRESS) {
        if (isnan(pv[pmenu.selected])) { board::beep(300, 120); ui::status("Not read from the FS10 yet", ui::WARN); return; }
        editValue = pv[pmenu.selected];
        mode = P_EDIT; drawEdit(); drawEditValue(); board::beep(1500, 30);
      } else if (e.type == board::EV_PANEL) openMenu();
      break;
    case P_EDIT:
      if (e.type == board::EV_TURN && p.item == ITEM_SIM) {
        static const float SIM_STATES[3] = { 1.0f, 0.0f, 10000000.0f };      // NORMAL, SIM LOW, SIM HIGH
        int i = editValue == 1.0f ? 0 : editValue == 0.0f ? 1 : editValue >= 1e6f ? 2 : 0;
        i = ((i + (e.clicks > 0 ? 1 : -1)) % 3 + 3) % 3;
        editValue = SIM_STATES[i];
        drawEditValue();
      } else if (e.type == board::EV_TURN && p.opts) {
        int cnt = optCount(p.opts), i = constrain((int)lroundf(editValue), 0, cnt - 1);
        editValue = (float)(((i + (e.clicks > 0 ? 1 : -1)) % cnt + cnt) % cnt);
        drawEditValue();
      } else if (e.type == board::EV_FINE && p.item != ITEM_SIM && !p.opts) {   // word rows (simulation, F/C ...) use EV_TURN above
        editValue = constrain(editValue + e.delta * p.step, p.lo, p.hi);
        if (p.dec) editValue = roundf(editValue / p.step) * p.step;
        drawEditValue();
      } else if (e.type == board::EV_PRESS) {
        if (sameValue(editValue, pv[pmenu.selected])) { board::beep(300, 120); ui::status("Same as the FS10: nothing to write", ui::WARN); return; }
        char b[40], v[16]; fmtParam(v, sizeof v, p, editValue);
        snprintf(b, sizeof b, "Write #%d = %s ?", p.item, v);
        wq[0] = { p.item, editValue, p.dec }; wn = 1; fromGuided = false;
        mode = P_CONFIRM; ui::banner(b, ui::WARN);
        ui::status("Push: write and save    Panel: cancel", ui::WARN);
      } else if (e.type == board::EV_PANEL) { mode = P_LIST; drawList(); }
      break;
    case P_CONFIRM:
      if (e.type == board::EV_PRESS) startWrite();
      else if (e.type == board::EV_PANEL) { mode = P_EDIT; drawEdit(); drawEditValue(); }
      break;
    case P_WRITING:
      break;                                   // finishes on its own (a few seconds at most)
    case P_RESULT:
      if (e.type == board::EV_PRESS || e.type == board::EV_PANEL) { if (fromGuided) openMenu(); else { mode = P_LIST; drawList(); } }
      break;
    default: break;
  }
}

// ---------------------------------------------------------------- screen
// rows: labels and values share one y per row (118, 140, 162, 184), clear of the trend bar and the status line
ui::Field fFlow    = { 8, 48, 0, 0, ui::FG, "", ui::FNT_HUGE, 184, 34, ui::AL_LEFT };
ui::Field fRelay   = { 204, 62, 0, 0, ui::FG, "", ui::FNT_HUGE, 104, 44, ui::AL_CENTER };
ui::Field fTemp    = { 70, 118, 0, 0, ui::FG, "", ui::FNT_BOLD, 90, 22, ui::AL_LEFT };
ui::Field fDr      = { 70, 140, 0, 0, ui::FG, "", ui::FNT_BOLD, 90, 22, ui::AL_LEFT };
ui::Field fLoop    = { 66, 162, 0, 0, ui::FG, "", ui::FNT_BOLD, 100, 22, ui::AL_LEFT };
ui::Field fSerial  = { 70, 184, 0, 0, ui::FG, "", ui::FNT_BOLD, 90, 22, ui::AL_LEFT };
ui::Field fSwPt    = { 226, 118, 0, 0, ui::FG, "", ui::FNT_BOLD, 88, 22, ui::AL_LEFT };
ui::Field fMin     = { 226, 140, 0, 0, ui::FG, "", ui::FNT_BOLD, 88, 22, ui::AL_LEFT };
ui::Field fMax     = { 226, 162, 0, 0, ui::FG, "", ui::FNT_BOLD, 88, 22, ui::AL_LEFT };
ui::Field fVin     = { 226, 184, 0, 0, ui::FG, "", ui::FNT_BOLD, 88, 22, ui::AL_LEFT };
ui::Field *const FIELDS[] = { &fFlow, &fRelay, &fTemp, &fDr, &fLoop, &fSerial, &fSwPt, &fMin, &fMax, &fVin };

void fmt(char *b, size_t n, float v, const char *f, const char *unit = "") {
  if (isnan(v)) snprintf(b, n, "--");
  else { char t[16]; snprintf(t, sizeof t, f, v); snprintf(b, n, "%s%s", t, unit); }
}

void drawStatic() {
  ui::clear();
  ui::header("FS10", usbMode ? "USB BRIDGE" : "STAND ALONE", usbMode ? ILI9341_CYAN : ui::OK);
  fsLabel(8, 27, "FLOW");
  ui::tft.drawRect(200, 34, 112, 78, ui::DIM);
  fsLabel(208, 40, "SWITCH");
  ui::tft.drawRect(GX - 1, GY - 1, GW + 2, GH + 2, ui::PANEL);
  const char *L[] = { "TEMP", "dR", "LOOP", "SN" }, *R[] = { "SW PT", "MIN", "MAX", "24V IN" };
  for (int i = 0; i < 4; i++) { fsLabel(8, 118 + i * 22, L[i]); fsLabel(166, 118 + i * 22, R[i]); }
  for (ui::Field *f : FIELDS) ui::fieldReset(*f);
  shownRelay = -2;
  needStatic = false;
  dirty = true;
}

void drawTrend() {
  for (int16_t x = 0; x < GW; x++) {
    ui::tft.drawFastVLine(GX + x, GY, GH, ui::BG);
    if (x < trendN) {
      int16_t h = trend[x] + 1;
      ui::tft.drawFastVLine(GX + x, GY + GH - h, h, ui::ACCENT);
    }
  }
}

void drawValues() {
  char b[24];
  fmt(b, sizeof b, rd.flowPct, "%.0f", " %");      ui::field(fFlow, b);
  fmt(b, sizeof b, rd.temp, "%.1f");               ui::field(fTemp, b);
  fmt(b, sizeof b, rd.dr, "%.1f");                 ui::field(fDr, b);
  float ma = board::loopmA();
  if (ma < 0.5f) strcpy(b, "--"); else snprintf(b, sizeof b, "%.2f mA", ma);
  ui::field(fLoop, b, (ma > 0.5f && (ma < 3.6f || ma > 21.0f)) ? ui::WARN : ui::FG);
  ui::field(fSerial, rd.serial);
  fmt(b, sizeof b, switchPointPct(), "%.0f", " %"); ui::field(fSwPt, b);
  fmt(b, sizeof b, rd.minFlow, "%.1f");            ui::field(fMin, b);
  fmt(b, sizeof b, rd.maxFlow, "%.1f");            ui::field(fMax, b);
  snprintf(b, sizeof b, "%.1f V", vinShown);
  ui::field(fVin, b, supplyOk ? ui::FG : ui::BAD);

  int8_t r = relayState();
  if (r != shownRelay) {
    shownRelay = r;
    uint16_t c = r == 1 ? ui::OK : r == 0 ? ui::WARN : ui::DIM;
    ui::tft.fillRect(201, 62, 110, 48, ui::BG);            // below the SWITCH label, over the HI/LO value only
    ui::field(fRelay, r == 1 ? "HI" : r == 0 ? "LO" : "--", c);
  }
  drawTrend();

  if (!supplyOk)          ui::status("No 24 V: switch on the 24 V supply", ui::BAD);
  else if (cableFault)    ui::status(usbMode ? "FS10 cable? (USB bridge still forwarding)" : "Check the FS10 cable (M12)", ui::WARN);
  else if (!isnan(rd.sim) && rd.sim != 1.0f) {            // the FS10 keeps this across power cycles
    char t[16], m[56]; simText(rd.sim, t, sizeof t);
    snprintf(m, sizeof m, "FS10 simulation is ON (%s): see Advanced", t);
    ui::status(m, ui::BAD);
  }
  else if (usbMode && pcIdle) ui::status("USB bridge: PC idle", ui::DIM);
  else                    ui::status(usbMode ? "USB bridge: PC software in control" : "Turn or push the knob: FS10 menu");
}

// ---------------------------------------------------------------- condition changes
void restartPolling() {
  configIndex = configPasses = 0;
  lastActivityMs = lastPcMs = millis();
  bridgePending = 0; lineLen = 0;
}

void serviceConditions() {
  bool usb = board::usbPresent(), sup = board::supply24();
  if (usb != usbMode) { usbMode = usb; restartPolling(); needStatic = true; }
  if (sup != supplyOk) {
    supplyOk = sup;
    if (!sup) clearReadings();
    restartPolling(); dirty = true;
  }

  // cable check (contacts unknown for 600 ms)
  int8_t r = relayState();
  if (r < 0) {
    if (!relayUnknownSince) relayUnknownSince = millis();
    if (!cableFault && supplyOk && millis() - relayUnknownSince >= CABLE_FAULT_MS) {
      cableFault = true; board::beep2(450, 450, 180, 80);
      if (!usbMode) clearReadings();
      dirty = true;
    }
  } else {
    relayUnknownSince = 0;
    if (cableFault) { cableFault = false; restartPolling(); dirty = true; }
    if (lastValidRelay == 0 && r == 1) { board::beep2(560, 870, 105, 40); board::flash(board::col::AMBER, 400); }       // LO -> HI
    else if (lastValidRelay == 1 && r == 0) { board::beep2(870, 560, 105, 40); board::flash(board::col::VIOLET, 400); }  // HI -> LO
    if (r != lastValidRelay) dirty = true;
    lastValidRelay = r;
  }

  bool idle = usbMode && millis() - lastPcMs >= PC_IDLE_MS;
  if (idle != pcIdle) { pcIdle = idle; dirty = true; }

  board::led(!supplyOk || cableFault, supplyOk && !cableFault && !usbMode, usbMode && supplyOk);
}

// ---------------------------------------------------------------- App hooks
void enter() {
  Serial1.begin(FS10_BAUD, SERIAL_8N1);
  rtt_tee::begin(); rtt_tee::meterTag("FS>");   // so the J-Link logger can attach before any traffic
  clearReadings();
  trendN = 0;
  usbMode = board::usbPresent();
  supplyOk = board::supply24();
  cableFault = false; relayUnknownSince = 0; lastValidRelay = relayState();
  restartPolling();
  needStatic = true;
}

void leave() {
  mode = MONITOR; wstep = W_DONE; banks.state = fs10banks::Session::IDLE;
  Serial1.end();
  board::led(false, false, false);
}

void run() {
  rtt_tee::service();
  static uint32_t lastLp = 0;                       // 4-20 mA loop sample every 20 ms into the RTT log (response timing)
  if (millis() - lastLp >= 20) { lastLp = millis(); rtt_tee::loopSample(board::loopVoltsNow()); }
  serviceConditions();
  if (mode != MONITOR) {
    // the programmer needs 24 V, the cable, and no PC on USB
    if (mode >= B_SCREEN && (!supplyOk || usbMode || cableFault)) {
      if (mode != B_RESULT) { banks.interrupted(); mode = B_RESULT; drawBankResult(); }
      return;
    }
    if (!supplyOk || usbMode) { if (mode != P_WRITING) closeProgrammer(); }
    else serviceProgrammer();
    if (mode == G_LOAD) checkLoaded();
    if (mode == P_LIST && listDirty && quiet()) { buildRows(); ui::menuDraw(pmenu, false); listDirty = false; }
    if (mode != MONITOR) return;
  }
  sampleLoopTrend();
  sampleVin();
  if (supplyOk) {                 // like the FS10 unit: no 24 V, no traffic
    if (usbMode) serviceBridge(); else serviceStandalone();
  }
  if (needStatic) drawStatic();
  // Redraw only when the serial line is quiet, so the screen never delays the bridge.
  if (dirty && millis() - lastDrawMs >= DRAW_MS && quiet() && !bridgePending) {
    lastDrawMs = millis(); dirty = false;
    drawValues();
  }
}

void input(board::Event e) {
  if (mode != MONITOR) { programmerInput(e); return; }
  // Monitor: turn or push the knob for the FS10 menu (panel = back to products, handled in main.cpp).
  if (e.type == board::EV_TURN || e.type == board::EV_PRESS || e.type == board::EV_LONG) {
    if (usbMode) { board::beep(300, 120); ui::status("USB bridge: unplug USB to use the FS10 menu", ui::WARN); }
    else { board::beep(1500, 30); openMenu(); }
  }
}

}  // namespace

// The panel button is Back: from the monitor it returns to the product menu, in USB bridge mode too (dropping the PC's
// session, the same as unplugging). atTop is true only when on the monitor and not in the bridge.
const App appFs10 = { "FS10 monitor", enter, leave, run, input, []() { return mode == MONITOR; } };
