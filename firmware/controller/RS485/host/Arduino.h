#pragma once
#include <stdint.h>
#define LOW 0
#define HIGH 1
#define OUTPUT 1
#define PIN_RS485_DE 4
#define PIN_RS485_RE_N 5
#define PIN_RS485_RX 2
#define PIN_RS485_TX 3
#define SERCOM_USART_STATUS_PERR 1
#define SERCOM_USART_STATUS_FERR 2
#define SERCOM_USART_STATUS_BUFOVF 4
#define SERCOM_USART_INTFLAG_ERROR 8
#define SERCOM_USART_INTFLAG_TXC 2
extern uint32_t clockUs;
extern int pins[6];
inline uint32_t micros() { return clockUs; }
inline void pinMode(int, int) {}
inline void digitalWrite(int p, int v) { pins[p] = v; }
inline void noInterrupts() {}
inline void interrupts() {}
struct Flags {
  struct Bits { bool RXC=false, ERROR=false, DRE=true, TXC=false; } bit;
  struct Reg { Flags *owner; void operator=(uint32_t v) { if(v & 2) owner->bit.TXC=false; } } reg{this};
};
struct Sercom { struct { Flags INTFLAG; struct { uint32_t reg=0; } STATUS, DATA; } USART; };
extern Sercom mockSercom;
#define SERCOM5 (&mockSercom)
enum SercomParityMode { SERCOM_EVEN_PARITY, SERCOM_ODD_PARITY, SERCOM_NO_PARITY };
enum { UART_INT_CLOCK, SAMPLE_RATE_x16, UART_CHAR_SIZE_8_BITS, LSB_FIRST, SERCOM_STOP_BIT_1, UART_TX_PAD_0, SERCOM_RX_PAD_1 };
struct Core {
  void resetUART() { mockSercom.USART.INTFLAG.bit.TXC=false; }
  void initUART(int,int,uint32_t) {} void initFrame(int,int,SercomParityMode,int) {}
  void initPads(int,int) {} void enableUART() {}
};
extern Core sercom5;
extern void (*sercom5_hook)();
struct Pin { int ulPinType; };
extern Pin g_APinDescription[6];
inline void pinPeripheral(int,int) {}
