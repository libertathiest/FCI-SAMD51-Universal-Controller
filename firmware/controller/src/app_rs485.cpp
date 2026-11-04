// RS-485 diagnostics. Passive by default; active tests require a deliberate hold.
#include "app.h"
#include "ui.h"
#include "rs485_rx.h"
#include <stdio.h>
#include <string.h>

namespace {

constexpr uint16_t GOLD = 0xFFE0, NAVY = 0x018B;

enum Page { PAGE_MENU, PAGE_MONITOR, PAGE_PORT_INFO, PAGE_TRANSMIT, PAGE_SELF, PAGE_EXTERNAL, PAGE_ST80, PAGE_DIAGNOSTICS };
Page page = PAGE_MENU;
uint8_t menuSel = 0;
const char *const choices[] = {"Receive monitor", "Port settings / pins", "TX 0x55 burst", "Local self-echo", "External echo"};
const char *const modbusChoices[] = {"ST80 Modbus read", "RS-485 Diagnostics"};
const uint8_t pattern[] = {0x55, 0xAA, 0x00, 0xFF, 0x46, 0x43, 0x49, 0x0D};
// Modbus single-shot FC03: slave 1, public registers 4101-4102 (PDU start 4100).
// FCI manual Table 20 and zero-based note p73; Table 24 already uses 4100.
// Never sends writes; bus must have no other master.
uint8_t mbRx[32] = {}, mbLen = 0;
uint32_t mbTx = 0, mbValid = 0, mbCrcBad = 0;
bool mbPending = false, mbOverflow = false;
uint32_t mbLastUs = 0, mbLostStart = 0;
uint8_t mbSavedBaud = 3, mbSavedFmt = rs485::F_8N1;
// RX timestamps mark character completion: 1.5 idle characters plus one received character.
constexpr uint32_t MB_FRAME_US = 4011, MB_CHAR_GAP_US = 2865;
char mbStatus[44] = "Hold to read flow registers";
uint16_t modbusCrc(const uint8_t *data, unsigned len) {
  uint16_t crc = 0xFFFF;
  for (unsigned i = 0; i < len; ++i) {
    crc ^= data[i];
    for (unsigned b = 0; b < 8; ++b) crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : crc >> 1;
  }
  return crc;
}
void mbFinish() {
  mbPending = false;
  if (mbOverflow || rs485::stats().lost != mbLostStart || mbLen < 5) { snprintf(mbStatus, sizeof mbStatus, "Bad length: %u", mbLen); return; }
  uint16_t crc = modbusCrc(mbRx, mbLen - 2);
  if (mbRx[mbLen - 2] != (uint8_t)crc || mbRx[mbLen - 1] != (uint8_t)(crc >> 8)) {
    ++mbCrcBad; snprintf(mbStatus, sizeof mbStatus, "CRC error (%u bytes)", mbLen); return;
  }
  if (mbRx[0] != 1) { snprintf(mbStatus, sizeof mbStatus, "Wrong slave: %u", mbRx[0]); return; }
  if (mbLen == 5 && mbRx[1] == 0x83) {
    snprintf(mbStatus, sizeof mbStatus, "Modbus exception: %02X", mbRx[2]); return;
  }
  if (mbLen != 9 || mbRx[1] != 3 || mbRx[2] != 4) {
    snprintf(mbStatus, sizeof mbStatus, "Unexpected reply (%u bytes)", mbLen); return;
  }
  ++mbValid;
  snprintf(mbStatus, sizeof mbStatus, "PASS: flow registers received");
}
uint8_t echoed = 0;
bool testing = false, mismatch = false;
uint32_t testStart = 0;
const char *result = "Ready - driver off";

constexpr uint8_t LINES = 7, SHOWN_BYTES = 12;

struct FrameLine { uint32_t n; uint16_t len; uint8_t bytes[SHOWN_BYTES]; uint8_t err; };

uint8_t baudIdx = 3, fmt = rs485::F_8N1, sel = 0;        // 9600 8N1 to start; sel 0 = baud, 1 = format
FrameLine lines[LINES];                                   // newest first
uint32_t frames = 0, gapUs = 4000, lastByteUs = 0, rate = 0, lastRateBytes = 0, lastRateMs = 0, lastRxMs = 0, lastDrawMs = 0;
FrameLine cur;
bool dirty = true, wasActive = false;

void setGap() {
  uint32_t g = (uint32_t)(38500000ULL / rs485::BAUDS[baudIdx]);
  gapUs = g < 300 ? 300 : g;
}

void startRx() {
  rs485::begin(rs485::BAUDS[baudIdx], (rs485::Format)fmt);
  setGap();
  memset(&cur, 0, sizeof cur);
}

void clearAll() {
  rs485::clearStats();
  lastRateMs = millis();
  memset(lines, 0, sizeof lines); memset(&cur, 0, sizeof cur);
  frames = 0; rate = 0; lastRateBytes = 0; dirty = true;
}

void finishFrame() {
  if (!cur.len) return;
  for (int i = LINES - 1; i > 0; i--) lines[i] = lines[i - 1];
  cur.n = ++frames;
  lines[0] = cur;
  memset(&cur, 0, sizeof cur);
  dirty = true;
}


bool caretOn() { return (millis() / 500) & 1; }          // the caret blinks at 1 Hz

void box(int16_t x, const char *title, const char *value, bool selected) {
  ui::tft.fillRoundRect(x, 29, 154, 36, 5, selected ? ui::ACCENT : ui::PANEL);
  if (selected) ui::tft.drawRoundRect(x, 29, 154, 36, 5, ui::FG);      // white frame on the selected field
  ui::put(ui::FNT_TEXT, x + 7, 29, 136, 18, title, selected ? ui::FG : ui::DIM);
  ui::put(ui::FNT_TEXTB, x + 6, 43, 136, 21, value, ui::FG);           // Sans Bold 9 pt
}

// One traffic line as text: frame number, length, then the first bytes in hex.
void rowText(uint8_t i, char *b, size_t n) {
  const FrameLine &f = lines[i];
  int k = snprintf(b, n, "%5lu %3u ", (unsigned long)f.n, f.len);
  uint8_t m = f.len < SHOWN_BYTES ? f.len : SHOWN_BYTES;
  for (uint8_t j = 0; j < m && k < (int)n - 4; j++) k += snprintf(b + k, n - k, "%02X ", f.bytes[j]);
  if (f.len > SHOWN_BYTES) snprintf(b + k, n - k, "..");
}

// The caret sits in the traffic area, just after the newest line (where the next frame lands).
// It only blinks its own cell, which is blank space after the text, so the text is never redrawn for it.
void drawCaret() {
  char b[56] = "";
  int16_t x = 6;
  if (lines[0].len) { rowText(0, b, sizeof b); x = 6 + (int16_t)strlen(b) * 6; }
  else x = 306;
  ui::tft.fillRect(x, 112, 5, 8, caretOn() ? ui::FG : ui::BG);
}

void frame(const char *title) {
  ui::put(ui::FNT_TEXTB, 8, 30, 304, 24, title, GOLD);
  ui::tft.drawFastHLine(8, 56, 304, ui::DIM);
}
void row(uint8_t i, const char *label, const char *value, uint16_t color = ui::FG) {
  int16_t y = 61 + i * 27;
  ui::put(ui::FNT_TEXT, 9, y, 157, 25, label, ui::FG);
  ui::put(ui::FNT_TEXTB, 168, y, 143, 25, value, color, ui::AL_RIGHT);
}
void note(const char *text, uint16_t color) { ui::put(ui::FNT_TEXT, 8, 174, 304, 28, text, color, ui::AL_CENTER); }

void drawDiagnostic() {
  ui::header(page == PAGE_MENU || page == PAGE_ST80 ? "Modbus Tester" : "RS-485 Diagnostics", "", 0, NAVY);
  ui::tft.fillRect(0, 27, ui::W, ui::STATUS_Y - 27, ui::BG);
  char b[80];
  if (page == PAGE_MENU || page == PAGE_DIAGNOSTICS) {
    const bool root = page == PAGE_MENU;
    for (uint8_t i = 0; i < (root ? 2 : 5); ++i) {
      bool selected = i == menuSel;
      ui::tft.fillRoundRect(6, 32 + 29*i, 306, 26, 4, selected ? GOLD : ui::PANEL);
      ui::put(ui::FNT_TEXTB, 14, 32 + 29*i, 287, 26, root ? modbusChoices[i] : choices[i], selected ? ui::BG : ui::FG);
    }
    ui::status(root ? "Turn: select  Push: open  Red: exit" : "Turn: select  Push: open  Red: back");
    return;
  }
  // same layout as the HART browser: gold title over a rule, label/value rows, centred note at the foot
  snprintf(b, sizeof b, "%lu baud", (unsigned long)rs485::BAUDS[baudIdx]);
  const char *fmtText = rs485::formatName((rs485::Format)fmt);
  if (page == PAGE_PORT_INFO) {
    frame("Port settings / pins");
    row(0, "Baud", b, sel == 0 ? GOLD : ui::FG);
    row(1, "Format", fmtText, sel == 1 ? GOLD : ui::FG);
    row(2, "TX / RX", "PB02 / PB03");
    row(3, "DE / /RE", "PA05 / PA04");
    note("J11: check A/B and termination", ui::DIM);
    ui::status("Turn: change  Push: field  Red: back");
    return;
  }
  if (page == PAGE_ST80) {
    frame("ST80 Modbus RTU - read only");
    row(0, "Slave / port", "1 / 9600 8E1");
    row(1, "Function", "03  read holding");
    row(2, "Registers", "4101 - 4102");
    snprintf(b, sizeof b, "%lu/%lu/%lu", (unsigned long)mbTx,
             (unsigned long)mbValid, (unsigned long)mbCrcBad);
    row(3, "TX / OK / CRC", b);
    note(mbStatus, strncmp(mbStatus, "PASS", 4) == 0 ? ui::OK : ui::FG);
    ui::status("Hold: read once  Red: back");
    return;
  }
  frame(page == PAGE_TRANSMIT ? choices[2] : page == PAGE_SELF ? choices[3] : choices[4]);
  rs485::Stats stats = rs485::stats();
  char counts[40];
  snprintf(counts, sizeof counts, "%lu / %lu / %lu", (unsigned long)stats.bytes,
    (unsigned long)(stats.parity + stats.framing + stats.overrun), (unsigned long)stats.lost);
  row(0, "Baud", b);
  row(1, "Format", fmtText);
  row(2, "RX / err / lost", counts);
  row(3, "Bench", "unplug live bus", ui::WARN);
  uint16_t color = strncmp(result, "PASS", 4) == 0 ? ui::OK :
    (strncmp(result, "FAIL", 4) == 0 || strstr(result, "timeout")) ? ui::WARN : ui::FG;
  bool idle = strncmp(result, "Ready", 5) == 0;
  note(idle ? "Never short A to B" : result, idle ? ui::DIM : color);
  ui::status("Hold: run once  Red: back");
}

void draw() {
  lastDrawMs = millis();
  dirty = false;
  if (page != PAGE_MONITOR) { drawDiagnostic(); return; }
  bool active = rs485::stats().bytes && millis() - lastRxMs < 1000;
  wasActive = active;
  ui::header("RS-485 monitor", "", 0, NAVY);
  // state badge: big and high-contrast, so IDLE and RX read from across the bench
  ui::tft.fillRoundRect(ui::W - 74, 4, 70, 18, 4, active ? ui::OK : ui::FG);
  ui::put(ui::FNT_TEXTB, ui::W - 74, 4, 70, 18, active ? "RX" : "IDLE", ui::BG, ui::AL_CENTER);
  ui::tft.fillRect(0, 27, ui::W, ui::STATUS_Y - 27, ui::BG);

  char b[56];
  snprintf(b, sizeof b, "%lu baud", (unsigned long)rs485::BAUDS[baudIdx]);
  box(4, "BAUD", b, sel == 0);
  box(162, "FORMAT", rs485::formatName((rs485::Format)fmt), sel == 1);

  rs485::Stats s = rs485::stats();
  snprintf(b, sizeof b, "RX %lu   frames %lu   %lu B/s", (unsigned long)s.bytes, (unsigned long)frames, (unsigned long)rate);
  ui::put(ui::FNT_TEXT, 6, 66, 308, 21, b, ui::FG);
  snprintf(b, sizeof b, "P %lu   F %lu   overrun %lu%s", (unsigned long)s.parity, (unsigned long)s.framing,
           (unsigned long)s.overrun, s.lost ? "   LOST" : "");
  ui::put(ui::FNT_TEXT, 6, 87, 308, 21, b, (s.parity || s.framing || s.overrun || s.lost) ? ui::WARN : ui::DIM);

  for (uint8_t i = 0; i < LINES; i++) {
    if (!lines[i].len) continue;
    rowText(i, b, sizeof b);
    ui::label(6, 112 + i * 12, b, 1, lines[i].err ? ui::WARN : (i == 0 ? ui::FG : ui::DIM));
  }
  if (!lines[0].len) {
    ui::put(ui::FNT_TEXT, 8, 116, 304, 25, "No traffic yet", ui::DIM);
    ui::put(ui::FNT_TEXT, 8, 142, 304, 25, "Listening on A/B - driver off", ui::DIM);
  }
  drawCaret();
  ui::status("Turn: change  Push: next  Hold: clear");
}

void enter() {
  page = PAGE_MENU; menuSel = 0; testing = false; mbPending = false;
  clearAll();
  lastRxMs = 0; lastRateMs = millis();
  startRx();
  draw();
}

void leave() {
  rs485::end(); mbPending = false;
  if (page == PAGE_ST80) { baudIdx = mbSavedBaud; fmt = mbSavedFmt; }
}

void run() {
  rs485::poll();
  rs485::Byte b;
  for (unsigned drained = 0; drained < 256 && rs485::read(b); ++drained) {
    if (mbPending && page == PAGE_ST80 && mbLen &&
        (uint32_t)(b.us - mbLastUs) >= MB_FRAME_US) mbFinish();
    if (mbPending && page == PAGE_ST80) {
      if (mbLen && (uint32_t)(b.us - mbLastUs) > MB_CHAR_GAP_US) mbOverflow = true;
      mbLastUs = b.us;
      if (mbLen < sizeof mbRx) mbRx[mbLen++] = b.data;
      else mbOverflow = true;
      if (b.err) mbOverflow = true;
    }
    if (testing && page != PAGE_TRANSMIT) {
      if (echoed >= sizeof pattern || b.data != pattern[echoed] || b.err) mismatch = true;
      if (echoed < 255) ++echoed;
    }
    if (cur.len && (uint32_t)(b.us - lastByteUs) > gapUs) finishFrame();
    if (cur.len < SHOWN_BYTES) cur.bytes[cur.len] = b.data;
    if (cur.len < 0xFFFF) cur.len++;
    cur.err |= b.err;
    lastByteUs = b.us;
    lastRxMs = millis();
    dirty = true;
  }
  if (cur.len && (uint32_t)(micros() - lastByteUs) > gapUs) finishFrame();    // the gap has passed: the frame is complete

  uint32_t now = millis();
  if (mbPending && page == PAGE_ST80) {
    // Frame boundaries use captured byte times, even when display work delays draining.
    if (mbLen && (uint32_t)(micros() - mbLastUs) >= MB_FRAME_US) {
      mbFinish(); dirty = true;
    } else if (now - testStart > 1000) {
      mbPending = false;
      snprintf(mbStatus, sizeof mbStatus, "Timeout (%u bytes)", mbLen);
      dirty = true;
    }
  }
  if (testing) {
    if (rs485::txState() == rs485::TX_TIMEOUT) { result = "TX timeout - reopen screen to retry"; testing = false; }
    else if (rs485::txState() == rs485::TX_DONE && page == PAGE_TRANSMIT) { result = "TX complete - driver off"; testing = false; }
    else if (now - testStart >= 2000) {
      result = echoed == sizeof pattern && !mismatch && !rs485::stats().lost &&
        !rs485::stats().parity && !rs485::stats().framing && !rs485::stats().overrun ?
        "PASS: exact echo received" : echoed ? "FAIL: echo mismatch / RX error" : "FAIL: no echo (2 second timeout)";
      testing = false;
    }
    dirty = true;
  }
  if (now - lastRateMs >= 1000) {
    uint32_t total = rs485::stats().bytes;
    rate = total - lastRateBytes; lastRateBytes = total; lastRateMs = now; dirty = true;
  }
  bool active = rs485::stats().bytes && now - lastRxMs < 1000;
  if (active != wasActive) dirty = true;
  static bool lastCaret = false;
  if (page == PAGE_MONITOR && caretOn() != lastCaret) { lastCaret = caretOn(); drawCaret(); }   // cursor blink: a few pixels, no full redraw
  if (dirty && now - lastDrawMs >= 100) draw();
}

bool atTop() { return page == PAGE_MENU; }

void input(board::Event e) {
  if (e.type == board::EV_PANEL) {
    rs485::end(); testing = false; mbPending = false;
    if (page == PAGE_ST80) { baudIdx = mbSavedBaud; fmt = mbSavedFmt; }
    menuSel = page == PAGE_ST80 ? 0 : page == PAGE_DIAGNOSTICS ? 1 : (uint8_t)(page - 1);
    page = (page == PAGE_ST80 || page == PAGE_DIAGNOSTICS) ? PAGE_MENU : PAGE_DIAGNOSTICS;
    startRx(); dirty = true; return;
  }
  if (page == PAGE_MENU || page == PAGE_DIAGNOSTICS) {
    const bool root = page == PAGE_MENU;
    const uint8_t count = root ? 2 : 5;
    if (e.type == board::EV_TURN) menuSel = (menuSel + (e.clicks > 0 ? 1 : count - 1)) % count;
    if (e.type == board::EV_PRESS) {
      page = root ? (menuSel == 0 ? PAGE_ST80 : PAGE_DIAGNOSTICS) : (Page)(menuSel + 1);
      if (page == PAGE_DIAGNOSTICS) menuSel = 0;
      result = "Ready - driver off";
      if (page == PAGE_ST80) { mbSavedBaud = baudIdx; mbSavedFmt = fmt; baudIdx = 3; fmt = rs485::F_8E1; mbPending = false;
        strcpy(mbStatus, "Hold to read flow registers"); }
      startRx(); clearAll();
    }
    dirty = true; return;
  }
  if (page == PAGE_ST80) {
    if (e.type == board::EV_LONG && !mbPending) {
      // Public register 4101 -> on-wire address 4100 (0x1004).
      uint8_t request[8] = {1, 3, 0x10, 0x04, 0, 2, 0, 0};
      uint16_t crc = modbusCrc(request, 6);
      request[6] = (uint8_t)crc; request[7] = (uint8_t)(crc >> 8);
      // Empty queued receive data from any previous test.
      rs485::Byte discard;
      while (rs485::read(discard)) {}
      if (!rs485::send(request, sizeof request, false)) {
        strcpy(mbStatus, "Not sent: bus busy");
      } else {
        // Continuous DRE servicing prevents illegal intra-frame RTU gaps.
        // Bounded driver watchdog prevents an infinite loop on UART failure.
        while (rs485::txState() == rs485::TX_BUSY) rs485::poll();
        if (rs485::txState() == rs485::TX_TIMEOUT) {
          strcpy(mbStatus, "TX timeout; reopen menu");
        } else {
          ++mbTx; mbLen = 0; mbOverflow = false; mbPending = true;
          mbLostStart = rs485::stats().lost;
          testStart = millis(); strcpy(mbStatus, "Waiting for ST80 reply...");
        }
      }
      dirty = true;
    }
    return;
  }
  if (page == PAGE_TRANSMIT || page == PAGE_SELF || page == PAGE_EXTERNAL) {
    if (e.type == board::EV_LONG && !testing) {
      uint8_t burst[16]; memset(burst, 0x55, sizeof burst);
      bool sent = rs485::send(page == PAGE_TRANSMIT ? burst : pattern,
                             page == PAGE_TRANSMIT ? sizeof burst : sizeof pattern, page == PAGE_SELF);
      if (sent) {
        clearAll(); echoed = 0; mismatch = false; testing = true;
        testStart = millis(); result = "Running...";
      } else result = "Not sent: busy bus / reopen to retry";
      dirty = true;
    }
    return;
  }
  if (e.type == board::EV_TURN) {
    int d = e.clicks > 0 ? 1 : -1;
    if (sel == 0) baudIdx = (uint8_t)(((int)baudIdx + d + (int)rs485::N_BAUDS) % (int)rs485::N_BAUDS);
    else          fmt = (uint8_t)(((int)fmt + d + rs485::N_FORMATS) % rs485::N_FORMATS);
    startRx();
    clearAll();
    board::beep(2400, 3);
    dirty = true;
  } else if (e.type == board::EV_PRESS) {
    sel ^= 1; board::beep(1500, 30); dirty = true;
  } else if (e.type == board::EV_LONG) {
    clearAll(); board::beep(900, 60);
  }
}

}  // namespace

const App appRs485 = { "Modbus Tester", enter, leave, run, input, atTop };
