// SPDX-License-Identifier: MPL-2.0
#include "app.h"
#include "ui.h"
#include "mandel_strip.h"
#include <math.h>
namespace {
using namespace mandel;
int step,speed,row,tile,limit;
float pitch;
bool paused,done;
uint32_t epoch,frames,busy,cpu,fps10,percent,renderMs;
void stats(){
 char b[54];
 auto &g=ui::tft;
 g.fillRect(0,206,320,13,0);
 if(!g.dmaOn())snprintf(b,sizeof b,"%lu.%lu FPS  CPU %lums  DMA OFF  Err %u",fps10/10,fps10%10,renderMs,unsigned(g.dmaFailures()));
 else snprintf(b,sizeof b,"%lu.%lu FPS   CPU %lums   DMA %lu%%   Err %u",fps10/10,fps10%10,renderMs,percent,unsigned(g.dmaFailures()));
 ui::label(5,209,b,1,g.dmaOn()?0xFFE0:ui::WARN);
}
void caption(){
 char b[28];
 snprintf(b,sizeof b,"%s %d  %lux",paused?"Hold":speed>0?"In":"Out",abs(speed),(unsigned long)roundf(0.0115f/pitch));
 ui::tft.fillRect(198,192,122,14,0);
 ui::label(200,196,b,1,ui::FG);
}
void beginFrame(){
 row=0;done=false;
 pitch=0.0115f*exp2f(-float(step)/12);
 tile=paused?1:step<60?2:3;
 limit=paused?320:64+step/2;
 caption();
}
void resetStats(){
 frames=busy=cpu=fps10=percent=renderMs=0;epoch=micros();stats();
}
void enter(){
 ui::clear();ui::label(5,196,"z(n+1) = z(n)^2 + c   z(0) = 0",1,0x07FF);
 speed=1;step=0;paused=false;beginFrame();
 ui::flushAll();resetStats();
}
void leave(){ui::tft.drainStrip();ui::tft.restoreScene();}
void run(){
 if(done){
  if(paused)return;
  advance(step,speed);beginFrame();
 }
 auto &g=ui::tft;
 if(!g.ok())return;
 uint32_t start=micros();
 int slot=0;
 do{
  uint32_t t=micros();
  renderStrip(g.strip(slot),row,tile,limit,pitch);
  cpu+=micros()-t;
  busy+=g.drainStrip();
  g.launchStrip(slot,row);slot^=1;row+=6;
 }while(row<192&&(slot||micros()-start<4200));
 busy+=g.drainStrip();
 done=row==192;
 if(!done)return;
 frames++;
 uint32_t now=micros(),dt=now-epoch;
 if(dt>=500000||paused){
  fps10=paused||!dt?0:10000000ul*frames/dt;
  renderMs=(cpu/frames+500)/1000;
  percent=dt?uint32_t(uint64_t(busy)*100/dt):0;
  epoch=now;frames=busy=cpu=0;stats();
 }
}
void input(board::Event e){
 if(e.type==board::EV_PRESS){paused=!paused;beginFrame();resetStats();}
 else if(e.type==board::EV_LONG)enter();
 else if(e.type==board::EV_TURN){
  if(paused){step=constrain(step+e.clicks,0,maxStep);beginFrame();resetStats();}
  else{
   int index=(speed<0?speed+4:speed+3);
   index=constrain(index+e.clicks,0,7);
   speed=index<4?index-4:index-3;caption();
  }
 }
}
}
const App appMandel={"Mandelbrot",enter,leave,run,input,nullptr};
