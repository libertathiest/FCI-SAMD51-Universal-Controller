/*
  FCI SAMD51 Universal Controller, rev A (ATSAMD51G19A-MU) - Arduino variant
  Pin map from kicad/FCI-SAMD51-Universal-Controller.kicad_sch (netlist 2026-10-08).
  Based on Adafruit's ItsyBitsy M4 variant (same chip).

  Copyright (c) 2014-2015 Arduino LLC.  All right reserved.
  This library is free software; you can redistribute it and/or modify it under
  the terms of the GNU Lesser General Public License as published by the Free
  Software Foundation; either version 2.1 of the License, or (at your option) any
  later version.
*/

#ifndef _VARIANT_FCI_UC_
#define _VARIANT_FCI_UC_

#define ARDUINO_SAMD_VARIANT_COMPLIANCE 10610

// Clocks: CRYSTALLESS (DFLL48M, USB clock recovery) for now.  The board's 16 MHz
// crystal on PA14/PA15 (XOSC0) is not used by the core yet.
#define VARIANT_MAINOSC    (32768ul)
#define VARIANT_MCK        (F_CPU)
#define VARIANT_GCLK0_FREQ (F_CPU)
#define VARIANT_GCLK1_FREQ (48000000UL)
#define VARIANT_GCLK2_FREQ (100000000UL)

#include "WVariant.h"

#ifdef __cplusplus
#include "SERCOM.h"
#include "Uart.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define PINS_COUNT           (33u)
#define NUM_DIGITAL_PINS     (22u)
#define NUM_ANALOG_INPUTS    (4u)
#define NUM_ANALOG_OUTPUTS   (1u)
#define analogInputToDigitalPin(p)  ((p < NUM_ANALOG_INPUTS) ? (p) + PIN_A0 : -1)

#define digitalPinToPort(P)        ( &(PORT->Group[g_APinDescription[P].ulPort]) )
#define digitalPinToBitMask(P)     ( 1 << g_APinDescription[P].ulPin )
#define portOutputRegister(port)   ( &(port->OUT.reg) )
#define portInputRegister(port)    ( &(port->IN.reg) )
#define portModeRegister(port)     ( &(port->DIR.reg) )
#define digitalPinHasPWM(P)        ( g_APinDescription[P].ulPWMChannel != NOT_ON_PWM || g_APinDescription[P].ulTCChannel != NOT_ON_TIMER )

// ---------------------------------------------------------------- board pins
// Serial ports (pins 0..3)
#define PIN_RS232_RX     (0u)   // PA17  MAX3232 R1OUT  (ST51 / FC88 link, RJ12 J5 + J9)
#define PIN_RS232_TX     (1u)   // PA16  MAX3232 T1IN
#define PIN_RS485_RX     (2u)   // PB03  THVD2450 RO
#define PIN_RS485_TX     (3u)   // PB02  THVD2450 DI
#define PIN_RS485_DE     (4u)   // PA05  driver enable (high = transmit), R27 pull-down
#define PIN_RS485_RE_N   (5u)   // PA04  receiver enable, active low, R28 pull-down
// Display (J7, ILI9341 on SPI)
#ifdef TFT_ON_J6
// 2026-11-26: build for a board whose J7 pads were burnt off.  The display is cabled to J6 (the
// "spare" header) instead: J6 CS/RST/IRQ carry the display's CS/RESET/DC, the SPI lines are the
// same bus.  HART (which uses these J6 pins) is disabled in this build.  Env: fci_uc_tft_j6.
// The cable on that board has the display's CS on J6 RST and its RESET on J6 CS (swapped when
// soldered, 2026-11-26), so the pins are swapped here to match the cable.
#define PIN_TFT_DC       (19u)  // PA00  J6.5 IRQ
#define PIN_TFT_CS       (20u)  // PA01  J6.4 "RST" pad (R29 pull-up keeps CS idle high)
#define PIN_TFT_RST      (21u)  // PB23  J6.3 "CS" pad
#else
#define PIN_TFT_DC       (6u)   // PA07
#define PIN_TFT_CS       (7u)   // PA11
#define PIN_TFT_RST      (8u)   // PA19
#endif
// Controls
#define PIN_ENC_A        (9u)   // PA20  EXTINT4
#define PIN_ENC_B        (10u)  // PA21  EXTINT5
#define PIN_ENC_SW       (11u)  // PA27  EXTINT11, active low
#define PIN_PANEL_SW     (12u)  // PB11  SW2, active low (no interrupt: EXTINT11 is ENC_SW)
// RGB LED (common anode to +5V): ACTIVE LOW
#define PIN_LED_RED      (13u)  // PB10
#define PIN_LED_GRN      (14u)  // PB09  (also the bootloader light)
#define PIN_LED_BLUE     (15u)  // PB22
#define PIN_BUZZER       (16u)  // PA18  2N7002 gate, PWM on TCC1 ch2
// FS10 relay contacts (field wiring, no series resistor on rev A): inputs only
#define PIN_RELAY_NO     (17u)  // PA22  J9.6   EXTINT6
#define PIN_RELAY_NC     (18u)  // PA23  J10.4  EXTINT7
// Spares on J6
#define PIN_IRQ_SPARE    (19u)  // PA00  J6.5
#define PIN_RESET_SPARE  (20u)  // PA01  J6.4 (R29 pull-up)
#define PIN_CS_SPARE     (21u)  // PB23  J6.3

