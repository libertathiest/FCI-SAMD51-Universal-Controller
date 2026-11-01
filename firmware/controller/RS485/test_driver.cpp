#include "host/Arduino.h"
#include "../src/rs485_rx.h"
#include <cassert>
#include <cstdio>
uint32_t clockUs=0; int pins[6]={}; Sercom mockSercom; Core sercom5;
void (*sercom5_hook)()=nullptr; Pin g_APinDescription[6]={};
int main() {
  uint8_t data[]={0x55,0xaa};
  rs485::begin(9600,rs485::F_8N1);
  assert(pins[4]==LOW && pins[5]==LOW);
  assert(!rs485::send(data,2,false)); // listen interval enforced
  clockUs=50000;
  assert(!rs485::send(nullptr,2,false));
  assert(!rs485::send(data,33,false));
  assert(rs485::send(data,2,false));
  assert(pins[4]==HIGH && pins[5]==HIGH);
  assert(!rs485::send(data,2,false));
  clockUs+=20; rs485::poll();
  assert(pins[4]==HIGH); // DRE alone must not release the driver
  mockSercom.USART.INTFLAG.bit.TXC=true; rs485::poll();
  assert(rs485::txState()==rs485::TX_DONE && pins[4]==LOW && pins[5]==LOW);
  clockUs+=50000; assert(rs485::send(data,2,true)); assert(pins[5]==LOW);
  clockUs+=200000; rs485::poll();
  assert(rs485::txState()==rs485::TX_TIMEOUT && pins[4]==LOW && pins[5]==LOW);
  assert(!rs485::send(data,2,false)); // reset/reopen required after timeout
  rs485::begin(1200,rs485::F_8E1); clockUs+=50000;
  assert(rs485::send(data,2,false)); rs485::end();
  assert(pins[4]==LOW && pins[5]==LOW && sercom5_hook==nullptr);
  assert(rs485::txState()==rs485::TX_IDLE);
  puts("Driver: quiet gate, bounds, TXC, self-echo, timeout, exit passed.");
}
