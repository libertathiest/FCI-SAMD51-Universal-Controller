# Rev B change list

Running list of improvements for the next board spin. Rev A boards work without them.

- **Series resistors on the relay inputs.** RELAY_NO (PA22 to J9.6) and RELAY_NC (PA23 to
  J10.4) go straight from the SAMD51 to field wiring. Add 1 kΩ in series with each, close to
  the connector, to protect the pins from wiring mistakes and static. An ESD diode array
  (like the SP0503 already on the board) would add more protection.
  - Rev A fix (2026-10-08): 1 kΩ soldered in series at the J9.6 / J10.4 header.
  - Check that the FS10 relay common is wired to COM, never to 24 V.
  - Rev A relies on the SAMD51's internal pull-ups (~40-50 kΩ), which are weak for a field
    cable. Rev B input circuit for each contact:

        3.3V ─ 4.7k-10k pull-up ─┬─ 1k ─ MCU pin
                                 │
        field contact ───────────┤
                                 ├─ 10-100 nF to COM   (noise filter)
                                 └─ ESD diode to COM   (e.g. one SP0503 channel)

    Firmware debounces (10-20 ms) on top.
