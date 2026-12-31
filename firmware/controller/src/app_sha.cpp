// SPDX-License-Identifier: MPL-2.0
#include "app.h"
#include "ui.h"
#include "sha_block.h"
#include "sha_meter.h"
namespace {
const uint32_t expected[]={0xba7816bf,0x8f01cfea,0x414140de,0x5dae2223,
                           0xb00361a3,0x96177a9c,0xb410ff61,0xf20015ad};
alignas(128) volatile uint32_t digest[8];
alignas(64) IcmDescriptor desc;
alignas(4) uint8_t block[64];
uint32_t result[8];
struct Stats {uint32_t count,us;
 uint32_t rate()const{return us?uint64_t(count)*1000000/us:0;}
} stats[2];
bool running,swapped;
const char *error;
uint32_t lastDraw;
bool hardware(){
 ICM->CTRL.reg=ICM_CTRL_SWRST;
 __DSB();
 ICM->CFG.reg=0;
 ICM->DSCR.reg=uintptr_t(&desc);
 ICM->HASH.reg=uintptr_t(digest);
 __DSB();
 ICM->CTRL.reg=ICM_CTRL_ENABLE;
 for(unsigned i=0;i<8000;i++){
  uint32_t flags=ICM->ISR.reg;
  if(flags&(ICM_ISR_URAD|ICM_ISR_RBE_Msk)){error="ICM bus error";return false;}
  if(flags&ICM_ISR_RHC(1)){__DMB();return true;}
 }
 error="ICM timeout";return false;
}
bool matches(){
 for(int i=0;i<8;i++){
  uint32_t x=digest[i];
  if((swapped?__builtin_bswap32(x):x)!=expected[i])return false;
 }
 return true;
}
ShaMeter meter;
enum Mode {ICM_RUN,CPU_RUN,COMPARE};
int mode;
bool choosing;
void options(){
 ui::clear();ui::header("SHA-256","MODE",0x07FF,0x112A);
 const char *names[]={"Continuous ICM","Continuous CPU","Compare 2 s each"};
 for(int i=0;i<3;i++){
  int y=43+i*46;
  ui::label(14,y,i==mode?">":" ",2,0x07FF);
  ui::label(38,y,names[i],2,i==mode?0x07FF:ui::FG);
 }
 ui::label(14,184,"abc   /   SHA-256   /   one padded block",1,ui::DIM);
 ui::status("Turn to choose   Push to start");
}
void continuousDraw(){
 char buf[52],digits[21];
 uint16_t color=mode==ICM_RUN?0x07FF:0xFFE0;
 ui::header(mode==ICM_RUN?"SHA-256 ICM":"SHA-256 CPU",error?"FAIL":running?"LIVE":"PAUSED",error?ui::BAD:color,0x112A);
 auto &g=ui::tft;g.fillRect(0,26,320,180,ui::BG);
 ui::label(10,32,error?error:"abc   /   verified   /   1 s samples",1,error?ui::BAD:ui::OK);
 snprintf(buf,sizeof buf,"%lu H/s",(unsigned long)meter.live);
 ui::label(10,48,meter.window?buf:"Sampling...",3,color);
 snprintf(buf,sizeof buf,"AVG %lu   PEAK %lu",(unsigned long)meter.average(),(unsigned long)meter.peak);
 ui::label(10,82,buf,2,ui::FG);
 g.fillRect(10,107,300,4,0x112A);
 if(meter.peak)g.fillRect(10,107,uint64_t(300)*meter.live/meter.peak,4,color);
 ui::label(10,120,"TOTAL HASHES",1,color);
 ui::label(10,133,ShaMeter::decimal(digits,meter.total),2,ui::FG);
 uint64_t seconds=meter.elapsed/1000;
 unsigned t=seconds%86400;
 snprintf(buf,sizeof buf,"%s d  %02u:%02u:%02u",ShaMeter::decimal(digits,seconds/86400),t/3600,t/60%60,t%60);
 ui::label(10,168,buf,2,color);
 ui::status(error?"Push to retry   Turn for modes":running?"Push to pause   Panel exits":"Push to resume   Turn for modes");
}
void continuousRun(){
 bool hw=mode==ICM_RUN;
 for(int n=0;n<32;n++){
  asm volatile("" ::: "memory");
  if(hw){if(!hardware())break;}
  else shaBench::software(block,result);
  asm volatile("" ::: "memory");
 }
 if(!error&&(hw?!matches():memcmp(result,expected,32)!=0))error=hw?"ICM digest mismatch":"CPU digest mismatch";
 uint32_t now=millis();meter.tick(now,error?0:32);
 if(error){running=false;board::beep(350,90);}
 if(error||now-lastDraw>=250){continuousDraw();lastDraw=now;}
}

void draw(){
 char s[48];
 ui::header("SHA-256",error?"FAIL":running?"LIVE":"DONE",error?ui::BAD:ui::STATUS_COL,0x112A);
 ui::tft.fillRect(0,26,320,180,ui::BG);
 ui::label(9,32,error?error:"abc   /   1 padded block   /   both verified",1,error?ui::BAD:ui::OK);
 for(int i=0;i<2;i++){
  int y=49+i*58;auto &v=stats[i];uint16_t color=i?0x07FF:0xFFE0;
  snprintf(s,sizeof s,"%s   %lu H/s",i?"ICM":"CPU",(unsigned long)v.rate());
  ui::label(9,y,s,2,color);
  snprintf(s,sizeof s,"%lu hashes     %lu.%03lu s",(unsigned long)v.count,(unsigned long)v.us/1000000,(unsigned long)(v.us/1000)%1000);
  ui::label(9,y+20,s,1,ui::FG);
  ui::tft.fillRect(9,y+34,300,5,0x2126);
  uint32_t peak=max(stats[0].rate(),stats[1].rate());
  if(peak&&v.rate())ui::tft.fillRect(9,y+34,300ul*v.rate()/peak,5,color);
 }
 if(!error&&stats[0].rate()&&stats[1].rate()){
  unsigned r=uint64_t(stats[1].rate())*100/stats[0].rate();
  snprintf(s,sizeof s,"ICM / CPU   %u.%02ux",r/100,r%100);
  ui::label(9,174,s,2,ui::FG);
 }
 ui::status(running?"2 s each   Panel to exit":"Push to repeat   Turn for modes");
}
void startTest(){
 stats[0]=stats[1]={};error=nullptr;swapped=false;
 memset(block,0,64);memcpy(block,"abc",3);block[3]=0x80;block[63]=24;
 desc.RADDR.reg=uintptr_t(block);
 desc.RCFG.reg=ICM_RCFG_ALGO(1)|ICM_RCFG_EOM;
 desc.RCTRL.reg=0; // one block, encoded as block count minus one
 desc.RNEXT.reg=0;
 shaBench::software(block,result);
 if(memcmp(result,expected,32))error="CPU digest mismatch";
 else if(mode!=CPU_RUN&&hardware()&&!matches()){
  swapped=true;
  if(!matches())error="ICM digest mismatch";
 }
 choosing=false;running=!error;meter={};
 if(mode==COMPARE)draw();else continuousDraw();
 meter.last=lastDraw=millis();
}
void enter(){
 MCLK->AHBMASK.reg|=MCLK_AHBMASK_ICM;
 MCLK->APBCMASK.reg|=MCLK_APBCMASK_ICM;
 __DSB();running=false;choosing=true;mode=ICM_RUN;options();
}
void leave(){running=false;ICM->CTRL.reg=ICM_CTRL_SWRST;__DSB();}
void run(){
 if(!running)return;
 if(mode!=COMPARE){continuousRun();return;}
 // Alternate short batches so USB and controls continue to run.
 for(unsigned i=0;i<2&&!error;i++){
  Stats &v=stats[i];if(v.us>=2000000)continue;
  uint32_t start=micros();
  for(int n=0;n<32;n++){
   asm volatile("" ::: "memory");
   if(i){if(!hardware())break;}
   else shaBench::software(block,result);
   asm volatile("" ::: "memory");
   v.count++;
  }
  v.us+=micros()-start;
  if(!error&&(i?!matches():memcmp(result,expected,32)!=0))error=i?"ICM digest mismatch":"CPU digest mismatch";
 }
 if(error||(stats[0].us>=2000000&&stats[1].us>=2000000)){
  running=false;board::beep(error?350:1750,90);
 }
 if(!running||millis()-lastDraw>=200){draw();lastDraw=millis();}
}
void input(board::Event e){
 if(e.type==board::EV_TURN&&!running){
  if(choosing)mode=(mode+3+e.clicks%3)%3;
  choosing=true;options();return;
 }
 if(e.type!=board::EV_PRESS)return;
 if(choosing||error||(mode==COMPARE&&!running)){startTest();return;}
 if(mode==COMPARE)return;
 if(running)meter.tick(millis(),0);
 running=!running;continuousDraw();meter.last=lastDraw=millis();
}
}
const App appSha={"SHA-256 Bench",enter,leave,run,input,nullptr};
