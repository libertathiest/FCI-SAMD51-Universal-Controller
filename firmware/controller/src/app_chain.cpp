// SPDX-License-Identifier: MPL-2.0
#include "app.h"
#include "ui.h"
#include "settings_store.h"
namespace {
using namespace flowchain;
static_assert(sizeof(board::Settings)<=settings_store::MAX_PAYLOAD,"settings too large");
unsigned selected;
bool ok,failed,running;
uint32_t remaining,prior;
constexpr uint32_t interval=60000;
uint32_t stamp(){
 auto t=board::now();
 if(!t.valid||t.year<2000||t.year>2063)return 0;
 return (uint32_t(t.year-2000)<<26)|(uint32_t(t.mon)<<22)|(uint32_t(t.day)<<17)|
        (uint32_t(t.h)<<12)|(uint32_t(t.m)<<6)|t.s;
}
void draw(){
 auto &l=board::settings().chain;
 ui::clear();
 ui::header("Flow Chain",running?"AUTO":"PRIVATE",0xFFE0,0x112A);
 if(!ok){ui::label(10,60,"Chain check failed",2,ui::BAD);ui::status("Locked   Panel exits");return;}
 char b[48];
 ui::label(10,34,"REV A   /   LOCAL TEST COINS",1,ui::STATUS_COL);
 snprintf(b,sizeof b,"%u FLW",unsigned(l.height));
 ui::label(10,48,b,3,0xFFE0);
 ui::label(173,56,failed?"SAVE FAILED":l.height?"FLASH OK":"NEW CHAIN",2,failed?ui::BAD:ui::OK);
 ui::tft.fillRect(10,80,300,4,0x112A);
 if(l.height)ui::tft.fillRect(10,80,300*l.height/capacity,4,0x07FF);
 snprintf(b,sizeof b,"Block %u / %u   %s",selected,unsigned(l.height),selected?"+1 FLW":"Genesis");
 ui::label(10,94,b,2,ui::FG);
 uint32_t t=selected?l.stamp[selected-1]:0;
 if(t)snprintf(b,sizeof b,"%04u-%02u-%02u  %02u:%02u:%02u",2000u+(t>>26),(t>>22)&15,(t>>17)&31,(t>>12)&31,(t>>6)&63,t&63);
 ui::label(10,119,t?b:selected?"RTC unavailable":"FLW1   /   Initial balance 0",1,ui::FG);
 ui::label(10,137,"SHA-256   /   VERIFIED",1,ui::STATUS_COL);
 uint32_t h[8];replay(l,selected,h);
 for(int i=0;i<2;i++){
  for(int j=0;j<4;j++)snprintf(b+j*8,9,"%08lx",(unsigned long)h[i*4+j]);
  ui::label(10,150+i*12,b,1,ui::FG);
 }
 if(l.height>=capacity)snprintf(b,sizeof b,"80 / 80   Supply complete   Turn to browse");
 else snprintf(b,sizeof b,"%u / %u   %s   Next coin in %u s",unsigned(l.height),capacity,running?"RUNNING":"PAUSED",unsigned((remaining+999)/1000));
 ui::label(10,185,b,1,ui::STATUS_COL);
 ui::status(l.height>=capacity?"Chain full   Panel exits":running?"Push to pause   Panel exits":failed?"Save failed   Push to retry":"Push to run   Turn to browse");
}
void enter(){
 auto &l=board::settings().chain;ok=valid(l);failed=running=false;selected=l.height;remaining=interval;draw();
}
void leave(){running=false;}
void run(){
 if(!running)return;
 uint32_t now=millis(),dt=now-prior;prior=now;
 if(dt<remaining){
  unsigned old=(remaining+999)/1000;remaining-=dt;
  if(old!=(remaining+999)/1000)draw();
  return;
 }
 auto &cfg=board::settings();auto &l=cfg.chain;
 if(!append(l,stamp())){running=ok=false;draw();return;}
 failed=!settings_store::save(&cfg,sizeof cfg);
 if(failed){
  l.stamp[--l.height]=0;
  if(l.height)replay(l,l.height,l.tip);else memset(l.tip,0,32);
  running=false;remaining=1000;board::beep(300,160);
 }else{
  remaining=interval;selected=l.height;board::beep(1600,70);
  if(l.height>=capacity)running=false;
 }
 ok=valid(l);if(!ok)running=false;
 draw();
}
void input(board::Event e){
 if(!ok)return;
 auto &l=board::settings().chain;
 if(e.type==board::EV_TURN&&!running){
  int n=int(selected)+e.clicks;selected=n<0?0:unsigned(n)>l.height?l.height:unsigned(n);
 }else if(e.type==board::EV_PRESS&&l.height<capacity){
  if(running){run();running=false;}
  else{selected=l.height;prior=millis();running=true;failed=false;}
 }else return;
 draw();
}
}
const App appChain={"Flow Chain",enter,leave,run,input,nullptr};
