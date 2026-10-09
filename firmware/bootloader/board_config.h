#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

// FCI SAMD51 Universal Controller, rev A (ATSAMD51G19A-MU)
// Based on the ItsyBitsy M4 config, but on this board PA22/PA23 are RELAY_NO/NC
// (field wiring) and PB02/PB03 are RS485_TX/RX, so the bootloader must not
// touch them: no red LED on PA22, no DotStar, no UART boot (USE_UART is 0).

#define CRYSTALLESS    1            // USB clock from the DFLL; the 16 MHz crystal is for the app

#define VENDOR_NAME "FCI"
#define PRODUCT_NAME "SAMD51 Universal Controller"
#define VOLUME_LABEL "FCIBOOT"
#define INDEX_URL "https://www.fluidcomponents.com/"
#define BOARD_ID "SAMD51G19A-FCI-UC-revA"

// ItsyBitsy M4 IDs for now, so the Arduino IDE and its drivers recognise the board.
// A product needs its own USB VID/PID before it ships.
#define USB_VID 0x239A
#define USB_PID 0x002B

// Bootloader light: green of the RGB LED (common anode to +5V, cathode via R23
// to PB09), so it is active-low.
#define LED_PIN PIN_PB09
#define LED_PIN_PULLUP 1

// UART boot is off (USE_UART 0), but the source still needs these defined.
// SERCOM0 with every pad unused: nothing is ever routed to a pin.
#define BOOT_USART_MODULE                 SERCOM0
#define BOOT_USART_MASK                   APBAMASK
#define BOOT_USART_BUS_CLOCK_INDEX        MCLK_APBAMASK_SERCOM0
#define BOOT_USART_PAD_SETTINGS           UART_RX_PAD1_TX_PAD0
#define BOOT_USART_PAD3                   PINMUX_UNUSED
#define BOOT_USART_PAD2                   PINMUX_UNUSED
#define BOOT_USART_PAD1                   PINMUX_UNUSED
#define BOOT_USART_PAD0                   PINMUX_UNUSED
#define BOOT_GCLK_ID_CORE                 SERCOM0_GCLK_ID_CORE
#define BOOT_GCLK_ID_SLOW                 SERCOM0_GCLK_ID_SLOW

#endif
