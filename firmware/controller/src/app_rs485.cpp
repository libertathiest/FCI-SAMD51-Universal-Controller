// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// RS-485 diagnostics. Passive by default; active tests require a deliberate hold.
#include "app.h"
#include "ui.h"
#include "rs485_rx.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

namespace {

constexpr uint16_t GOLD = 0xFFE0, NAVY = 0x018B;

enum Page { PAGE_MENU, PAGE_MONITOR, PAGE_PORT_INFO, PAGE_TRANSMIT, PAGE_SELF, PAGE_EXTERNAL, PAGE_ST80, PAGE_DIAGNOSTICS };
Page page = PAGE_MENU;
uint8_t menuSel = 0;
const char *const choices[] = {"Receive monitor", "Port settings / pins", "TX 0x55 burst", "Local self-echo", "External echo"};
const char *const modbusChoices[] = {"ST80 live readings", "RS-485 Diagnostics"};
const uint8_t pattern[] = {0x55, 0xAA, 0x00, 0xFF, 0x46, 0x43, 0x49, 0x0D};
// Read-only ST80 FC03 cycle: process values, units, status and totalizer state.
// Slave 1, 9600 8E1; single cycle or explicitly enabled live polling.
// FCI manual Table 20 and zero-based note p73; Table 24 already uses 4100.
// Never sends writes; bus must have no other master.
uint8_t mbRx[32] = {}, mbLen = 0;
uint32_t mbTx = 0, mbValid = 0, mbCrcBad = 0;
uint32_t mbErrors = 0, mbTimeouts = 0, mbGoodMs = 0, mbResponseMs = 0, mbRequestMs = 0, mbNextMs = 0;
bool mbLive = false, mbHaveFlow = false, mbHealthy = false;
float mbFlow = 0;
uint16_t mbWords[2] = {};
enum MbField { MB_FLOW, MB_TEMP, MB_TOTAL, MB_UNITS, MB_STATUS, MB_ENABLED, MB_FIELDS };
struct MbSample {
  bool have = false, ok = false;
  uint32_t at = 0;
  double value = 0;
  uint16_t words[4] = {};
  uint8_t count = 0;
  char error[32] = "Not read";
};
MbSample mbSamples[MB_FIELDS];
// The last units reply as received, kept apart from mbSamples[MB_UNITS] so that a reply whose
// code is NOT recognised is still visible on the diagnostics screen.  Diagnostic only: it is
// never used to label a value, so an unverified unit map still cannot reach the readings.
uint16_t mbUnitRaw[3] = {};
uint8_t mbUnitRawCount = 0;
MbField mbField = MB_FLOW;
// Which meter to talk to, and on what line settings.  A commissioned meter is the FIXED
// party: its unit id and line settings were assigned by whoever installed it, and it may
// share the bus with others, so the controller has to adapt to the meter rather than ask
// the technician to renumber someone else's instrument.  Defaults are the ST80 factory
// settings, so a bench meter still works with no setup at all.
constexpr uint8_t MB_DEF_SLAVE = 1, MB_DEF_BAUD = 3, MB_DEF_FMT = rs485::F_8E1;  // ST80 factory: 1, 9600, 8E1
uint8_t mbSlave = MB_DEF_SLAVE;
uint8_t mbBaudIdx = MB_DEF_BAUD, mbFmt = MB_DEF_FMT;
uint8_t mbEdit = 0;                             // 0 = not editing, else the field 1..MB_EDIT_FIELDS
constexpr uint8_t MB_EDIT_FIELDS = 3;           // address, baud, format
constexpr uint8_t MB_SLAVE_MIN = 1, MB_SLAVE_MAX = 247;
bool mbCycle = false, mbAlternateMap = false, mbUnitRetry = false, mbStatusTwo = false;
uint8_t mbCycleErrors = 0;
uint8_t mbView = 0; // overview, flow, temperature, total, status, diagnostics, setup
constexpr uint8_t MB_VIEW_SETUP = 6;
const char *const mbNames[] = {"Flow", "Temperature", "Totalizer", "Units", "Meter status", "Totalizer state"};
uint16_t mbAddress() {
  switch (mbField) {
    case MB_FLOW: return 4100; case MB_TEMP: return 4102; case MB_TOTAL: return 4104;
    case MB_UNITS: return mbAlternateMap ? 4019 : 4119;
    case MB_STATUS: return mbAlternateMap ? 4024 : 4124;
    default: return 4117;
  }
}
// How many words a given field has, independent of which field is being polled now.
uint8_t mbCountFor(MbField f) {
  switch (f) { case MB_TOTAL: return 4; case MB_UNITS: return 3;
    // The two documented status families differ in HOW MANY status words exist, not just
    // where they live.  Table 24 defines three (4124/4125/4126), but Table 20 defines only
    // two: "Device (Sensor 1) Status Code #1" 4025 and "#2" 4026.  Register 4027 is
    // undocumented, so on the alternate map ask for 2 words outright - a real ST80 answers
    // the 3-word read there WITHOUT an exception, so waiting for mbStatusTwo to be set
    // would show the contents of an undefined register as a third meter status word.
    case MB_STATUS: return (mbStatusTwo || mbAlternateMap) ? 2 : 3;
    case MB_ENABLED: return 1; default: return 2; }
}
uint8_t mbCount() { return mbCountFor(mbField); }
float mbFloat(const uint8_t *p) {
  uint32_t bits = ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
  float value; memcpy(&value, &bits, 4); return value;
}
double mbDouble(const uint8_t *p) {
  static_assert(sizeof(double) == 8, "ST80 totalizer requires IEEE binary64");
  uint64_t bits = 0; for (unsigned i=0;i<8;++i) bits=(bits<<8)|p[i];
  double value; memcpy(&value, &bits, 8); return value;
}
// ST80 manual 06EN003490 Rev E, Table 22. Codes 78/79 are duplicated in the
// volumetric and mass-flow sections; they are shown as both meanings ("NCMH|MT/H"),
// never resolved to one, because nothing on the bus says which flow type is selected.
//
// VERIFIED against Table 22 on 2026-11-04: every code below matches, and only the
// ambiguous 78/79 are absent on purpose.  DO NOT "correct" this table from the ST100
// or MT100 manuals - the ST80 genuinely uses a DIFFERENT code set, and copying theirs
// would mislabel real readings:
//     86-89  ST80 = NMPS/NMPM/NMPH/NMPD, but ST100 = SMPS/SMPM/SMPH/SMPD
//     190    ST80 totalizer = SCF (Standard Cubic Feet), but ST100 = NCF (Normal)
//     tonnes ST80 = 246/77/78/79, but ST100 = 99-102
// Table 22 also prints code 87 as "NMPS", plainly a typo for NMPM in the 86-89 run
// (86 NMPS, 88 NMPH, 89 NMPD); NMPM is used here deliberately.
// Names are the friendly forms (lb/min) rather than the manual's abbreviations (LBPM).
const char *mbFlowUnit(uint16_t code) {
  switch(code) {
    case 90:return "SCFS";case 67:return "SCFM";case 72:return "SCFH";case 91:return "SCFD";
    case 94:return "NCMS";case 95:return "NCMD";case 190:return "SCMS";case 189:return "SCMM";
    // Table 22 lists 78 and 79 TWICE, under volumetric and mass flow, and no Modbus
    // register reports which flow type is selected (Tables 20/24 have no such entry),
    // so the meaning cannot be resolved from the bus.  Show BOTH rather than pick one:
    // mislabelling tonnes/hour as normal cubic metres/hour would be wrong by orders of
    // magnitude and in the wrong dimension.  The reading itself is still exact.
    case 78:return "NCMH|MT/H";case 79:return "NCMM|MT/D";
    case 188:return "SCMH";case 187:return "SCMD";case 68:return "NLPS";case 96:return "NLPM";
    case 97:return "NLPH";case 98:return "NLPD";case 180:return "SLPS";case 179:return "SLPM";
    case 178:return "SLPH";case 177:return "SLPD";case 80:return "lb/s";case 65:return "lb/min";
    case 76:return "lb/h";case 92:return "lb/day";case 73:return "kg/s";case 74:return "kg/min";
    case 75:return "kg/h";case 93:return "kg/day";case 246:return "tonne/s";case 77:return "tonne/min";
    case 70:return "SFPS";case 83:return "SFPM";case 84:return "SFPH";case 85:return "SFPD";
    case 86:return "NMPS";case 87:return "NMPM";case 88:return "NMPH";case 89:return "NMPD";
    default:return nullptr;
  }
}
const char *mbTotalUnit(uint16_t code) {
  switch(code) {case 43:return "SCM";case 190:return "SCF";case 194:return "NCM";
    case 180:return "lb";case 173:return "kg";case 199:return "tonnes";case 41:return "SL";case 168:return "NL";default:return nullptr;}
}
bool mbFresh(MbField f) { const auto &x=mbSamples[f];return x.have && x.ok && millis()-x.at<10000; }
void mbUnit(MbField f,char *out,size_t n) {
  if(!mbFresh(MB_UNITS)) {snprintf(out,n,"units ?");return;}
  uint16_t code=mbSamples[MB_UNITS].words[f==MB_FLOW?0:f==MB_TEMP?1:2];
  const char *name=f==MB_FLOW?mbFlowUnit(code):f==MB_TEMP?(code==66?"deg C":code==71?"deg F":nullptr):mbTotalUnit(code);
  if(name) snprintf(out,n,"%s",name);else snprintf(out,n,"unit #%u",code);
}

bool mbPending = false, mbOverflow = false;
uint32_t mbLastUs = 0, mbLostStart = 0;
uint8_t mbSavedBaud = 3, mbSavedFmt = rs485::F_8N1;
// RX timestamps mark character completion: 1.5 idle characters plus one received character.
constexpr uint32_t MB_FRAME_US = 4011, MB_CHAR_GAP_US = 2865;
char mbStatus[44] = "Hold to read flow registers";

// Everything read so far describes the PREVIOUS target.  After the unit id or the line
// settings change, keeping any of it would attribute one meter's readings, units, fallback
// map and error counts to another - so drop the lot rather than let a stale value survive
// behind a new address.
void mbForgetTarget() {
  for (auto &sample : mbSamples) sample = MbSample();
  mbAlternateMap = mbUnitRetry = mbStatusTwo = false;
  mbUnitRawCount = 0; for (auto &w : mbUnitRaw) w = 0;
  mbHaveFlow = mbHealthy = false; mbFlow = 0; mbWords[0] = mbWords[1] = 0;
  mbCycleErrors = 0; mbField = MB_FLOW;
  mbValid = mbErrors = mbTimeouts = mbCrcBad = mbTx = 0;
  mbResponseMs = 0; mbGoodMs = 0;
  snprintf(mbStatus, sizeof mbStatus, "Target changed - nothing read yet");
}
uint16_t modbusCrc(const uint8_t *data, unsigned len) {
  uint16_t crc = 0xFFFF;
  for (unsigned i = 0; i < len; ++i) {
    crc ^= data[i];
    for (unsigned b = 0; b < 8; ++b) crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : crc >> 1;
  }
  return crc;
}
void mbAdvance() {
  mbPending = false;
  if (mbCycle && mbField + 1 < MB_FIELDS) {
    mbField = (MbField)(mbField + 1); mbNextMs = millis() + 100;
  } else { mbCycle = false; mbNextMs = millis() + 1000; }
}
void mbFailure(const char *message) {
  auto &x=mbSamples[mbField]; x.ok=false; snprintf(x.error,sizeof x.error,"%s",message);
  if(mbField==MB_FLOW) mbHealthy=false;
  ++mbErrors; ++mbCycleErrors;
  snprintf(mbStatus,sizeof mbStatus,"%s: %s",mbNames[mbField],message);
  mbAdvance();
}
void mbFinish() {
  if (mbOverflow || rs485::stats().lost != mbLostStart || mbLen < 5) { mbFailure("RX length / UART error"); return; }
  uint16_t crc = modbusCrc(mbRx, mbLen - 2);
  if (mbRx[mbLen-2]!=(uint8_t)crc || mbRx[mbLen-1]!=(uint8_t)(crc>>8)) {
    ++mbCrcBad; mbFailure("CRC error"); return;
  }
  if(mbRx[0]!=mbSlave) {mbFailure("Wrong slave");return;}
  if(mbLen==5 && mbRx[1]==0x83) {
    // Both metadata address families appear in the ST80 manual. Retry only
    // the documented alternative; never scan or write service registers.
    if(mbRx[2]==2 && mbField==MB_UNITS && !mbUnitRetry) {
      mbAlternateMap=!mbAlternateMap;mbUnitRetry=true;mbPending=false;mbNextMs=millis()+100;return;
    }
    if(mbRx[2]==2 && mbField==MB_STATUS && !mbStatusTwo) {
      mbStatusTwo=true;mbPending=false;mbNextMs=millis()+100;return;
    }
    char error[32];snprintf(error,sizeof error,"Modbus exception %02X",mbRx[2]);mbFailure(error);return;
  }
  const uint8_t count=mbCount();
  if(mbRx[1]!=3 || mbRx[2]!=2*count || mbLen!=5+2*count) {mbFailure("Unexpected reply");return;}
  // Record the units reply before it is judged: the paths below return early on an
  // unrecognised code, which would otherwise leave the raw words unreadable on screen.
  if(mbField==MB_UNITS) {
    mbUnitRawCount=count<3?count:3;
    for(unsigned i=0;i<mbUnitRawCount;++i)mbUnitRaw[i]=((uint16_t)mbRx[3+2*i]<<8)|mbRx[4+2*i];
  }
  double value=0;
  if(mbField==MB_FLOW || mbField==MB_TEMP) value=mbFloat(mbRx+3);
  if(mbField==MB_TOTAL) value=mbDouble(mbRx+3);
  if(!isfinite(value)) {mbFailure("Invalid value (NaN/Inf)");return;}
  if(mbField==MB_UNITS && !mbUnitRetry && (((uint16_t)mbRx[5]<<8)|mbRx[6])!=66 && (((uint16_t)mbRx[5]<<8)|mbRx[6])!=71) {
    mbAlternateMap=!mbAlternateMap;mbUnitRetry=true;mbPending=false;mbNextMs=millis()+100;return;
  }
  if(mbField==MB_UNITS && (((uint16_t)mbRx[5]<<8)|mbRx[6])!=66 && (((uint16_t)mbRx[5]<<8)|mbRx[6])!=71) {
    mbFailure("Unrecognized unit map");return;
  }
  auto &x=mbSamples[mbField];x.have=x.ok=true;x.at=millis();x.value=value;x.count=count;x.error[0]=0;
  for(unsigned i=0;i<count;++i)x.words[i]=((uint16_t)mbRx[3+2*i]<<8)|mbRx[4+2*i];
  if(mbField==MB_FLOW) {
    mbFlow=value;mbWords[0]=x.words[0];mbWords[1]=x.words[1];mbHaveFlow=mbHealthy=true;mbGoodMs=x.at;
  }
  mbResponseMs=(uint32_t)(mbLastUs-mbRequestMs)/1000;++mbValid;
  snprintf(mbStatus,sizeof mbStatus,"%s received",mbNames[mbField]);
  mbAdvance();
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


void mbRead() {
  mbNextMs = millis() + 1000;
  const uint16_t address=mbAddress();
  uint8_t request[8] = {mbSlave,3,(uint8_t)(address>>8),(uint8_t)address,0,mbCount(),0,0};
  uint16_t crc = modbusCrc(request, 6);
  request[6] = (uint8_t)crc; request[7] = (uint8_t)(crc >> 8);
  // Empty queued receive data from any previous test.
  rs485::Byte discard;
  while (rs485::read(discard)) {}
  if (!rs485::send(request, sizeof request, false)) {
    mbFailure("Not sent: bus busy");
  } else {
    // Continuous DRE servicing prevents illegal intra-frame RTU gaps.
    // Bounded driver watchdog prevents an infinite loop on UART failure.
    while (rs485::txState() == rs485::TX_BUSY) rs485::poll();
    if (rs485::txState() == rs485::TX_TIMEOUT) {
      mbLive = mbCycle = false; mbFailure("TX timeout; reopen menu");
    } else {
      ++mbTx; mbLen = 0; mbOverflow = false; mbPending = true;
      mbLostStart = rs485::stats().lost;
      mbRequestMs = micros(); testStart = millis(); snprintf(mbStatus,sizeof mbStatus,"Reading %s...",mbNames[mbField]);
    }
  }
  dirty = true;
}

void mbBeginCycle() {
  mbField=MB_FLOW;mbCycle=true;mbCycleErrors=0;mbUnitRetry=false;mbRead();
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
    const bool fresh=mbFresh(MB_FLOW);
    bool complete=true;for(unsigned i=0;i<MB_FIELDS;++i) complete &= mbFresh((MbField)i);
    ui::header("ST80 readings", "", 0, NAVY);
    const char *state=mbLive?(fresh?(complete?"LIVE":"PARTIAL"):mbPending?"WAITING":"NO FLOW"):mbCycle?"READING":"PAUSED";
    uint16_t stateColor=mbLive&&complete?ui::OK:mbLive?ui::WARN:ui::DIM;
    ui::tft.fillRoundRect(215,3,100,20,4,stateColor);
    ui::put(ui::FNT_TEXTB,216,2,98,22,state,ui::BG,ui::AL_CENTER);
    char unit[24],value[40];
    if(mbView==0) {
      mbUnit(MB_FLOW,unit,sizeof unit);snprintf(b,sizeof b,"Flow  %s",unit);
      ui::put(ui::FNT_TEXTB,10,29,300,23,b,GOLD);
      ui::tft.fillRoundRect(6,54,308,52,5,ui::PANEL);
      if(mbHaveFlow)snprintf(value,sizeof value,"%.6g",(double)mbFlow);else strcpy(value,"--");
      ui::put(ui::FNT_BIG,12,57,296,46,value,fresh?ui::FG:ui::DIM,ui::AL_CENTER);
      for(unsigned i=0;i<2;++i) {
        MbField f=i==0?MB_TEMP:MB_TOTAL;const auto &x=mbSamples[f];mbUnit(f,unit,sizeof unit);
        if(x.have)snprintf(b,sizeof b,"%s  %.8g %s%s",i==0?"Temp":"Total",x.value,unit,mbFresh(f)?"":" (old)");
        else snprintf(b,sizeof b,"%s  --",i==0?"Temp":"Total");
        ui::put(ui::FNT_TEXTB,10,110+i*29,300,27,b,mbFresh(f)?ui::FG:ui::DIM);
      }
      // Nothing coming back AND a non-default connection is the bewildering case: the meter
      // looks dead when in fact we are calling the wrong number.  Say so here, not just on
      // the setup page, because this is the screen being watched.
      const bool mbDefaultConn = mbSlave==MB_DEF_SLAVE && mbBaudIdx==MB_DEF_BAUD && mbFmt==MB_DEF_FMT;
      if(mbHaveFlow)snprintf(b,sizeof b,"Flow age %lus / reply %lums",(unsigned long)((millis()-mbGoodMs)/1000),(unsigned long)mbResponseMs);
      else strcpy(b,"No valid flow reading yet");
      ui::put(ui::FNT_TEXT,8,171,304,25,mbHaveFlow||mbDefaultConn?b:"No reply - check setup page",fresh?ui::OK:ui::WARN,ui::AL_CENTER);
    } else if(mbView<=3) {
      MbField f=(MbField)(mbView-1);const auto &x=mbSamples[f];mbUnit(f,unit,sizeof unit);
      snprintf(b,sizeof b,"%s / %s",mbNames[f],unit);frame(b);
      if(x.have)snprintf(value,sizeof value,f==MB_TOTAL?"%.12g":"%.7g",x.value);else strcpy(value,"--");
      ui::put(f==MB_TOTAL?ui::FNT_BIG:ui::FNT_HUGE,8,65,304,58,value,mbFresh(f)?ui::FG:ui::DIM,ui::AL_CENTER);
      if(x.have)snprintf(b,sizeof b,"%s / %lus ago",mbFresh(f)?"Received":"Last good",(unsigned long)((millis()-x.at)/1000));
      else strcpy(b,"No valid reading yet");
      ui::put(ui::FNT_TEXT,8,128,304,25,b,mbFresh(f)?ui::OK:ui::WARN,ui::AL_CENTER);
      if(f==MB_TOTAL) {
        const auto &e=mbSamples[MB_ENABLED];
        snprintf(b,sizeof b,"Counter: %s",!mbFresh(MB_ENABLED)?"unknown":e.words[0]==1?"enabled":e.words[0]==0?"stopped":"unknown code");
      } else if(x.have) snprintf(b,sizeof b,"Words: %04X %04X",x.words[0],x.words[1]);
      else strcpy(b,"Words: -- --");
      ui::put(ui::FNT_TEXT,8,154,304,24,b,ui::DIM,ui::AL_CENTER);
      note(x.ok?"Read only":x.error,x.ok?ui::DIM:ui::WARN);
    } else if(mbView==4) {
      frame("Meter status / raw words");
      const auto &x=mbSamples[MB_STATUS];
      for(unsigned i=0;i<3;++i) {
        char label[20];snprintf(label,sizeof label,"Status %u",i+1);
        // Distinguish "this map has no such register" from "we have no value yet": on the
        // Table 20 map only two status codes exist, so a dash there would read as missing data.
        if(x.have&&i<x.count)snprintf(b,sizeof b,"0x%04X%s",x.words[i],mbFresh(MB_STATUS)?"":" old");
        else if(i>=mbCountFor(MB_STATUS))strcpy(b,"not in map");
        else strcpy(b,"--");
        row(i,label,b,mbFresh(MB_STATUS)?ui::FG:ui::DIM);
      }
      const auto &e=mbSamples[MB_ENABLED];
      row(3,"Totalizer",!mbFresh(MB_ENABLED)?"Unknown":e.words[0]==1?"Enabled":e.words[0]==0?"Stopped":"Unknown code");
      note(mbFresh(MB_STATUS)?"Raw flags; not a health verdict":x.error,ui::DIM);
    } else if(mbView==5) {
      frame("Read-only diagnostics");
      snprintf(b,sizeof b,"%lu / %lu",(unsigned long)mbTx,(unsigned long)mbValid);row(0,"Sent / valid",b);
      snprintf(b,sizeof b,"%lu / %lu / %lu",(unsigned long)mbErrors,(unsigned long)mbTimeouts,(unsigned long)mbCrcBad);
      row(1,"Err / t-out / CRC",b);
      snprintf(b,sizeof b,"%u / %u",mbAlternateMap?4019:4119,mbAlternateMap?4024:4124);row(2,"Unit / status addr",b);
      // Raw units reply, so an unrecognised code can be read off the screen and looked up
      // in Table 22 instead of only ever showing "units ?".  Order: flow, temperature, total.
      if(mbUnitRawCount>=3) snprintf(b,sizeof b,"%u %u %u",mbUnitRaw[0],mbUnitRaw[1],mbUnitRaw[2]);
      else strcpy(b,"--");
      row(3,"Unit codes F/T/Tot",b,!mbUnitRawCount?ui::DIM:mbFresh(MB_UNITS)?ui::FG:ui::WARN);
      note(mbStatus,ui::FG);
    } else {
      // Connection setup.  Shows what we will TALK TO, and lets it be changed: a meter
      // already installed on a bus has an address assigned by whoever commissioned it.
      frame(mbEdit?"Connection setup / editing":"Connection setup");
      // A value away from the factory default is shown in WARN, so a setting that stops the
      // meter answering is visible as the cause rather than looking like a dead meter.
      const bool defSlave=mbSlave==MB_DEF_SLAVE,defBaud=mbBaudIdx==MB_DEF_BAUD,defFmt=mbFmt==MB_DEF_FMT;
      snprintf(b,sizeof b,"%u",mbSlave);
      row(0,mbEdit==1?"> Address":"Address",b,mbEdit==1?ui::ACCENT:defSlave?ui::FG:ui::WARN);
      snprintf(b,sizeof b,"%lu",(unsigned long)rs485::BAUDS[mbBaudIdx]);
      row(1,mbEdit==2?"> Baud":"Baud",b,mbEdit==2?ui::ACCENT:defBaud?ui::FG:ui::WARN);
      row(2,mbEdit==3?"> Format":"Format",rs485::formatName((rs485::Format)mbFmt),mbEdit==3?ui::ACCENT:defFmt?ui::FG:ui::WARN);
      row(3,"Wiring","J12/J13 pins 1-2",ui::DIM);
      note(mbEdit?"Changing the target clears readings"
          :defSlave&&defBaud&&defFmt?"Default 1 / 9600 / 8E1"
                                    :"Changed - red twice resets",
          defSlave&&defBaud&&defFmt?ui::DIM:ui::WARN);
    }
    ui::status(mbEdit?"Turn: change  Push: next  Red: done"
              :mbView==MB_VIEW_SETUP?"Push: edit  Turn: view  Red: back"   // Push does NOT read here
              :mbLive||mbCycle?"Push: pause  Turn: view  Red: back":"Push: read all  Hold: live  Red: back");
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
  rs485::end(); mbPending = false; mbLive = mbCycle = false;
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
      ++mbTimeouts; mbFailure("Timeout");
      dirty = true;
    }
  }
  if (page == PAGE_ST80 && !mbPending && (int32_t)(now - mbNextMs) >= 0) {
    if(mbCycle) mbRead(); else if(mbLive) mbBeginCycle();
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
    // Finishing an edit must not also throw away the page: red leaves the editor first.
    if (page == PAGE_ST80 && mbEdit) { mbEdit = 0; dirty = true; return; }
    rs485::end(); testing = false; mbPending = false; mbLive = mbCycle = false;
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
      if (page == PAGE_ST80) { mbSavedBaud = baudIdx; mbSavedFmt = fmt;
        // Always re-enter on the factory settings.  A wrong baud or unit id cannot be
        // diagnosed from the symptom - the meter simply says nothing - so leaving a bad
        // setting to persist would strand the technician with no way back except guessing.
        // Backing out of the page and returning is the recovery, and it always works.
        mbSlave = MB_DEF_SLAVE; mbBaudIdx = MB_DEF_BAUD; mbFmt = MB_DEF_FMT;
        baudIdx = mbBaudIdx; fmt = mbFmt; mbPending = false; mbEdit = 0;
        mbLive = mbCycle = mbHaveFlow = mbHealthy = false; mbView = 0;
        mbAlternateMap=mbUnitRetry=mbStatusTwo=false;mbCycleErrors=0;
        for(auto &sample:mbSamples) sample=MbSample();
        mbTx = mbValid = mbCrcBad = mbErrors = mbTimeouts = 0;
        strcpy(mbStatus, "Push: read all. Hold: start live"); }
      startRx(); clearAll();
    }
    dirty = true; return;
  }
  if (page == PAGE_ST80) {
    if (mbEdit) {
      // Editing the connection.  EV_LONG is deliberately ignored here: starting live
      // polling in the middle of changing the address would put requests on the bus for
      // a target the technician has not finished choosing.
      if (e.type == board::EV_TURN) {
        const int d = e.clicks > 0 ? 1 : -1;
        if (mbEdit == 1) {
          const int span = MB_SLAVE_MAX - MB_SLAVE_MIN + 1, v = (int)mbSlave - MB_SLAVE_MIN + d;
          mbSlave = (uint8_t)(MB_SLAVE_MIN + (v % span + span) % span);   // wraps inside 1..247
        } else if (mbEdit == 2) {
          mbBaudIdx = (uint8_t)(((int)mbBaudIdx + d + (int)rs485::N_BAUDS) % (int)rs485::N_BAUDS);
          baudIdx = mbBaudIdx; startRx();
        } else {
          mbFmt = (uint8_t)(((int)mbFmt + d + rs485::N_FORMATS) % rs485::N_FORMATS);
          fmt = mbFmt; startRx();
        }
        mbForgetTarget();
        board::beep(2400, 3);
      } else if (e.type == board::EV_PRESS) {
        mbEdit = mbEdit < MB_EDIT_FIELDS ? (uint8_t)(mbEdit + 1) : 0;     // last field closes the editor
      }
      dirty = true; return;
    }
    if (e.type == board::EV_TURN) mbView = (mbView + (e.clicks > 0 ? 1 : 6)) % 7;
    else if (e.type == board::EV_LONG) {
      mbLive = !mbLive;
      if (!mbLive) mbCycle=false;
      else if (!mbPending) mbBeginCycle();
    } else if (e.type == board::EV_PRESS) {
      if (mbView == MB_VIEW_SETUP) { mbEdit = 1; mbLive = mbCycle = false; }  // open the editor, bus quiet
      else if (mbLive || mbCycle) mbLive = mbCycle = false;
      else if (!mbPending) mbBeginCycle();
    }
    dirty = true; return;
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
