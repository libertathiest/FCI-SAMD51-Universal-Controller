// PC preview of the RS-485 tester screens: the real ui.cpp + fb.h + app_rs485.cpp with a fake bus that "receives" PROFIBUS-like frames.
#include "app.h"
#include "ui.h"
#include "rs485_rx.h"
#include <deque>
#include <vector>
#include <cassert>
#include <string>
#include <stdio.h>
#include <string.h>

uint32_t g_ms = 0, g_us = 0;
uint32_t millis() { return g_ms; }
uint32_t micros() { return g_us; }

namespace rs485 {                                   // stand-in receiver
static std::deque<Byte> q; static Stats st; static uint32_t baud = 9600;
const char *formatName(Format f) { static const char *const N[] = { "8N1", "8E1", "8O1" }; return N[f]; }
void begin(uint32_t b, Format) { baud = b; q.clear(); }
void end() {}
void poll() {}
static bool txFault=false;
TxState txState() { return txFault?TX_TIMEOUT:TX_DONE; }
static unsigned sends=0; static bool busy=false; static uint8_t expectSlave=1;
static std::vector<uint8_t> sent;
bool send(const uint8_t *p,uint8_t n,bool echo) {
 assert(n==8 && p[0]==expectSlave && p[1]==3 && p[4]==0 && !echo);
 unsigned a=((unsigned)p[2]<<8)|p[3];
 assert((a==4100&&p[5]==2)||(a==4102&&p[5]==2)||(a==4104&&p[5]==4)||
        ((a==4119||a==4019)&&p[5]==3)||(a==4124&&(p[5]==2||p[5]==3))||
        // Table 20 defines only two status codes (4025/4026); 4027 is undocumented, so a
        // read at wire 4024 must never ask for three words.  This is the guard that fails
        // if the count is left at 3 on the alternate map.
        (a==4024&&p[5]==2)||
        (a==4117&&p[5]==1));
 if(busy)return false;
 sent.assign(p,p+n);++sends;return true;
}
bool read(Byte &b) { if (q.empty()) return false; b = q.front(); q.pop_front(); return true; }
Stats stats() { return st; }
void clearStats() { st = Stats(); }
static void feed(std::initializer_list<uint8_t> bytes, uint8_t errAt = 255) {      // one frame, then an idle gap
  uint32_t i = 0;
  for (uint8_t v : bytes) { Byte b = { v, (uint8_t)(i == errAt ? 1 : 0), g_us }; q.push_back(b); st.bytes++; if (i == errAt) st.parity++; g_us += 11000000u / baud; i++; }          // one character time (11 bits) between bytes
  g_us += 40000000u / baud;                               // then an idle gap of about 40 bit times
}
}

static const App &app = appRs485;
static void step(uint32_t ms) { for (uint32_t i = 0; i < ms; i++) { g_ms++; g_us += 1000; app.loop(); if (i % 5 == 0) ui::flush(); } }
static void turn(int c) { board::Event e = { board::EV_TURN, (int16_t)c, (int16_t)c, 3 }; app.input(e); step(30); }
static void press() { board::Event e = { board::EV_PRESS, 0, 0, 0 }; app.input(e); step(30); }

static void snap(const char *name) {
  FILE *f = fopen(name, "wb"); if (!f) return;
  const int W = 320, H = 240; uint8_t hdr[54] = { 'B', 'M' };
  uint32_t size = 54 + W * H * 3; memcpy(hdr + 2, &size, 4); hdr[10] = 54; hdr[14] = 40; int32_t w = W, h = H; memcpy(hdr + 18, &w, 4); memcpy(hdr + 22, &h, 4); hdr[26] = 1; hdr[28] = 24;
  fwrite(hdr, 1, 54, f);
  const uint16_t *px = ui::tft.pixels();
  for (int y = H - 1; y >= 0; y--) for (int x = 0; x < W; x++) {
    uint16_t c = __builtin_bswap16(px[y * W + x]);
    uint8_t r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31, o[3] = { (uint8_t)(b << 3 | b >> 2), (uint8_t)(g << 2 | g >> 4), (uint8_t)(r << 3 | r >> 2) };
    fwrite(o, 1, 3, f);
  }
  fclose(f);
}


#include "app_rs485.cpp"

