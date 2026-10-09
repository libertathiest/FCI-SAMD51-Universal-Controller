# Quansheng Radio Controller (function #4 on the FCI SAMD51 Universal Controller)

Front-panel controller for a Quansheng handheld (UV-K5 family). The radio keeps its own
MCU (DP32G030) and RF chip (Beken BK4819); this board talks to it over the radio's
programming jack (3.3 V TTL UART, 38400 8N1) and provides the UI: TFT, encoder, keys,
spectrum/waterfall, memories, timestamped logging.

    SAMD51 + TFT + encoder  <->  3.3 V UART (K-plug)  <->  radio MCU (custom fw)  <->  BK4819

## Phases

0. **Breadboard on the Adafruit Grand Central M4 first** (same SAMD51 family, TFT already
   wired: CS 53, DC 10, RST 9, LED 2, SPI 51/52). Radio on **Serial1: D0 = RX, D1 = TX**,
   GND common, 3.3 V direct (no level shifter). Use a separate 2-pin Kenwood K-plug pigtail;
   keep the USB programming cable intact for backup/flash. Verify K-plug pinout with a
   meter (radio TX idles ~3.3 V) before connecting D1.

1. **Link test (no flashing).** Send the stock "hello" packet (XOR-obfuscated, documented
   by the open-source community); show the firmware version on the TFT.
2. **Back up, then flash.** Full EEPROM dump incl. the calibration block (unique per radio)
   BEFORE anything else. Then flash an open-source firmware (egzumer / F4HWN).
3. **Remote command set in radio firmware.** Small handler: set freq/mode/BW/squelch,
   read RSSI/squelch/battery, RSSI sweep for spectrum, PTT (band-limited).
   DP32G030 has 64 KB flash -> strip on-radio UI/menus to make room.
4. **Controller UI** on the SAMD51 (strip-buffered DMA TFT, encoder, logs w/ DS3231 time).
   Later: radio speaker/mic audio via SAMD51 ADC/DAC.

## Hardware notes (from schematic pin audit, 2026-10-04)

- MCU is ATSAMD51G19A: 512 KB flash / 192 KB RAM -> no full TFT frame buffer; use strips.
- Existing UART-TX/RX (PA16/PA17, SERCOM1) appears to feed the RS-232 path (MAX3232; confirm) - not usable
  for the radio's 3.3 V TTL port without switching.
- No free ADC-capable pins. Free GPIO: PA00 (IRQ_SPARE), PA01 (RESET_SPARE), PB23 (CS_SPARE).
- Candidate dedicated radio UART: SERCOM3 on PA22 (PAD0 = TX) / PA23 (PAD1 = RX), moving
  RELAY_NO / RELAY_NC to PA00 / PA01. To verify in KiCad before committing.
- Candidate analog pin: free PB09 (ADC0 AIN3 / ADC1 AIN1) by moving LED_GRN to PB23.

## Status / next session

- 2026-10-04: project defined, folder created, pin audit done. Jesse has the radio and the
  USB programming cable. Resume next week with Phase 0/1: Claude to write the Grand Central
  hello-packet sketch (38400 8N1, verify packet framing/XOR key against open-source k5 tools).

## Open items

- Radio model / revision (UV-K5, K5(8), K6, 5R Plus) and K-plug pinout from the cable.
- Regulatory: RX anywhere; TX only within licensed bands -> enforce band limits in controller.
