// Development pin map: run the FCI controller firmware on an Adafruit Grand Central M4.
// Pulled in by controller/src/board.h when the grandcentral_jlink environment defines FCI_GC_DEV.
// Only what is actually wired is real; the rest are free pins so the code runs unchanged.
#pragma once
#include <Arduino.h>
#include "Uart.h"

#define FCI_ON_GRAND_CENTRAL
#define FCI_USB_PRESENT_FIXED false   // bench: A2 floats, so its noise flipped the FS10 screen between modes (true = bridge mode)
#define FCI_NO_RTC              // no DS3231 on the bench: reading it blocks the main loop for seconds
#define FCI_FAKE_SUPPLY_V 24.0f  // bench: pretend the 24 V supply is on
#define FCI_FS10_SIM            // simulated FS10 on Serial2 (see controller/src/fs10_sim.cpp for the wiring)
#define FCI_RAM_BALLAST  65536   // 256 KB Grand Central minus 64 KB = the real chip's 192 KB

// ---- wired on the bench -------------------------------------------------------------
#define PIN_TFT_CS        53     // ILI9341 on the SPI header
#define PIN_TFT_DC        10
#define PIN_TFT_RST       9
#define PIN_TFT_BL        2      // backlight, driven high by board::begin()
#define PIN_ENC_A         33     // EC11 module plugged into the header (A and B swapped so clockwise = down)
#define PIN_ENC_B         31
#define PIN_ENC_SW        35

// Settings that differ from the FCI board (board.cpp has the defaults)
#define ENC_PIN_MODE      INPUT_PULLUP   // FCI board has external pull-ups
#define ENC_QUARTERS_PER_DETENT 2        // EC11: 2 quadrature steps per click
#define ENC_DEBOUNCE_US   1000           // bare module bounces for ~1 ms per edge (measured)

// ---- not wired yet (free pins; wire a button/pot/LED here to try that feature) -------
#define PIN_PANEL_SW      47     // panel button, to GND
#define PIN_RELAY_NO      36     // FS10 relay contacts, to GND
#define PIN_RELAY_NC      38
#define PIN_BUZZER        39
#define PIN_LED_RED       41     // RGB LED, common anode: LOW = on
#define PIN_LED_GRN       43
#define PIN_LED_BLUE      45
#define PIN_RS485_DE      37
#define PIN_RS485_RE_N    49
#define PIN_AUDIO_DAC     PIN_A0 // the Grand Central's DAC0
#define PIN_VIN_SENSE     PIN_A1 // 24 V input divider
#define PIN_USB_PRESENT   PIN_A2
#define PIN_LOOP_SENSE    PIN_A3 // 4-20 mA loop voltage (0-3.3 V): a pot here simulates the loop

// ---- serial ports --------------------------------------------------------------------
// The FCI firmware uses Serial1 (RS-232) and Serial2 (RS-485). The Grand Central's stock core
// defines only Serial1 (D0/D1), so Serial2 (D18 TX / D19 RX, SERCOM4) is added in
// controller/src/gc_serial2.cpp. Both are bare 3.3 V logic here: no MAX3232 / THVD2450.
extern Uart Serial2;