static void response(std::vector<uint8_t> payload,bool bad=false,uint8_t addr=1,uint8_t fn=3) {
 std::vector<uint8_t> r={addr,fn};
 if(fn==3)r.push_back(payload.size());
 r.insert(r.end(),payload.begin(),payload.end());
 uint16_t c=modbusCrc(r.data(),r.size());r.push_back(c);r.push_back((c>>8)^(bad?1:0));
 for(unsigned i=0;i<r.size();++i){g_us+=1146;rs485::q.push_back({r[i],0,g_us});}
 g_us+=5000;step(15);
}
static void replyField() {
 switch(mbField) {
  case MB_FLOW:response({0x42,0xf7,0,0});break;
  case MB_TEMP:response({0x41,0xcc,0,0});break;
  case MB_TOTAL:response({0x40,0xfe,0x24,0x08,0,0,0,0});break;
  case MB_UNITS:response({0,67,0,66,0,190});break;
  case MB_STATUS:response(mbCount()==3?std::vector<uint8_t>{0,0,0,8,0,0}:std::vector<uint8_t>{0,0,0,8});break;
  case MB_ENABLED:response({0,1});break;
  default:assert(false);
 }
}
static void cycle() {
 unsigned guard=0;
 while(mbCycle||mbPending) {assert(++guard<100);if(mbPending)replyField();else step(100);}
}
int main(int argc,char**argv) {
 std::string dir=argv[1];auto S=[&](const char*n){step(110);snap((dir+"/"+n+".bmp").c_str());};
 ui::begin();app.enter();press();assert(!mbCycle && rs485::sends==0);S("ready");
 press();assert(mbCycle&&mbPending);cycle();assert(mbValid==6&&mbErrors==0);
 assert(mbFlow==123.5f&&mbSamples[MB_TEMP].value==25.5&&mbSamples[MB_TOTAL].value==123456.5);
 assert(mbSamples[MB_STATUS].words[1]==8&&mbSamples[MB_ENABLED].words[0]==1);
 char unit[24];mbUnit(MB_FLOW,unit,sizeof unit);assert(!strcmp(unit,"SCFM"));
 mbUnit(MB_TEMP,unit,sizeof unit);assert(!strcmp(unit,"deg C"));mbUnit(MB_TOTAL,unit,sizeof unit);assert(!strcmp(unit,"SCF"));
 unsigned before=rs485::sends;step(1500);assert(rs485::sends==before);
 board::Event hold={board::EV_LONG,0,0,0};app.input(hold);cycle();assert(mbLive);S("overview");
 press();assert(!mbLive&&!mbCycle);
 for(unsigned i=1;i<7;++i){turn(1);const char*n[]={"overview","flow","temperature","total","status","diagnostics","setup"};S(n[i]);}
 turn(1);
 // Fault on an auxiliary field must not invalidate a good flow value.
 press();replyField();step(100);assert(mbField==MB_TEMP&&mbPending);
 response({2},false,1,0x83);assert(!mbSamples[MB_TEMP].ok&&mbHealthy);cycle();S("partial");
 // CRC, address, malformed length and non-finite values keep the last good flow.
 for(unsigned test=0;test<4;++test){press();assert(mbField==MB_FLOW);
  if(test==0)response({0,0,0,0},true);
  if(test==1)response({0,0,0,0},false,2);
  if(test==2)response({0,0});
  if(test==3)response({0x7f,0xc0,0,0});
  assert(!mbHealthy&&mbFlow==123.5f);press();assert(!mbCycle);}
 assert(mbCrcBad==1);
 // Totalizer non-finite values are rejected independently.
 press();replyField();step(100);replyField();step(100);assert(mbField==MB_TOTAL);
 response({0x7f,0xf0,0,0,0,0,0,0});assert(!mbSamples[MB_TOTAL].ok&&mbSamples[MB_TOTAL].value==123456.5);cycle();
 // Documented alternate units/status family. The Table 20 map defines only TWO status
 // codes (4025/4026), so falling back must change the word COUNT as well as the address:
 // a real ST80 answers a 3-word read at 4024 without any exception, so relying on the
 // exception would publish undocumented register 4027 as a third meter status word.
 board::Event panelBack={board::EV_PANEL,0,0,0};
 press();replyField();step(100);replyField();step(100);replyField();step(100);
 assert(mbField==MB_UNITS&&mbAddress()==4119);response({2},false,1,0x83);step(100);
 assert(mbAddress()==4019&&mbPending);replyField();step(100);
 assert(mbField==MB_STATUS&&mbAddress()==4024);
 assert(!mbStatusTwo&&mbCount()==2);          // two because of the MAP, not an exception
 replyField();step(100);replyField();assert(!mbCycle);
 assert(mbSamples[MB_STATUS].count==2&&mbCountFor(MB_STATUS)==2);
 {const uint8_t keep=mbView;mbView=4;S("status_two_word");mbView=keep;}
 // The 3-word Table 24 map must still fall back to 2 if a meter rejects three.
 app.input(panelBack);press();                           // re-entering clears the map flags
 assert(!mbAlternateMap&&!mbStatusTwo);
 press();replyField();step(100);replyField();step(100);replyField();step(100);replyField();step(100);
 assert(mbField==MB_STATUS&&mbAddress()==4124&&mbCount()==3);
 response({2},false,1,0x83);step(100);assert(mbStatusTwo&&mbCount()==2);
 replyField();step(100);replyField();assert(!mbCycle);
 // Neither documented map may be trusted without a recognized temperature code.
 press();replyField();step(100);replyField();step(100);replyField();step(100);
 response({0,67,0,0,0,190});step(100);response({0,67,0,0,0,190});
 assert(!mbSamples[MB_UNITS].ok);mbUnit(MB_FLOW,unit,sizeof unit);assert(!strcmp(unit,"units ?"));
 // A rejected units reply must still leave its raw codes readable, or an unknown unit map
 // can only ever be seen as "units ?" with no way to look the code up in Table 22.
 assert(mbUnitRawCount==3&&mbUnitRaw[0]==67&&mbUnitRaw[1]==0&&mbUnitRaw[2]==190);
 assert(!mbFresh(MB_UNITS));                       // diagnostic only: still not trusted
 {const uint8_t keep=mbView;mbView=5;S("units_raw");mbView=keep;}
 cycle();
 press();cycle();
 // Codes Table 22 lists twice show BOTH meanings; nothing on the bus says which flow
 // type is selected, so neither may be picked. Truly unknown codes stay numeric.
 mbSamples[MB_UNITS].words[0]=78;mbUnit(MB_FLOW,unit,sizeof unit);assert(!strcmp(unit,"NCMH|MT/H"));
 mbSamples[MB_UNITS].words[0]=79;mbUnit(MB_FLOW,unit,sizeof unit);assert(!strcmp(unit,"NCMM|MT/D"));
 {const uint8_t keep=mbView;mbView=0;S("units_ambiguous");mbView=keep;}   // check it fits the screen
 mbSamples[MB_UNITS].words[0]=999;mbUnit(MB_FLOW,unit,sizeof unit);assert(!strcmp(unit,"unit #999"));
 mbSamples[MB_UNITS].words[0]=70;mbUnit(MB_FLOW,unit,sizeof unit);assert(!strcmp(unit,"SFPS"));
 // Timeout advances to the next field, while pause and exit stop further traffic.
 press();step(1050);assert(mbTimeouts==1&&!mbHealthy);press();assert(!mbCycle);before=rs485::sends;step(1200);assert(rs485::sends==before);
 app.input(hold);replyField();press();assert(!mbLive&&!mbCycle);before=rs485::sends;step(1500);assert(rs485::sends==before);
 app.input(hold);board::Event back={board::EV_PANEL,0,0,0};app.input(back);assert(app.atTop()&&!mbLive&&!mbPending&&!mbCycle);
 before=rs485::sends;step(1500);assert(rs485::sends==before);
 press();rs485::busy=true;press();assert(!mbPending&&mbErrors==1);rs485::busy=false;cycle();
 press();rs485::txFault=true;step(100); // current flow pending; complete it then next send faults
 if(mbPending)replyField();step(100);assert(!mbLive&&!mbCycle&&!mbPending);rs485::txFault=false;
 step(11000);assert(!mbFresh(MB_FLOW));S("stale");

 // A commissioned meter keeps the unit id and line settings it was installed with, so the
 // technician must be able to point the tool at it instead of renumbering someone's meter.
 app.input(panelBack);press();                                  // back to a fresh ST80 page
 assert(mbSlave==1&&mbBaudIdx==3&&mbFmt==(uint8_t)rs485::F_8E1&&!mbEdit);
 for(unsigned i=0;i<6;++i)turn(1);
 assert(mbView==MB_VIEW_SETUP);S("setup");
 press();assert(mbEdit==1&&!mbLive&&!mbCycle);S("setup_editing");
 // Polling must not start while the target is half-chosen: EV_LONG is ignored in the editor.
 {board::Event hold2={board::EV_LONG,0,0,0};unsigned was=rs485::sends;
  app.input(hold2);step(1200);assert(!mbLive&&!mbCycle&&rs485::sends==was&&mbEdit==1);}
 turn(1);assert(mbSlave==2);
 turn(-1);turn(-1);assert(mbSlave==(uint8_t)247);                // wraps inside 1..247, never 0
 turn(1);assert(mbSlave==1);turn(1);assert(mbSlave==2);
 press();assert(mbEdit==2);turn(1);assert(mbBaudIdx==4&&baudIdx==4);
 press();assert(mbEdit==3);turn(1);assert(mbFmt==(uint8_t)rs485::F_8O1&&fmt==(uint8_t)rs485::F_8O1);
 press();assert(!mbEdit);                                       // the last field closes the editor
 // Changing the target must not leave another meter's readings on screen.
 assert(!mbHaveFlow&&!mbSamples[MB_FLOW].have&&!mbAlternateMap&&!mbStatusTwo&&!mbUnitRawCount);
 assert(mbValid==0&&mbErrors==0&&mbCrcBad==0&&mbTimeouts==0);
 // Requests now carry the chosen id, and the old address must no longer be believed.
 // Push on the setup view opens the editor, so step off it before starting a read.
 rs485::expectSlave=2;
 turn(1);assert(mbView==0);
 press();assert(mbPending&&mbField==MB_FLOW);
 response({0x42,0xf7,0,0},false,1);                             // the PREVIOUS meter answers
 assert(!mbHealthy&&!mbHaveFlow&&mbErrors>0);
 press();assert(!mbCycle);press();assert(mbPending);
 response({0x42,0xf7,0,0},false,2);                             // the chosen meter answers
 assert(mbHaveFlow&&mbFlow==123.5f);
 while(mbCycle||mbPending){if(mbPending)replyField();else step(100);}
 // Red finishes an edit without also throwing the page away.
 for(unsigned i=0;i<6;++i)turn(1);
 assert(mbView==MB_VIEW_SETUP);press();assert(mbEdit==1);
 app.input(panelBack);assert(!mbEdit&&!app.atTop()&&mbView==MB_VIEW_SETUP);
 app.input(panelBack);assert(app.atTop());
 rs485::expectSlave=1;
 // Backing out of the page and returning must restore the factory settings. A wrong baud or
 // unit id shows ONLY as silence, which is indistinguishable from a dead meter, so there has
 // to be a way back that needs no diagnosis.
 press();                                                    // into the ST80 page again
 for(unsigned i=0;i<6;++i)turn(1);
 assert(mbView==MB_VIEW_SETUP);
 press();turn(1);                                            // address off its default
 press();turn(1);                                            // baud off its default
 press();turn(1);                                            // format off its default
 assert(mbSlave!=MB_DEF_SLAVE&&mbBaudIdx!=MB_DEF_BAUD&&mbFmt!=MB_DEF_FMT);
 {const uint8_t keep=mbEdit;mbEdit=0;S("setup_changed");mbEdit=keep;}   // shown as changed
 app.input(panelBack);assert(!mbEdit);                       // red leaves the editor
 app.input(panelBack);assert(app.atTop());                   // red again leaves the page
 press();                                                    // re-enter
 assert(mbSlave==MB_DEF_SLAVE&&mbBaudIdx==MB_DEF_BAUD&&mbFmt==MB_DEF_FMT&&!mbEdit);
 assert(baudIdx==MB_DEF_BAUD&&fmt==MB_DEF_FMT);              // and the UART followed it
 app.leave();
 puts("PASS: read-only whitelist, 6-field cycle, float32/64, units, metadata fallback, partial failures, CRC, wrong ID, NaN/Inf, timeout, pause, exit, busy, TX timeout, and selectable unit id / baud / format");
}
