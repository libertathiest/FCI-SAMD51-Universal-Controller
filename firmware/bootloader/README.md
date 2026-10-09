# FCI Universal Controller - UF2 bootloader

Adafruit's UF2 bootloader (uf2-samdx1 v4.0.0, commit d4dc928) built for this board.
It is the ItsyBitsy M4 bootloader with the board's own pins:

- Bootloader light: **green** of the RGB LED (PB09, active-low). It pulses while waiting.
- It leaves PA22/PA23 (RELAY_NO/NC) and PB02/PB03 (RS485_TX/RX) alone. The stock
  ItsyBitsy M4 bootloader drives those pins for its LEDs, so don't use it on this board.
- USB ID: 239A:002B, the same as the ItsyBitsy M4, so the Arduino IDE treats it like one.
  A product needs its own USB VID/PID before it ships.

## Burn it, once per new board (SEGGER J-Link)

1. Power the board from USB (the J-Link only senses the board voltage).
2. Plug the J-Link into **J3 (SWD)**. J3 is the standard 10-pin 1.27 mm Cortex debug
   header: the J-Link EDU Mini cable fits directly, and a full-size J-Link needs SEGGER's
   9-pin Cortex-M adapter. Pin 1 is marked on the board.
3. In VS Code with `firmware/bringup` open: PlatformIO sidebar > Project Tasks > fci_uc > Custom >
   **Burn bootloader (J-Link)**. Or in Terminal, in this folder:

       JLinkExe -CommandFile burn.jlink

   The output should end with "Verify successful" and then "O.K.".
4. The board shows up as a USB drive named **FCIBOOT**, and the green LED pulses.

## Using it

- **Arduino IDE:** Tools > Board > Adafruit SAMD > **Adafruit ItsyBitsy M4 (SAMD51)**,
  pick the port, then Upload. Don't use `LED_BUILTIN` on the ItsyBitsy setting: it is
  PA22 (RELAY_NO) on this board. A proper FCI board entry is coming.
- **Bootloader by hand:** double-tap RESET. FCIBOOT appears, and dragging a .uf2 onto it
  updates the firmware.
- **Update the bootloader later, without the J-Link:** double-tap RESET and drag
  `update-bootloader-fci_universal_controller-v4.0.0.uf2` onto FCIBOOT.

`board_config.h` is the board definition the bootloader was built from
(uf2-samdx1/boards/fci_universal_controller/).
