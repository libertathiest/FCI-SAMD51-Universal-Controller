// SPDX-License-Identifier: MPL-2.0
#pragma once
#include <stdint.h>
#include <string.h>
// Rabinowitz-Wagon decimal spigot. Keep the pending carry and runs of 9
// private until the next quotient settles them. Store via bytes for alignment.
struct PiDigits {
 enum {goal=600, terms=2100, bytes=terms*2+goal+1};
 unsigned char *buf;
 int pending,nines,count;
 void reset(unsigned char *p){
  buf=p;pending=-1;nines=count=0;
  for(int i=0;i<terms;i++)store(i,2);
 }
 void store(int i,uint16_t v){memcpy(buf+2*i,&v,2);}
 void emit(int v){if(count<=goal)buf[terms*2+count++]='0'+v;}
 void step(){
  uint32_t q=0;
  for(unsigned i=terms;i;i--){
   uint16_t v;memcpy(&v,buf+2*(i-1),2);
   uint32_t x=10u*v+q*i;
   q=x/(2*i-1);store(i-1,x%(2*i-1));
  }
  store(0,q%10);q/=10;
  if(q==9){++nines;return;}
  if(pending>=0)emit(pending+(q==10));
  while(nines){emit(q==10?0:9);--nines;}
  pending=q%10;
 }
 const char *digits()const{return (const char*)buf+terms*2;}
};
