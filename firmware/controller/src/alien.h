// SPDX-License-Identifier: MPL-2.0
#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>
namespace alien {
constexpr float tau=6.28318530718f;
struct Art{
 uint16_t *p;
 int ox,oy;
 void dot(int x,int y,int c){
  if(x<0)x=-x-1;
  if(x>=160||unsigned(y)>=192)return;
  auto &v=p[y*160+x];
  int r=(v>>11)+(c>>11),g=((v>>5)&63)+((c>>5)&63),b=(v&31)+(c&31);
  v=((r>31?31:r)<<11)|((g>63?63:g)<<5)|(b>31?31:b);
 }
 void line(float fx,float fy,int c,bool first){
  int x=int(fx),y=int(fy)+96;
  if(!first){
   int dx=x-ox,dy=y-oy,n=abs(dx)>abs(dy)?abs(dx):abs(dy);
   for(int k=1;k<=n;k++)dot(ox+dx*k/n,oy+dy*k/n,c);
  }
  ox=x;oy=y;
 }
 // Independent units in the original paint order, bounded between IRQ checks.
 static constexpr int tasks=70;
 void paint(float t,int mode,int task){
  if(task<16){
  for(int y=task*12;y<task*12+12;y++)for(int x=0;x<160;x++)
   p[y*160+x]=2+((160-x)*(96-abs(y-96))>>11);
  return;}
  if(task==16){
  uint32_t seed=1741;
  for(int i=0;i<95;i++){seed=1664525u*seed+1013904223u;dot(seed%160,(seed>>16)%192,i%7?0x1106:0x52ef);}
  return;}
  const int colors[][3]={{0x0147,0x3086,0x238e},{0x4805,0x4181,0x78c6},{0x09a2,0x00ca,0x4b29}};
  int m=mode==0?3:mode==1?5:7;
  float pulse=sinf(t),sway=cosf(t*.5f);
  if(task<49){int k=task-17;
   float u=k/31.f,phase=1.7f*u+.6f*pulse;
   float ca=1,sa=0,cb=cosf(phase),sb=sinf(phase);
   float dc=cosf(tau/224),ds=sinf(tau/224),ec=cosf(m*tau/224),es=sinf(m*tau/224);
   for(int j=0;j<=224;j++){
    float r=(.67f+.33f*cb)*(1-.43f*u);
    float x=28+u*14+108*r*ca;
    float y=-6+82*r*sa+(.21f*sway-.12f)*x+14*u;
    line(x,y,colors[mode][k==0||k==31?2:k<16?0:1],!j);
    float a=ca*dc-sa*ds;sa=sa*dc+ca*ds;ca=a;
    a=cb*ec-sb*es;sb=sb*ec+cb*es;cb=a;
   }
   return;
  }
  if(task<58){int k=task-49;for(int i=0;i<112;i++){
   float v=i/111.f;
   line(6+v*(45+k*7)+v*14*sinf(8*v+t+k*.19f),18+65*v+12*v*sinf(t+5*v+k*.42f),colors[mode][k%3],!i);
  }
  return;}
  if(task<67){
  int first=-44+(task-58)*11;
  for(int y=first;y<=46&&y<first+11;y++){
   float v=(y+44)/90.f;
   int w=int(34*sqrtf(4*v*(1-v))*(1.24f-v));
   for(int x=0;x<=w;x++){
    int z=(w-x)*14/(w+1);
    p[(96+y)*160+x]=(z<<6)+z+5;
    if(x==w)dot(x,y+96,0x76ff);
    int dy=y+4+(x-13)/2;
    if((x-13)*(x-13)+3*dy*dy<67)p[(96+y)*160+x]=abs(x-13)<=1?1:0xffa4;
   }
   if(y>6&&y%5==0)for(int x=0;x<w/2;x++)dot(x,96+y,0x39b4);
  }
  return;}
  int k=task-67;for(int j=0;j<72;j++){
   float v=j/71.f;
   line(10+v*(50+10*k+8*pulse),-34-45*v-13*sinf(4*v+t*.5f)*v+k*4,colors[mode][2],!j);
   if(j==71)for(int a=-2;a<=2;a++)for(int b=-2;b<=2;b++)if(a*a+b*b<6)dot(ox+a,oy+b,0xffbd);
  }
 }
};
}
