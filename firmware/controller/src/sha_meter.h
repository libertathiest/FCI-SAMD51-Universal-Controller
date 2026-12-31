// SPDX-License-Identifier: MPL-2.0
#pragma once
#include <stdint.h>
struct ShaMeter {
 uint64_t total,elapsed,base,window;
 uint32_t last,live,peak;
 void tick(uint32_t now,unsigned hashes){
  elapsed+=uint32_t(now-last);last=now;total+=hashes;
  if(elapsed-window>=1000){
   live=uint32_t((total-base)*1000/(elapsed-window));
   if(live>peak)peak=live;
   window=elapsed;base=total;
  }
 }
 uint32_t average() const {return elapsed?uint32_t(double(total)*1000.0/double(elapsed)):0;}
 // nano printf does not always support long long.
 static const char *decimal(char *s,uint64_t x){
  char *p=s+20;*p=0;do{*--p='0'+x%10;x/=10;}while(x);return p;
 }
};
