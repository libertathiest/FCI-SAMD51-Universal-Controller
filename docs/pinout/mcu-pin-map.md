# SAMD51 MCU pin map (rev A)

Generated 2026-10-12 from the schematic netlist (`kicad-cli`) and checked against
`firmware/common/variants/fci_uc/`. Arduino # is the pin number in the variant; power pins omitted.

| MCU pad | Port | Net | Arduino # | Firmware name / use |
|---|---|---|---|---|
| 1 | PA00 | IRQ_SPARE | 19 | PIN_IRQ_SPARE |
| 2 | PA01 | RESET_SPARE | 20 | PIN_RESET_SPARE |
| 3 | PA02 | Net-(U2B-+) | 22 | PIN_A0 |
| 4 | PA03 | VIN_SENSE | 23 | PIN_A1 |
| 7 | PB08 | CURRENT_SENSE | 24 | PIN_A2 |
| 8 | PB09 | LED_GRN | 14 | PIN_LED_GRN |
| 9 | PA04 | RS485_RE_N | 5 | PIN_RS485_RE_N |
| 10 | PA05 | RS485_DE | 4 | PIN_RS485_DE |
| 11 | PA06 | USB_PRESENT | 25 | PIN_A3 |
| 12 | PA07 | TFT_DC | 6 | PIN_TFT_DC |
| 13 | PA08 | MOSI | 30 | PIN_SPI_MOSI |
| 14 | PA09 | SCK | 29 | PIN_SPI_SCK |
| 15 | PA10 | MISO | 28 | PIN_SPI_MISO |
| 16 | PA11 | TFT_CS | 7 | PIN_TFT_CS |
| 19 | PB10 | LED_RED | 13 | PIN_LED_RED |
| 20 | PB11 | PANEL-SW | 12 | PIN_PANEL_SW |
| 21 | PA12 | SDA | 26 | PIN_WIRE_SDA |
| 22 | PA13 | SCL | 27 | PIN_WIRE_SCL |
| 23 | PA14 | Net-(U3-PA14_XIN0_S2P2-S4P2) | - | 16 MHz crystal XOSC0 (not mapped, clock core) |
| 24 | PA15 | Net-(U3-PA15_XOUT0_S2P3-S4P3) | - | 16 MHz crystal XOSC0 |
| 25 | PA16 | UART-TX | 1 | PIN_RS232_TX |
| 26 | PA17 | UART-RX | 0 | PIN_RS232_RX |
| 27 | PA18 | BUZ-CTRL | 16 | PIN_BUZZER |
| 28 | PA19 | TFT_RST | 8 | PIN_TFT_RST |
| 29 | PA20 | ENC_A | 9 | PIN_ENC_A |
| 30 | PA21 | ENC_B | 10 | PIN_ENC_B |
| 31 | PA22 | RELAY_NO | 17 | PIN_RELAY_NO |
| 32 | PA23 | RELAY_NC | 18 | PIN_RELAY_NC |
| 33 | PA24 | RD- | 31 | PIN_USB_DM |
| 34 | PA25 | RD+ | 32 | PIN_USB_DP |
| 37 | PB22 | LED_BLUE | 15 | PIN_LED_BLUE |
| 38 | PB23 | CS_SPARE | 21 | PIN_CS_SPARE |
| 39 | PA27 | ENC_SW | 11 | PIN_ENC_SW |
| 45 | PA30 | Net-(J3-SWDCLK) | - | SWD clock (J3) |
| 46 | PA31 | Net-(J3-SWDIO) | - | SWD data (J3) |
| 47 | PB02 | RS485_TX | 3 | PIN_RS485_TX |
| 48 | PB03 | RS485_RX | 2 | PIN_RS485_RX |
