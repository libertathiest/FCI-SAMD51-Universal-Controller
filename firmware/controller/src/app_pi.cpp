// SPDX-License-Identifier: MPL-2.0
#include "app.h"
#include "ui.h"
#include "st51_session.h"
#include "pi_digits.h"
namespace {
static_assert(PiDigits::bytes<=sizeof(st51::DumpEntry)*st51::DUMP_MAX,"scratch");
PiDigits pi;
enum Phase {Ready,Running,Paused,Done} phase;
uint32_t elapsed,last,drawn;
int page;
int decimals(){return pi.count?pi.count-1:0;}
int endPage(){return decimals()?(decimals()-1)/100:0;}
void draw(){
 char b[52];
 auto &g=ui::tft;
 g.fillRect(0,26,320,180,ui::BG);
 snprintf(b,sizeof b,"%d / 600",decimals());
 ui::header("Pi Finder",b,0x07FF,0x112A);
 snprintf(b,sizeof b,"%lu.%03lu s   %lu digits/s",(unsigned long)(elapsed/1000),(unsigned long)(elapsed%1000),elapsed?(unsigned long)decimals()*1000/elapsed:0UL);
 ui::label(8,33,b,2,ui::FG);
 int start=page*100;
 snprintf(b,sizeof b,"PI   3.    DECIMALS %03d - %03d",start+1,start+100);
 ui::label(9,59,b,1,0x07FF);
 for(int row=0;row<5;row++){
  for(int col=0;col<4;col++){
   int i=start+row*20+col*5,n=decimals()-i;
   if(n<=0)continue;
   n=n>5?5:n;
   memcpy(b,pi.digits()+1+i,n);b[n]=0;
   ui::label(13+col*76,76+row*22,b,2,col%2?0x07FF:ui::FG);
  }
 }
 g.fillRect(10,190,300,5,0x2126);
 if(decimals()>1)g.fillRect(10,190,decimals()/2,5,0xFFD0);
 ui::status(phase==Ready?"Push to compute 600 decimals":phase==Running?"Push to pause   Panel exits":phase==Paused?"Turn to browse   Push to resume":"Turn to browse   Push to rerun");
}
void enter(){phase=Ready;page=elapsed=pi.count=0;ui::clear();draw();}
void leave(){if(pi.buf)memset(pi.buf,0,PiDigits::bytes);pi.buf=nullptr;}
void run(){
 if(phase!=Running)return;
 uint32_t now=millis();elapsed+=now-last;last=now;
 uint32_t start=micros();
 do{pi.step();}while(pi.count<=PiDigits::goal&&micros()-start<1800);
 page=endPage();
 if(pi.count>PiDigits::goal){elapsed+=millis()-last;phase=Done;board::beep(1800,90);}
 if(phase==Done||elapsed-drawn>=65){drawn=elapsed;draw();}
}
void input(board::Event e){
 if(e.type==board::EV_PRESS){
  if(phase==Running){elapsed+=millis()-last;phase=Paused;}
  else{
   if(phase!=Paused){
    pi.reset(reinterpret_cast<unsigned char*>(st51::sharedDumpBuffer()));
    elapsed=drawn=0;
   }
   page=endPage();phase=Running;
  }
  draw();last=millis();
 }else if(e.type==board::EV_TURN&&phase!=Running){
  page+=e.clicks;if(page<0)page=0;if(page>endPage())page=endPage();draw();
 }
}
}
const App appPi={"Pi Finder",enter,leave,run,input,nullptr};
