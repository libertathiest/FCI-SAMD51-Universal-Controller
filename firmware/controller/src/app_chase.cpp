// SPDX-License-Identifier: MPL-2.0
#include "app.h"
#include "ui.h"
namespace {
const char map[][22]={
"#####################",
"#o........#........o#",
"#.###.###.#.###.###.#",
"#...#...#...#...#...#",
"###.#.#.#####.#.#.###",
"#.....#.......#.....#",
"#.###.###.#.###.###.#",
"#...#.....#.....#...#",
"###.#.###.#.###.#.###",
"#...#...#...#...#...#",
"#.#####.#####.#####.#",
"#o.................o#",
"#####################"};
const int step[]={-21,1,21,-1};
int player,dir,aim,score,left,boost,tick,bot[2],prev[2];
uint8_t dots[273];
enum Mode {READY,PLAY,PAUSE,LOST,WON} mode;
uint32_t last,held;
bool holding;
bool openCell(int p){return map[p/21][p%21]!='#';}
void paint(){
 auto &g=ui::tft;
 for(int i=0;i<273;i++){
  int x=13+i%21*14,y=32+i/21*13;
  if(!openCell(i)){
   g.fillRoundRect(x-6,y-6,13,12,3,0x116A);
   g.drawFastHLine(x-4,y-5,9,0x24B5);
   continue;
  }
  g.fillRect(x-7,y-6,14,13,0);
  if(dots[i])g.fillCircle(x,y,dots[i]==2?4:1,dots[i]==2?0x07FF:0xFFE7);
  for(int k=0;k<2;k++)if(bot[k]==i){
   g.fillRoundRect(x-5,y-5,11,11,3,boost?0x8410:k?0xF98E:0xFA40);
   g.drawLine(x-3,y-3,x+3,y+3,0);g.drawLine(x-3,y+3,x+3,y-3,0);
  }
  if(i==player){
   int dx[]={0,1,0,-1},dy[]={-1,0,1,0},a=dx[aim],b=dy[aim];
   g.fillTriangle(x+6*a,y+6*b,x-5*a+5*b,y-5*b-5*a,x-5*a-5*b,y-5*b+5*a,boost?0x07FF:0xFFE0);
  }
 }
 char s[40];snprintf(s,sizeof s,"%d pts",score);
 ui::header("Flow Chase",s,0xFFE0,0x116A);
 snprintf(s,sizeof s,"%d left   Shield %d   Push = pause",left,boost);
 ui::status(mode==READY?"Push to start   Turn to steer":mode==LOST?"Caught!  Push to retry":mode==WON?"All clear!  Push to replay":mode==PAUSE?"Paused   Push to resume":s);
}
void enter(){
 ui::clear();player=241;bot[0]=22;bot[1]=40;prev[0]=prev[1]=-1;
 dir=aim=1;score=boost=tick=left=0;mode=READY;holding=false;
 for(int i=0;i<273;i++){
  dots[i]=openCell(i)&&i!=player?1+(map[i/21][i%21]=='o'):0;
  if(dots[i])left++;
 }
 board::led(false,true,false);paint();
}
void leave(){board::led(false,false,false);}
void run(){
 uint32_t now=millis();
 if(board::panelDown()){
  if(!holding){holding=true;held=now;}
  return;
 }
 if(mode!=PLAY||now-last<185)return;
 last=now;tick++;
 if(boost&&!--boost)board::led(false,true,false);
 int old=player;
 if(openCell(player+step[aim]))dir=aim;
 if(openCell(player+step[dir]))player+=step[dir];
 if(dots[player]){
  bool power=dots[player]==2;dots[player]=0;left--;score+=power?50:10;
  if(power){boost=32;board::led(false,true,true);}
  board::beep(power?2250:980,power?100:12);
 }
 for(int k=0;k<2;k++){
  int p=bot[k],best=999,next=p;
  if(tick%(k+2)==0)for(int j=0;j<4;j++){
   int q=p+step[(j+tick+k)%4];if(!openCell(q))continue;
   int d=abs(q%21-player%21)+abs(q/21-player/21);
   int cost=(boost?-d:d)+(q==prev[k]?80:0);
   if(cost<best){best=cost;next=q;}
  }
  if(next!=p)prev[k]=p;
  bot[k]=next;
  if(next==player||(p==player&&next==old)){
   if(boost){score+=100;bot[k]=k?40:22;board::beep(1750,80);}
   else{mode=LOST;board::led(true,false,false);board::beep(260,350);break;}
  }
 }
 if(!left&&mode==PLAY){mode=WON;board::beep(2100,300);board::led(true,true,false);}
 paint();
}
void input(board::Event e){
 if(e.type==board::EV_TURN)aim=(aim+e.clicks+1024)&3;
 else if(e.type==board::EV_PRESS||e.type==board::EV_PANEL){
  holding=false;
  if(mode==LOST||mode==WON)enter();
  mode=mode==PLAY?PAUSE:PLAY;last=millis();
 }else return;
 paint();
}
bool top(){return holding&&millis()-held>=850;}
}
const App appChase={"Flow Chase",enter,leave,run,input,top};
