/*
  FCI SAMD51 Universal Controller, rev A - Arduino pin table.
  Order must match the PIN_* numbers in variant.h.

  Copyright (c) 2014-2015 Arduino LLC.  All right reserved.
  LGPL 2.1 or later (see variant.h).
*/

#include "variant.h"

const PinDescription g_APinDescription[] =
{
  // 0..3  Serial ports
  { PORTA, 17, PIO_SERCOM,     PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_1 },  // 0  RS232_RX  SERCOM1.1
  { PORTA, 16, PIO_SERCOM,     PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_0 },  // 1  RS232_TX  SERCOM1.0
  { PORTB,  3, PIO_SERCOM_ALT, PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_3 },  // 2  RS485_RX  SERCOM5.1
  { PORTB,  2, PIO_SERCOM_ALT, PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_2 },  // 3  RS485_TX  SERCOM5.0
  { PORTA,  5, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_5 },  // 4  RS485_DE
  { PORTA,  4, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_4 },  // 5  RS485_RE_N

  // 6..8  Display
  { PORTA,  7, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_7 },  // 6  TFT_DC
  { PORTA, 11, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_11 }, // 7  TFT_CS
  { PORTA, 19, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_3 },  // 8  TFT_RST

  // 9..12  Controls
  { PORTA, 20, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_4 },  // 9  ENC_A
  { PORTA, 21, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_5 },  // 10 ENC_B
  { PORTA, 27, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_11 }, // 11 ENC_SW
  { PORTB, 11, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, NOT_AN_INTERRUPT },// 12 PANEL_SW

  // 13..16  RGB LED (active low) and buzzer
  { PORTB, 10, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, NOT_AN_INTERRUPT },// 13 LED_RED
  { PORTB,  9, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, NOT_AN_INTERRUPT },// 14 LED_GRN
  { PORTB, 22, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, NOT_AN_INTERRUPT },// 15 LED_BLUE
  { PORTA, 18, PIO_DIGITAL,    PIN_ATTR_PWM_F,   No_ADC_Channel, TCC1_CH2,   TC3_CH0,      EXTERNAL_INT_2 },  // 16 BUZZER

  // 17..18  FS10 relay contacts (inputs)
  { PORTA, 22, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_6 },  // 17 RELAY_NO
  { PORTA, 23, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_7 },  // 18 RELAY_NC

  // 19..21  Spares (J6)
  { PORTA,  0, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_0 },  // 19 IRQ_SPARE
  { PORTA,  1, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_1 },  // 20 RESET_SPARE
  { PORTB, 23, PIO_DIGITAL,    PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, NOT_AN_INTERRUPT },// 21 CS_SPARE

  // 22..25  Analog
  { PORTA,  2, PIO_ANALOG,     PIN_ATTR_ANALOG,  ADC_Channel0,   NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_2 },  // 22 A0 AUDIO_DAC (DAC0)
  { PORTA,  3, PIO_ANALOG,     PIN_ATTR_ANALOG,  ADC_Channel1,   NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_3 },  // 23 A1 VIN_SENSE
  { PORTB,  8, PIO_ANALOG,     PIN_ATTR_ANALOG,  ADC_Channel2,   NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_8 },  // 24 A2 LOOP_SENSE
  { PORTA,  6, PIO_ANALOG,     PIN_ATTR_ANALOG,  ADC_Channel6,   NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_6 },  // 25 A3 USB_PRESENT

  // 26..27  I2C (SERCOM2)
  { PORTA, 12, PIO_SERCOM,     PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_12 }, // 26 SDA
  { PORTA, 13, PIO_SERCOM,     PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_13 }, // 27 SCL

  // 28..30  SPI (SERCOM0)
  { PORTA, 10, PIO_SERCOM,     PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_10 }, // 28 MISO
  { PORTA,  9, PIO_SERCOM,     PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_9 },  // 29 SCK
  { PORTA,  8, PIO_SERCOM,     PIN_ATTR_DIGITAL, No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_NMI },// 30 MOSI

  // 31..32  USB
  { PORTA, 24, PIO_COM,        PIN_ATTR_NONE,    No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_8 },  // 31 USB_DM
  { PORTA, 25, PIO_COM,        PIN_ATTR_NONE,    No_ADC_Channel, NOT_ON_PWM, NOT_ON_TIMER, EXTERNAL_INT_9 },  // 32 USB_DP
};

const void* g_apTCInstances[TCC_INST_NUM + TC_INST_NUM] = { TCC0, TCC1, TCC2, TC0, TC1, TC2, TC3 };
const uint32_t GCLK_CLKCTRL_IDs[TCC_INST_NUM + TC_INST_NUM] = {
  TCC0_GCLK_ID, TCC1_GCLK_ID, TCC2_GCLK_ID, TC0_GCLK_ID, TC1_GCLK_ID, TC2_GCLK_ID, TC3_GCLK_ID };

SERCOM sercom0(SERCOM0);
SERCOM sercom1(SERCOM1);
SERCOM sercom2(SERCOM2);
SERCOM sercom3(SERCOM3);
SERCOM sercom4(SERCOM4);
SERCOM sercom5(SERCOM5);

// RS-232 on SERCOM1
Uart Serial1(&sercom1, PIN_SERIAL1_RX, PIN_SERIAL1_TX, PAD_SERIAL1_RX, PAD_SERIAL1_TX);
void SERCOM1_0_Handler() { Serial1.IrqHandler(); }
void SERCOM1_1_Handler() { Serial1.IrqHandler(); }
void SERCOM1_2_Handler() { Serial1.IrqHandler(); }
void SERCOM1_3_Handler() { Serial1.IrqHandler(); }

// RS-485 on SERCOM5
Uart Serial2(&sercom5, PIN_SERIAL2_RX, PIN_SERIAL2_TX, PAD_SERIAL2_RX, PAD_SERIAL2_TX);
// The RS-485 tester (src/rs485_rx.*) takes the receive interrupt through this hook so it can count parity and framing errors,
// which the stock Uart driver clears and throws away.  With the hook empty, Serial2 behaves as usual.
void (*sercom5_hook)() = 0;
void SERCOM5_0_Handler() { if (sercom5_hook) sercom5_hook(); else Serial2.IrqHandler(); }
void SERCOM5_1_Handler() { if (sercom5_hook) sercom5_hook(); else Serial2.IrqHandler(); }
void SERCOM5_2_Handler() { if (sercom5_hook) sercom5_hook(); else Serial2.IrqHandler(); }
void SERCOM5_3_Handler() { if (sercom5_hook) sercom5_hook(); else Serial2.IrqHandler(); }
