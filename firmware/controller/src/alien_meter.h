// SPDX-License-Identifier: MPL-2.0
#pragma once
#include <stdint.h>
struct AlienMeter {
 uint32_t start,cycles,frames,render,dma,wait,overlap;
 struct Sample {uint32_t fps10,render10,cycles,dmaPct,waitPct,overlapPct;};
 void reset(uint32_t us,uint32_t clock){
  start=us;cycles=clock;frames=render=dma=wait=overlap=0;
 }
 static uint32_t pct(uint32_t n,uint32_t d){
  return !d?0:n>=d?100:uint32_t((uint64_t(n)*100+d/2)/d);
 }
 bool finish(uint32_t us,uint32_t clock,uint32_t hz,Sample &s){
  ++frames;
  uint32_t elapsed=us-start,span=clock-cycles;
  if(elapsed<500000)return false;
  s.fps10=(10000000ul*frames+elapsed/2)/elapsed;
  s.cycles=span/frames;
  s.render10=(render/frames+hz/20000)/(hz/10000);
  s.dmaPct=pct(dma,elapsed);s.waitPct=pct(wait,span);
  s.overlapPct=pct(overlap,dma);
  reset(us,clock);return true;
 }
};
