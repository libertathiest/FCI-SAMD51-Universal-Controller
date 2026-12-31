// SPDX-License-Identifier: MPL-2.0
#pragma once
#include "mandel.h"
#include <string.h>
namespace mandel {
inline void renderStrip(uint16_t *dst,int top,int tile,int limit,float pitch){
 for(int j=0;j<6;j+=tile){
  float y=cy+(96-top-j-0.5f*tile)*pitch;
  uint16_t *line=dst+320*j;
  for(int x=0;x<320;x+=tile){
   int w=320-x<tile?320-x:tile;
   float re=cx+(x+0.5f*w-160)*pitch;
   uint16_t v=__builtin_bswap16(color(escape(re,y,limit)));
   line[x]=v;
   if(w>=2)line[x+1]=v;
   if(w==3)line[x+2]=v;
  }
  for(int n=1;n<tile;n++)memcpy(line+320*n,line,640);
 }
}
}
