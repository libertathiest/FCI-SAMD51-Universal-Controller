// SPDX-License-Identifier: MPL-2.0
#include "app.h"
#include <SPI.h>
#include "ui.h"
#include "alien.h"
#include "alien_meter.h"
namespace {
SercomClockSource previousClock;
enum Rate { MHz60, MHz50, MHz24 };
Rate rateMode;
static_assert(F_CPU==120000000UL,"RevA clock");
bool mainLocked(){
 return GCLK->GENCTRL[0].bit.GENEN &&
   GCLK->GENCTRL[0].bit.SRC==GCLK_GENCTRL_SRC_DPLL0_Val &&
   OSCCTRL->Dpll[0].DPLLSTATUS.bit.LOCK &&
   OSCCTRL->Dpll[0].DPLLRATIO.bit.LDR==119 &&
   OSCCTRL->Dpll[0].DPLLRATIO.bit.LDRFRAC==0;
}
uint32_t sck;
uint16_t failCount;
// Follows the D51 startup clock tree. Report unknown if it differs.
uint32_t readSck(){
 auto ch=GCLK->PCHCTRL[SERCOM0_GCLK_ID_CORE].reg;
 if(!(ch&GCLK_PCHCTRL_CHEN)||!SERCOM0->SPI.CTRLA.bit.ENABLE)return 0;
 auto gen=(ch&GCLK_PCHCTRL_GEN_Msk)>>GCLK_PCHCTRL_GEN_Pos;
 if(gen>2)return 0;
 auto cfg=GCLK->GENCTRL[gen].reg;
 if(!(cfg&GCLK_GENCTRL_GENEN)||(cfg&GCLK_GENCTRL_DIVSEL))return 0;
 uint32_t div=(cfg&GCLK_GENCTRL_DIV_Msk)>>GCLK_GENCTRL_DIV_Pos;
 uint32_t hz=0;
 if(gen==0&&mainLocked())hz=F_CPU;
 if(gen==1&&(cfg&GCLK_GENCTRL_SRC_Msk)==GCLK_GENCTRL_SRC_DFLL)hz=48000000;
 if(gen==2&&(cfg&GCLK_GENCTRL_SRC_Msk)==GCLK_GENCTRL_SRC_DPLL1 &&
    OSCCTRL->Dpll[1].DPLLSTATUS.bit.LOCK &&
    OSCCTRL->Dpll[1].DPLLRATIO.bit.LDR==99 &&
    OSCCTRL->Dpll[1].DPLLRATIO.bit.LDRFRAC==0)hz=100000000;
 return hz/(div?div:1)/(2u*(SERCOM0->SPI.BAUD.reg+1u));
}
void changeClock(SercomClockSource source){
 ui::tft.drainStrip();
 sercom0.disableSPI();
 SPI.setClockSource(source);
 sercom0.enableSPI();
}
void trial(Rate request){
 if(request==MHz60&&!mainLocked())request=MHz24;
 if(request==MHz50&&(!OSCCTRL->Dpll[1].DPLLSTATUS.bit.LOCK||!GCLK->GENCTRL[2].bit.GENEN))request=MHz24;
 rateMode=request;
 changeClock(request==MHz60?SERCOM_CLOCK_SOURCE_FCPU:
             request==MHz50?SERCOM_CLOCK_SOURCE_100M:SERCOM_CLOCK_SOURCE_48M);
 uint32_t target=request==MHz60?60000000u:request==MHz50?50000000u:24000000u;
 SPI.beginTransaction(SPISettings(target,MSBFIRST,SPI_MODE0));
 sck=readSck();SPI.endTransaction();
 if(request!=MHz24&&sck!=target){trial(MHz24);return;}
 failCount=ui::tft.dmaFailures();
}
int mode,row;
bool paused;
float phase;
uint32_t last;
AlienMeter meter;
AlienMeter::Sample sample;
void resetMeter(){
 meter.reset(micros(),DWT->CYCCNT);
}
void drawCaption(){
 char b[72];
 ui::tft.fillRect(0,192,320,28,0);
 snprintf(b,sizeof b,"r=.67+.33cos(%d theta+phase)  Turn shape  Push %s",3+2*mode,paused?"run":"pause");
 ui::label(4,193,b,1,0x07ff);
 char rate[20]="SPI ? MHz";
 if(sck)snprintf(rate,sizeof rate,"SPI %u.%uMHz",unsigned(sck/1000000),unsigned((sck/100000)%10));
 if(!sample.cycles){
  ui::label(4,202,paused?"PAUSED":"Measuring first frames...",1,ui::FG);
  ui::label(4,211,rate,1,ui::FG);
  return;
 }
 snprintf(b,sizeof b,"%s%u.%u FPS  Render %u.%u ms  %lu cyc/frame",paused?"HOLD ":"",
    unsigned(sample.fps10/10),unsigned(sample.fps10%10),unsigned(sample.render10/10),
    unsigned(sample.render10%10),(unsigned long)sample.cycles);
 ui::label(4,202,b,1,0xFFE0);
 if(ui::tft.dmaOn())
  snprintf(b,sizeof b,"%s DMA %u%% Wait %u%% Next/DMA %u%% E%u",rate,unsigned(sample.dmaPct),unsigned(sample.waitPct),unsigned(sample.overlapPct),unsigned(ui::tft.dmaFailures()));
 else snprintf(b,sizeof b,"%s DMA OFF   Errors %u",rate,unsigned(ui::tft.dmaFailures()));
 ui::label(4,211,b,1,ui::tft.dmaOn()?ui::FG:ui::WARN);
}
// Each 160x192 half occupies 16 six-row slots. Slots 32 and 33 are
// temporary strip buffers behind the caption, never behind the RTC.
static_assert(Fb::stripH==6 && Fb::FW==320 && Fb::FH>=220,"geometry");
int front,task;
bool primed;
float nextPhase;
void caption(){
 drawCaption();
 ui::tft.refreshCaption();
 ui::flushAll(); // LCD retains the caption while slots 32/33 are reused
}
void enter(){
 previousClock=sercom0.getClockSource();trial(MHz60);
 ui::clear();paused=false;primed=false;mode=row=front=0;phase=0;
 sample={};caption();last=millis();resetMeter();
}
void leave(){
 auto &g=ui::tft;
 g.drainStrip();changeClock(previousClock);g.restoreScene();g.refreshCaption();
}
void render(uint16_t *dst,float t,int from,int to){
 alien::Art a={dst,0,0};
 for(int k=from;k<to;k++)a.paint(t,mode,k);
}
void finishTransfer(uint16_t *dst){
 auto &g=ui::tft;
 uint32_t offset=0,duration=0;
 if(!paused&&task<alien::Art::tasks&&g.stripActive()){
  uint32_t begin=micros();offset=begin-g.stripStart();
  uint32_t c=DWT->CYCCNT;
  alien::Art back={dst,0,0};
  while(task<alien::Art::tasks&&g.stripActive())back.paint(nextPhase,mode,task++);
  meter.render+=DWT->CYCCNT-c;
  duration=micros()-begin;
 }
 uint32_t t=DWT->CYCCNT;
 uint32_t busy=g.drainStrip();
 uint32_t elapsed=DWT->CYCCNT-t;
 if(busy){
  meter.dma+=busy;meter.wait+=elapsed;
  // Clamp to the ISR timestamp when a paint task runs past DMA completion.
  if(busy>offset)meter.overlap+=duration<busy-offset?duration:busy-offset;
 }
}
void run(){
 auto &g=ui::tft;
 if(!g.ok())return;
 if(row==192){
  if(paused)return;
  front^=1;phase=nextPhase;row=0;
 }
 auto src=g.strip(16*front);
 auto dst=g.strip(16*(front^1));
 if(!row){
  if(!primed){
   render(src,phase,0,alien::Art::tasks);
   primed=true;resetMeter();
  }
  uint32_t now=millis(),dt=now-last;last=now;
  nextPhase=phase+(dt?dt:16)*.00155f;
  if(nextPhase>=2*alien::tau)nextPhase-=2*alien::tau;
  task=0;
 }
 // Keep one strip ready ahead of the LCD. The DMA completion interrupt
 // clears stripActive; submit the next job in foreground, outside the ISR.
 for(int n=0;n<8;n++,row+=6){
  uint32_t t=DWT->CYCCNT;
  int slot=32+(n&1);
  auto p=g.strip(slot);
  for(int y=0;y<6;y++)for(int x=0;x<160;x++){
   uint16_t v=__builtin_bswap16(src[(row+y)*160+x]);
   p[320*y+159-x]=p[320*y+160+x]=v;
  }
  meter.render+=DWT->CYCCNT-t;
  if(n)finishTransfer(dst);
  g.launchStrip(slot,row);
  if(!row)sck=readSck();
 }
 finishTransfer(dst);
 if(rateMode!=MHz24&&g.dmaFailures()!=failCount){trial(MHz24);sample={};row=0;primed=false;caption();return;}
 if(row==192&&!paused){
  // Also handles SPI fallback and frames with too little DMA time.
  if(task<alien::Art::tasks){
   uint32_t t=DWT->CYCCNT;
   render(dst,nextPhase,task,alien::Art::tasks);
   meter.render+=DWT->CYCCNT-t;
  }
  if(meter.finish(micros(),DWT->CYCCNT,F_CPU,sample))caption();
 }
}
void input(board::Event e){
 if(e.type==board::EV_TURN)mode=(mode+3+e.clicks%3)%3;
 else if(e.type==board::EV_PRESS)paused=!paused;
 else if(e.type==board::EV_LONG){trial(rateMode==MHz60?MHz50:rateMode==MHz50?MHz24:MHz60);sample={};}
 else return;
 // Discard speculative work on any mode change, preserving the displayed phase.
 row=0;primed=false;last=millis();
 if(!paused)sample={};
 caption();
}
}
const App appAlien={"Alien Math",enter,leave,run,input,nullptr};
