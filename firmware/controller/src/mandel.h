// SPDX-License-Identifier: MPL-2.0
#pragma once
#include <stdint.h>
namespace mandel {
constexpr float cx=-0.743643887f,cy=0.131825904f;
constexpr int maxStep=144;
inline void advance(int &step,int &speed){
 step+=speed;
 if(step>=maxStep){step=2*maxStep-step;speed=-speed;}
 else if(step<=0){step=-step;speed=-speed;}
}
inline int escape(float x,float y,int limit){
 float a=x-0.25f,q=a*a+y*y;
 if(q*(q+a)<=0.25f*y*y||(x+1)*(x+1)+y*y<=0.0625f)return -1;
 float u=0,v=0;
 for(int i=0;i<limit;i++){
  float uu=u*u,vv=v*v;
  if(uu+vv>4)return i;
  v=(u+u)*v+y;u=uu-vv+x;
 }
 return -1;
}
// RGB565 gradient from midnight through turquoise to gold and magenta.
inline uint16_t color(int n){
 if(n<0)return 0;
 static const uint8_t p[][3]={{1,2,9},{4,9,23},{0,36,31},{4,61,27},{31,62,31},{31,39,4},{27,6,17},{10,2,19},{1,2,9}};
 unsigned k=(n*5)&127,j=k>>4,f=k&15;
 auto channel=[&](int c){return (p[j][c]*(16-f)+p[j+1][c]*f)>>4;};
 return (channel(0)<<11)|(channel(1)<<5)|channel(2);
}
}
