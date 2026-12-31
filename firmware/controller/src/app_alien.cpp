// SPDX-License-Identifier: MPL-2.0
#include "app.h"
#include "ui.h"
#include "alien.h"
#include "alien_meter.h"
namespace {
int mode,row;
bool paused;
float phase;
uint32_t last;
AlienMeter meter;
AlienMeter::Sample sample;
void resetMeter(){
 meter.reset(micros(),DWT->CYCCNT);
}
void caption(){
 char b[72];
 ui::tft.fillRect(0,192,320,28,0);
 snprintf(b,sizeof b,"r=.67+.33cos(%d theta+phase)  Turn shape  Push %s",3+2*mode,paused?"run":"pause");
 ui::label(4,193,b,1,0x07ff);
 if(!sample.cycles){
  ui::label(4,202,paused?"PAUSED":"Measuring first frames...",1,ui::FG);
  return;
 }
 snprintf(b,sizeof b,"%s%u.%u FPS  Render %u.%u ms  %lu cyc/frame",paused?"HOLD ":"",
    unsigned(sample.fps10/10),unsigned(sample.fps10%10),unsigned(sample.render10/10),
    unsigned(sample.render10%10),(unsigned long)sample.cycles);
 ui::label(4,202,b,1,0xFFE0);
 if(ui::tft.dmaOn())
  snprintf(b,sizeof b,"DMA busy %u%%   DMA wait %u%%   Errors %u",unsigned(sample.dmaPct),unsigned(sample.waitPct),unsigned(ui::tft.dmaFailures()));
 else snprintf(b,sizeof b,"DMA OFF   SPI fallback   Errors %u",unsigned(ui::tft.dmaFailures()));
 ui::label(4,211,b,1,ui::tft.dmaOn()?ui::FG:ui::WARN);
}
void drain(){
 uint32_t t=DWT->CYCCNT;
 uint32_t busy=ui::tft.drainStrip();
 uint32_t elapsed=DWT->CYCCNT-t;
 if(busy){meter.dma+=busy;meter.wait+=elapsed;}
}
void enter(){
 ui::clear();paused=false;mode=row=0;phase=0;sample={};caption();ui::flushAll();last=millis();resetMeter();
}
void leave(){ui::tft.drainStrip();ui::tft.restoreScene();}
void run(){
 auto &g=ui::tft;
 if(!g.ok())return;
 if(row==192){
  if(paused)return;
  row=0;
 }
 // Half image in borrowed rows 12..107. Rows 0..11 are the DMA pair.
 auto half=g.strip(2);
 if(!row){
  uint32_t now=millis();
  if(!paused)phase+=float(now-last)*.00155f;
  last=now;if(phase>=2*alien::tau)phase-=2*alien::tau;
  uint32_t t=DWT->CYCCNT;
  alien::Art art={half,0,0};art.draw(phase,mode);
  meter.render+=DWT->CYCCNT-t;
 }
 for(int n=0;n<8;n++,row+=6){
  uint32_t t=DWT->CYCCNT;
  auto p=g.strip(n&1);
  for(int y=0;y<6;y++)for(int x=0;x<160;x++){
   uint16_t v=__builtin_bswap16(half[(row+y)*160+x]);
   p[320*y+159-x]=p[320*y+160+x]=v;
  }
  meter.render+=DWT->CYCCNT-t;
  drain();g.launchStrip(n&1,row);
 }
 drain();
 if(row==192&&!paused&&meter.finish(micros(),DWT->CYCCNT,F_CPU,sample))caption();
}
void input(board::Event e){
 if(e.type==board::EV_TURN){mode=(mode+3+e.clicks%3)%3;row=0;}
 else if(e.type==board::EV_PRESS){paused=!paused;last=millis();}
 else if(e.type==board::EV_LONG){enter();return;}
 else return;
 if(!paused){row=0;sample={};resetMeter();}
 caption();
}
}
const App appAlien={"Alien Math",enter,leave,run,input,nullptr};
