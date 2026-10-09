// FS10 flow switch: power-supply monitor and USB bridge.
//
// Ported from the ATmega32U4 FS10 OLED firmware (build 2026-09-23 13:12), keeping
// its protocol and rules:
//  - FS10 serial is Serial1 (RS-232 via the MAX3232, M12 connector), 9600 8N1.
//    Commands are "*NNN" or "*meas" followed by CR. Replies are lines such as
//    "107=12.5" (item=value) or measurement lines containing FLOW / TEMP.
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
#include <math.h>

namespace {

constexpr uint32_t FS10_BAUD = 9600;
constexpr uint16_t MEAS_MS = 500, CONFIG_MS = 250, QUIET_MS = 100;
constexpr uint16_t CABLE_FAULT_MS = 600, PC_IDLE_MS = 5000, DRAW_MS = 250;
constexpr uint8_t CONFIG_PASSES = 4;
constexpr uint8_t LINE_LEN = 64;

// item numbers read during configuration
constexpr int ITEM_SERIAL = 32, ITEM_MIN = 107, ITEM_MAX = 108, ITEM_LIMIT = 112;
constexpr int ITEM_DR = 227, ITEM_PCT = 234, ITEM_PCT_ALT = 235, ITEM_REFTEMP = 238;
const char *const CONFIG_CMDS[] = { "*107", "*108", "*112", "*238", "*227", "*032" };

// ---------------------------------------------------------------- readings
struct Readings {
  float flowPct, temp, dr, minFlow, maxFlow, limit;
  char serial[16];
};
Readings rd;

void clearReadings() {
  rd.flowPct = rd.temp = rd.dr = rd.minFlow = rd.maxFlow = rd.limit = NAN;
  strcpy(rd.serial, "--");
}

bool configComplete() {
  return strcmp(rd.serial, "--") != 0 && !isnan(rd.temp) && !isnan(rd.dr) &&
         !isnan(rd.minFlow) && !isnan(rd.maxFlow) && !isnan(rd.limit);
}

float switchPointPct() {
  if (isnan(rd.limit) || isnan(rd.minFlow) || isnan(rd.maxFlow) || rd.maxFlow == rd.minFlow) return NAN;
  float p = (rd.limit - rd.minFlow) * 100.0f / (rd.maxFlow - rd.minFlow);
  return constrain(p, 0.0f, 100.0f);
}

// ---------------------------------------------------------------- state
uint8_t configIndex = 0, configPasses = 0;
uint32_t lastConfigMs = 0, lastMeasMs = 0, lastActivityMs = 0, lastPcMs = 0;
uint32_t relayUnknownSince = 0, lastDrawMs = 0;
bool usbMode = false, supplyOk = false, cableFault = false, pcIdle = false;
bool needStatic = true, dirty = true;
int8_t shownRelay = -2, lastValidRelay = -1;
uint8_t bridgeBuf[256]; uint16_t bridgePending = 0;
char line[LINE_LEN]; uint8_t lineLen = 0;

// trend graph: flow % history
constexpr int16_t GX = 8, GY = 84, GW = 180, GH = 28;
uint8_t trend[GW]; uint8_t trendN = 0;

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

// "NNN=value" or "NNN>value" (the item number may follow other text)
bool parseItem(const char *s) {
  const char *sep = strpbrk(s, "=>");
  if (!sep) return false;
  const char *a = sep;
  while (a > s && isdigit((unsigned char)a[-1])) a--;
  if (a == sep) return false;
  int item = atoi(a);
  float v;
  if (!parseNumber(sep + 1, &v)) return false;
  switch (item) {
    case ITEM_SERIAL:  snprintf(rd.serial, sizeof rd.serial, "%ld", lroundf(v)); break;
    case ITEM_MIN:     rd.minFlow = v; break;
    case ITEM_MAX:     rd.maxFlow = v; break;
    case ITEM_LIMIT:   rd.limit = v; break;
    case ITEM_DR:      rd.dr = v; break;
    case ITEM_PCT: case ITEM_PCT_ALT: rd.flowPct = constrain(v, 0.0f, 100.0f); break;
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

void parseLine(const char *s) {
  bool changed = parseItem(s);
  float v;
  if (parseKey(s, "FLOW %", &v) || parseKey(s, "FLOW", &v)) {
    rd.flowPct = constrain(v, 0.0f, 100.0f); addTrend(rd.flowPct); changed = true;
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
    if (++configIndex >= 6) { configIndex = 0; configPasses++; }
    lastConfigMs = lastMeasMs = t;
    return;
  }
  if (t - lastMeasMs >= MEAS_MS && quiet()) { send("*meas"); lastMeasMs = t; }
}

void serviceBridge() {
  // PC -> FS10: only as much as the UART can take right now.
  uint8_t n = 0;
  while (n < 64 && Serial.available() && Serial1.availableForWrite() > 0) {
    Serial1.write((uint8_t)Serial.read()); n++;
  }
  if (n) { lastActivityMs = lastPcMs = millis(); board::flash(false, false, true, 30); }

  // FS10 -> PC: keep unsent bytes until the host accepts them.
  while (Serial1.available() && bridgePending < sizeof bridgeBuf) {
    uint8_t b = (uint8_t)Serial1.read();
    bridgeBuf[bridgePending++] = b;
    watchByte((char)b);
    lastActivityMs = millis();
  }
  if (bridgePending) {
    int room = Serial.availableForWrite();
    if (room > 0) {
      size_t w = Serial.write(bridgeBuf, min((int)bridgePending, room));
      if (w > 0) {
        bridgePending -= w;
        memmove(bridgeBuf, bridgeBuf + w, bridgePending);
        board::flash(false, true, false, 30);
      }
    }
  }
}

// ---------------------------------------------------------------- screen
ui::Field fFlow    = { 8, 46, 4, 6, ui::FG, "" };
ui::Field fRelay   = { 214, 58, 4, 2, ui::FG, "" };
ui::Field fTemp    = { 56, 122, 2, 8, ui::FG, "" };
ui::Field fDr      = { 56, 144, 2, 8, ui::FG, "" };
ui::Field fLoop    = { 56, 166, 2, 8, ui::FG, "" };
ui::Field fSerial  = { 56, 188, 2, 8, ui::FG, "" };
ui::Field fSwPt    = { 214, 122, 2, 8, ui::FG, "" };
ui::Field fMin     = { 214, 144, 2, 8, ui::FG, "" };
ui::Field fMax     = { 214, 166, 2, 8, ui::FG, "" };
ui::Field fVin     = { 214, 188, 2, 8, ui::FG, "" };
ui::Field *const FIELDS[] = { &fFlow, &fRelay, &fTemp, &fDr, &fLoop, &fSerial, &fSwPt, &fMin, &fMax, &fVin };

void fmt(char *b, size_t n, float v, const char *f, const char *unit = "") {
  if (isnan(v)) snprintf(b, n, "--");
  else { char t[16]; snprintf(t, sizeof t, f, v); snprintf(b, n, "%s%s", t, unit); }
}

void drawStatic() {
  ui::clear();
  ui::header("FS10", usbMode ? "USB BRIDGE" : "STAND ALONE", usbMode ? ILI9341_CYAN : ui::OK);
  ui::label(8, 34, "FLOW");
  ui::tft.drawRect(200, 34, 112, 78, ui::DIM);
  ui::label(208, 40, "SWITCH");
  ui::tft.drawRect(GX - 1, GY - 1, GW + 2, GH + 2, ui::PANEL);
  const char *L[] = { "TEMP", "dR", "LOOP", "SN" }, *R[] = { "SW PT", "MIN", "MAX", "24V IN" };
  for (int i = 0; i < 4; i++) { ui::label(8, 126 + i * 22, L[i]); ui::label(166, 126 + i * 22, R[i]); }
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
  snprintf(b, sizeof b, "%.1f V", board::vin());
  ui::field(fVin, b, supplyOk ? ui::FG : ui::BAD);

  int8_t r = relayState();
  if (r != shownRelay) {
    shownRelay = r;
    uint16_t c = r == 1 ? ui::OK : r == 0 ? ui::WARN : ui::DIM;
    ui::tft.fillRect(201, 52, 110, 58, ui::BG);
    ui::field(fRelay, r == 1 ? "HI" : r == 0 ? "LO" : "--", c);
  }
  drawTrend();

  if (!supplyOk)          ui::status("No 24 V: switch on the 24 V supply", ui::BAD);
  else if (cableFault)    ui::status(usbMode ? "FS10 cable? (USB bridge still forwarding)" : "Check the FS10 cable (M12)", ui::WARN);
  else if (usbMode && pcIdle) ui::status("USB bridge: PC idle", ui::DIM);
  else                    ui::status(usbMode ? "USB bridge: PC software in control" : "Push: re-read settings    Knob+button 1 s: products");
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
    if (lastValidRelay == 0 && r == 1) board::beep2(560, 870, 105, 40);       // LO -> HI
    else if (lastValidRelay == 1 && r == 0) board::beep2(870, 560, 105, 40);  // HI -> LO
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
  clearReadings();
  trendN = 0;
  usbMode = board::usbPresent();
  supplyOk = board::supply24();
  cableFault = false; relayUnknownSince = 0; lastValidRelay = relayState();
  restartPolling();
  needStatic = true;
}

void leave() {
  Serial1.end();
  board::led(false, false, false);
}

void run() {
  serviceConditions();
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
  if (e.type == board::EV_PANEL || e.type == board::EV_PRESS) {
    if (!usbMode) { clearReadings(); trendN = 0; restartPolling(); dirty = true; board::beep(1200, 40); }
  }
}

}  // namespace

const App appFs10 = { "FS10 monitor", enter, leave, run, input };
