RS-485 diagnostics update — 29 October 2026

Source: firmware/controller in the local FCI-SAMD51-Universal-Controller repository.
The existing RS-485 app now opens a five-item submenu:
  Receive monitor: retains baud/format selection, counters and hex frame display.
  Port settings / pins: turn to change, push to select baud or format.
  TX 0x55 burst: hold to send sixteen 0x55 bytes once.
  Local self-echo: hold to transmit and receive through the onboard transceiver.
  External echo: hold to send to a remote adapter that echoes the exact packet.
Red returns to the submenu; red at the submenu returns to product selection.
The existing knob+panel global exit remains available. Settings remain in RAM.
No automatic repeat, station scanning, Modbus writes or Modbus decoder is added.

Pin evidence
The custom board variant and PCB production netlist agree:
  SERCOM5 TX pad 0: PB02, Arduino pin 3, MCU U3 pad 47 -> U7 DI pad 5.
  SERCOM5 RX pad 1: PB03, Arduino pin 2, MCU U3 pad 48 <- U7 RO pad 2.
  DE: PA05, Arduino pin 4, MCU U3 pad 10 -> U7 pad 3 (high enables).
  /RE: PA04, Arduino pin 5, MCU U3 pad 9 -> U7 pad 4 (low enables).
Files: firmware/common/variants/fci_uc/variant.{h,cpp}; kicad/production/netlist.ipc.
This establishes design mapping; it does not verify the physical assembly.

Transmission behavior
Entry, completion, timeout and exit leave DE low and /RE low.
A deliberate hold on an active-test screen requests one bounded packet.
A quiet interval and empty RX queue are required before transmission. This is
not collision arbitration: use active tests only on an isolated bench bus.
TX uses nonblocking polling and waits for SERCOM5 TXC, not just DRE, before
releasing DE. The installed core's flushUART can return on DRE, so it is not used.
A watchdog of calculated wire time plus 100 ms releases DE and resets the UART
if TX does not finish. Reopen the screen after a TX timeout.
Receive draining is bounded so continuous traffic cannot starve buttons or TX.

Bench checks still required (no firmware was flashed by this task)
1. Disconnect the live plant bus. Confirm power, transceiver and J11 wiring.
2. Open Receive monitor: confirm DE stays low. Feed known data from a USB-RS485
   adapter at 9600 8N1. Compare bytes; vary baud/parity and check error counts.
3. Open TX 0x55 burst. Pressing/turning must not transmit. Hold once and scope
   TX, DE and A/B. Verify 16 bytes and that DE falls after the final stop bit.
   Higher baud rates especially require measurement; the UI poll loop may add
   inter-byte gaps. This is a diagnostic burst, not a Modbus RTU frame engine.
4. Open Local self-echo and hold with no remote transmitter connected. Expect
   55 AA 00 FF 46 43 49 0D exactly. PASS confirms only the local echo path.
5. For External echo, connect a second adapter with compatible A/B polarity,
   signal reference and appropriate termination. Disable adapter local echo;
   have the remote host return the exact eight bytes after receiving the packet.
   The controller disables its own receiver during TX. Expect PASS after the
   2-second observation interval. No reply, wrong bytes, extra bytes, UART
   errors or software drops fail. Never short A to B as a loopback test.
6. Exit during a test, re-enter, and verify DE low and receive restored. Check
   FS10, ST51 and the service serial screen after leaving the diagnostics.
7. Repeat at other supported formats/rates. Document physical results separately.

Software validation
  pio run -e fci_uc
  sh RS485/test_driver.sh
  sh RS485/test_ui.sh /tmp/rs485-previews
The driver harness compiles the real rs485_rx.cpp against modeled registers;
it checks quiet gating, length limits, TXC vs DRE, receiver mode, timeout and exit.
The UI harness uses real app/ui code with a fake bus and checks navigation,
explicit TX, success, corruption, UART error, missing echo, TX timeout and exit.
Screenshots are simulations, not measured hardware results. Existing monitor
preview remains supported by tools/host/preview_rs485.sh.

Installation / scope
The live local project is already updated. The accompanying patch is relative
to the repository root and contains only this task's changes. Alternatively,
copy the archive's firmware/ tree over the matching project. Back up first if
applying to a different or subsequently edited checkout. Unrelated existing
main.cpp, FS10 work, production settings and hardware files were not changed.
