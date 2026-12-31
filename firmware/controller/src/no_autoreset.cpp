// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// The Arduino USB serial code reboots the board into the bootloader when a PC opens the port at 1200 baud and closes it
// (that is how the Arduino IDE and PlatformIO trigger an upload).  PC software that scans COM ports at several baud rates does
// the same by accident, which dropped the board into the bootloader with a blank screen in the middle of use (seen twice).
// platformio.ini links with -Wl,--wrap=initiateReset, so the core's call lands here and does nothing.
// To update the firmware over USB, hold the knob down while the unit powers up (FCIBOOT appears), or use the J-Link.
extern "C" void __wrap_initiateReset(int) {}
