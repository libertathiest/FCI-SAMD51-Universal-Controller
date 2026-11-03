#include "gen_volume.h"
#include <cassert>
int main() {
 assert(genvolume::clamp(-32768)==0);
 assert(genvolume::clamp(32767)==25);
 assert(genvolume::percent(0)==0 && genvolume::percent(25)==100);
 assert(genvolume::START_LEVEL==3 && genvolume::percent(3)==12);
 for(int i=0;i<128;++i) {
   assert(genvolume::clamp(i)<=25);
   assert(genvolume::percent(i)<=100);
   if(i) assert(genvolume::percent(i)>=genvolume::percent(i-1));
 }
}
