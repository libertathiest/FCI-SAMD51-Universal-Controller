// SPDX-License-Identifier: MPL-2.0
#pragma once
#include "sha_block.h"
namespace flowchain {
constexpr unsigned capacity=80;
struct Ledger {
 uint32_t height,stamp[capacity],tip[8];
};
// Canonical 48-byte header. Store only variable fields and final commitment.
// All blocks pay the local RevA account, genesis pays zero.
inline void put(uint8_t *p,uint32_t x){for(int i=3;i>=0;i--){p[i]=uint8_t(x);x>>=8;}}
inline void link(uint32_t *hash,unsigned height,uint32_t stamp){
 uint8_t b[64]={};
 memcpy(b,"FLW1",4);put(b+4,height);put(b+8,stamp);put(b+12,height?1:0);
 for(int i=0;i<8;i++)put(b+16+4*i,hash[i]);
 b[48]=128;b[62]=1;b[63]=128;
 shaBench::software(b,hash);
}
inline void replay(const Ledger &l,unsigned n,uint32_t *h){
 memset(h,0,32);link(h,0,0);
 for(unsigned i=0;i<n;i++)link(h,i+1,l.stamp[i]);
}
inline bool valid(const Ledger &l){
 if(l.height>capacity)return false;
 uint32_t h[8]={};
 if(l.height)replay(l,l.height,h);
 return memcmp(h,l.tip,32)==0;
}
inline bool append(Ledger &l,uint32_t stamp){
 if(l.height>=capacity||!valid(l))return false;
 if(!l.height)replay(l,0,l.tip);
 l.stamp[l.height++]=stamp;link(l.tip,l.height,stamp);
 return true;
}
}
