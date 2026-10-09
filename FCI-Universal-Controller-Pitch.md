# FCI Universal Controller — Product Pitch

Working pitch and feature notes — September 28, 2026

## Pitch

One versatile controller for powering, programming, reading, monitoring, and troubleshooting instruments. The FCI Universal Controller brings flowmeter service functions, 4–20 mA current measurement, serial diagnostics, and sound generation together on one expandable platform.

**DMA-assisted high-speed data capture and transfer** frees the processor for monitoring, decoding, and control. An onboard battery-backed real-time clock provides timekeeping for future timestamped measurements and diagnostic records.

## Intended applications

- **FC10 power supply, programmer, reader, and monitor**, with **4–20 mA current measurement**.
- **Bio Resonance sound generator**.
- **FC88 replacement for ST51-series flowmeters**, supporting monitoring and selected flow-parameter writing.
- **PROFIBUS sniffer, monitor, and troubleshooting tool**, with RS-485 receive and transmit hardware for future firmware capabilities.

## Hardware and platform features

- SAMD51 microcontroller.
- **DMA-assisted high-speed data capture and transfer.**
- TI THVD2450V RS-485 transceiver, rated for up to 50 Mbps.
- Separate RS-232 and RS-485 interfaces.
- USB connectivity for programming and computer communication.
- Onboard real-time clock with battery backup.
- SPI, I²C, and GPIO expansion, subject to final pin allocation.
- Display interface, encoder, buttons, buzzer, and status LEDs for local operation.

## Brochure preparation notes

This is a working feature pitch, not a statement that every application is implemented or validated. Confirm final hardware, firmware, and measured performance before publication.

The **50 Mbps figure describes the TI transceiver**, not a verified SAMD51 capture or PROFIBUS sniffing rate. Establish the complete system capture rate through firmware development and testing; settle the final wording during brochure preparation.

Keep the approved phrase: **DMA-assisted high-speed data capture and transfer**.

Confirm the intended product designation “FC10” before publication; earlier project discussions also use “FS10.” Do not silently substitute either name.
