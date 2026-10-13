#include "rs485_rx.h"
#include <Arduino.h>
#include "wiring_private.h"

namespace rs485 {
namespace {

constexpr uint16_t RING = 1024;                       // power of two
volatile uint8_t  ringData[RING], ringErr[RING];
volatile uint32_t ringUs[RING];
volatile uint16_t head = 0, tail = 0;
volatile uint32_t nBytes = 0, nParity = 0, nFraming = 0, nOverrun = 0, nLost = 0;

void isr() {
  Sercom *sc = SERCOM5;
  while (sc->USART.INTFLAG.bit.RXC) {
    uint8_t st = sc->USART.STATUS.reg;                // error flags belong to the character about to be read
    uint8_t d = sc->USART.DATA.reg;
    uint8_t e = 0;
    if (st & SERCOM_USART_STATUS_PERR)   { e |= 1; nParity++; }
    if (st & SERCOM_USART_STATUS_FERR)   { e |= 2; nFraming++; }
    if (st & SERCOM_USART_STATUS_BUFOVF) { e |= 4; nOverrun++; }
    if (st & (SERCOM_USART_STATUS_PERR | SERCOM_USART_STATUS_FERR | SERCOM_USART_STATUS_BUFOVF))
      sc->USART.STATUS.reg = st & (SERCOM_USART_STATUS_PERR | SERCOM_USART_STATUS_FERR | SERCOM_USART_STATUS_BUFOVF);   // write 1 to clear
    nBytes++;
    uint16_t h = head, n = (h + 1) & (RING - 1);
    if (n == tail) { nLost++; continue; }
    ringData[h] = d; ringErr[h] = e; ringUs[h] = micros();
    head = n;
  }
  if (sc->USART.INTFLAG.bit.ERROR) sc->USART.INTFLAG.reg = SERCOM_USART_INTFLAG_ERROR;
}

}  // namespace

const char *formatName(Format f) {
  static const char *const N[] = { "8N1", "8E1", "8O1" };
  return f < N_FORMATS ? N[f] : "?";
}

void begin(uint32_t baud, Format f) {
  end();
  pinMode(PIN_RS485_DE, OUTPUT);   digitalWrite(PIN_RS485_DE, LOW);      // driver off: listen only
  pinMode(PIN_RS485_RE_N, OUTPUT); digitalWrite(PIN_RS485_RE_N, LOW);    // receiver on
  pinPeripheral(PIN_RS485_RX, g_APinDescription[PIN_RS485_RX].ulPinType);
  head = tail = 0;
  sercom5_hook = isr;
  sercom5.initUART(UART_INT_CLOCK, SAMPLE_RATE_x16, baud);
  SercomParityMode p = f == F_8E1 ? SERCOM_EVEN_PARITY : f == F_8O1 ? SERCOM_ODD_PARITY : SERCOM_NO_PARITY;
  sercom5.initFrame(UART_CHAR_SIZE_8_BITS, LSB_FIRST, p, SERCOM_STOP_BIT_1);
  sercom5.initPads(UART_TX_PAD_0, SERCOM_RX_PAD_1);
  sercom5.enableUART();
}

void end() {
  sercom5_hook = nullptr;
  sercom5.resetUART();
}

bool read(Byte &b) {
  if (tail == head) return false;
  uint16_t t = tail;
  b.data = ringData[t]; b.err = ringErr[t]; b.us = ringUs[t];
  tail = (t + 1) & (RING - 1);
  return true;
}

Stats stats() {
  Stats s;
  noInterrupts();
  s.bytes = nBytes; s.parity = nParity; s.framing = nFraming; s.overrun = nOverrun; s.lost = nLost;
  interrupts();
  return s;
}

void clearStats() {
  noInterrupts();
  nBytes = nParity = nFraming = nOverrun = nLost = 0;
  interrupts();
}

}  // namespace rs485