// Analog (pins 22..25)
#define PIN_A0           (22u)  // PA02  AIN0 / DAC0: audio out -> U2B buffer -> TPL0401 -> J2
#define PIN_A1           (23u)  // PA03  AIN1: VIN_SENSE  = 24V x 20k/220k (x11)
#define PIN_A2           (24u)  // PB08  AIN2: CURRENT_SENSE = 4-20 mA loop x 150 R (buffered)
#define PIN_A3           (25u)  // PA06  AIN6: USB_PRESENT = VUSB x 180k/300k
#define PIN_AUDIO_DAC    PIN_A0
#define PIN_VIN_SENSE    PIN_A1
#define PIN_LOOP_SENSE   PIN_A2
#define PIN_USB_PRESENT  PIN_A3
#define PIN_DAC0         PIN_A0
#define PIN_DAC1         (255u) // PA05 is RS485_DE on this board: no second DAC
static const uint8_t A0 = PIN_A0;
static const uint8_t A1 = PIN_A1;
static const uint8_t A2 = PIN_A2;
static const uint8_t A3 = PIN_A3;
static const uint8_t DAC0 = PIN_DAC0;
#define ADC_RESOLUTION   12

// The green LED stands in for LED_BUILTIN.  Remember it is active low.
#define PIN_LED          PIN_LED_GRN
#define LED_BUILTIN      PIN_LED_GRN
#define LED_ON           LOW
#define LED_OFF          HIGH

// Serial1 = RS-232 (SERCOM1, PA16 TX pad 0, PA17 RX pad 1)
#define PIN_SERIAL1_RX   PIN_RS232_RX
#define PIN_SERIAL1_TX   PIN_RS232_TX
#define PAD_SERIAL1_RX   (SERCOM_RX_PAD_1)
#define PAD_SERIAL1_TX   (UART_TX_PAD_0)
// Serial2 = RS-485 (SERCOM5, PB02 TX pad 0, PB03 RX pad 1)
#define PIN_SERIAL2_RX   PIN_RS485_RX
#define PIN_SERIAL2_TX   PIN_RS485_TX
#define PAD_SERIAL2_RX   (SERCOM_RX_PAD_1)
#define PAD_SERIAL2_TX   (UART_TX_PAD_0)

// SPI (SERCOM0): MOSI PA08 pad 0, SCK PA09 pad 1, MISO PA10 pad 2.  TFT + spare SPI J6
#define SPI_INTERFACES_COUNT 1
#define PIN_SPI_MISO     (28u)
#define PIN_SPI_SCK      (29u)
#define PIN_SPI_MOSI     (30u)
#define PERIPH_SPI       sercom0
#define PAD_SPI_TX       SPI_PAD_0_SCK_1
#define PAD_SPI_RX       SERCOM_RX_PAD_2
static const uint8_t SS   = PIN_TFT_CS;
static const uint8_t MOSI = PIN_SPI_MOSI;
static const uint8_t MISO = PIN_SPI_MISO;
static const uint8_t SCK  = PIN_SPI_SCK;

// I2C (SERCOM2): SDA PA12 pad 0, SCL PA13 pad 1.  DS3231 RTC 0x68, TPL0401A 0x2E, J4
#define WIRE_INTERFACES_COUNT 1
#define PIN_WIRE_SDA     (26u)
#define PIN_WIRE_SCL     (27u)
#define PERIPH_WIRE      sercom2
#define WIRE_IT_HANDLER   SERCOM2_Handler
#define WIRE_IT_HANDLER_0 SERCOM2_0_Handler
#define WIRE_IT_HANDLER_1 SERCOM2_1_Handler
#define WIRE_IT_HANDLER_2 SERCOM2_2_Handler
#define WIRE_IT_HANDLER_3 SERCOM2_3_Handler
static const uint8_t SDA = PIN_WIRE_SDA;
static const uint8_t SCL = PIN_WIRE_SCL;

// USB
#define PIN_USB_DM       (31u)
#define PIN_USB_DP       (32u)
// USB host mode is not used on this board; the core only touches this pin in
// UHD_Init() (USB host), which is never called.  Points at the unused spare.
#ifdef TFT_ON_J6
#define PIN_USB_HOST_ENABLE (7u)   // PA11, the unused J7 CS (PB23 drives the display reset here)
#else
#define PIN_USB_HOST_ENABLE PIN_CS_SPARE
#endif

#define I2S_INTERFACES_COUNT 0
#define I2S_DEVICE           0

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
extern SERCOM sercom0;
extern SERCOM sercom1;
extern SERCOM sercom2;
extern SERCOM sercom3;
extern SERCOM sercom4;
extern SERCOM sercom5;
extern Uart Serial1;   // RS-232
extern Uart Serial2;   // RS-485 (drive PIN_RS485_DE / PIN_RS485_RE_N yourself)
extern void (*sercom5_hook)();   // set by src/rs485_rx.cpp to take over the SERCOM5 interrupts (listen-only tester)
#define SerialRS232 Serial1
#define SerialRS485 Serial2
#endif

#define SERIAL_PORT_USBVIRTUAL      Serial
#define SERIAL_PORT_MONITOR         Serial
#define SERIAL_PORT_HARDWARE        Serial1
#define SERIAL_PORT_HARDWARE_OPEN   Serial1

#endif /* _VARIANT_FCI_UC_ */
