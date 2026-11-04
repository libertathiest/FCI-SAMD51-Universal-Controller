# Project status (updated 2026-11-04)

## Modbus Tester: ST80 live readings, built and flashed (2026-11-04)
- **What it is:** the old RS-485 tester is now **Modbus Tester**, opening on two choices: **ST80 live readings** and **RS-485 Diagnostics** (the previous five-item tester: receive monitor, port settings/pins, TX 0x55 burst, local self-echo, external echo). Red returns to the Modbus menu, red again to product selection.
- **ST80 page:** short press runs one six-request cycle, short press while reading pauses; hold toggles automatic cycles; turn selects overview, flow, temperature, totalizer, meter status, communications diagnostics and setup help; red stops polling and goes back. Entering the page forces 9600 8E1 and restores the diagnostics baud/format on the way out.
- **READ ONLY.** Address 1, 9600 8E1, **FC03 only, no write commands anywhere** (no totalizer reset/start/stop). Registers: flow 4100 (2 words, IEEE binary32, high word first); temperature 4102 (2 words, binary32); total 4104 (4 words, IEEE binary64, MS word first); units 4119 (3 words); status 4124 (3 words, retries 2 words on an illegal-address exception); totalizer enabled 4117 (1 word).
- **The manual contradicts itself and the firmware handles it:** ST80 manual 06EN003490 Rev E Tables 20 and 24 disagree on the units/status addresses, so the alternates 4019/4024 are tried on an illegal-address exception or an unrecognised temperature unit code, and the **addresses actually in use are shown on the communications diagnostics page** rather than guessed silently. Table 22 duplicates flow codes 78/79; those and unknown codes are shown numerically.
- **Validation:** CRC, UART errors, wrong ID/function/length, lost bytes and non-finite floats are all rejected. Each field keeps its own last good value and validity, so one failed field goes stale without hiding the others; data older than 10 s is stale; unverified or stale units are not applied. LIVE means every requested group is current, **not** that the meter is fault-free. Status words are shown as raw flags: ST100 fault descriptions are *not* assumed to apply to the ST80. Polls are ≥100 ms apart, 1 s between cycles, 1 s response timeout. One bus master only.
- **Tests, all passing:** `sh tools/host/test_st80_live.sh <dir>` (read-only whitelist, 6-field cycle, float32/64, units, metadata fallback, partial failures, CRC, wrong ID, NaN/Inf, timeout, pause, exit, busy, TX timeout), `sh RS485/test_ui.sh <dir>`, `sh RS485/test_driver.sh`. Clean `pio run -e fci_uc`: **RAM 36,748 B (18.7%), Flash 223,524 B (45.5%)**. RAM has grown from the 34.5 KB noted earlier — still fine, but it is the figure to watch against the frame buffer.
- **Flashed 2026-11-04** through the J-Link at 0x4000 (not the bootloader burn, so the saved-dumps ring and settings survived); verify clean, board boots into Modbus Tester with ST80 live readings. Confirmed by an SWD frame-buffer screenshot.
- **BENCH RUN against a real meter (2026-11-04, driven over SWD with `tools/jlink_dbg.py`): the link works, the metadata decodes, and the process values are genuinely zero because the meter has no probe.** (The original heading here read “the data does not decode” — that was wrong twice over, see the corrections below: units were stale rather than undecodable, and the zeros are real.) Read the sub-bullets in order; several supersede earlier ones.
  - **Transport is healthy:** 1075 requests sent, 1073 valid, **0 CRC errors**, 4 errors / 1 timeout over the whole run, reply time ~76 ms. A single push ran a complete six-request cycle (sent 1069 -> 1075, valid 1067 -> 1073, no new errors). So wiring, baud, parity, CRC, framing and the request/response engine are all proven on real hardware.
  - **The address fallback FIRED and it was right to:** the diagnostics page reports **Unit / status addr 4019 / 4024**, the Table 20 alternates, not the Table 24 primaries 4119/4124. The real meter rejects the primaries. This is the manual's self-contradiction showing up in practice, and the fallback handled it without guessing.
  - **Status words read plausibly:** Status 1 `0x0800`, Status 2 `0x8000`, Status 3 `0x0000`, Totalizer **Enabled**. The third word is present, so the 3-word read at 4024 is *answered* (the 2-word retry was not needed) — **but that third word was a phantom: on this map register 4027 is undocumented. FIXED, see below — the status page now reads `not in map`.** These are raw flags; no health verdict is implied.
  - **But every process value reads ZERO and every unit is UNKNOWN:** flow `0` (raw words `0000 0000`), temperature `0` (raw words `0000 0000`), total `0` — all shown as "units ?". The meter returns valid, CRC-correct responses whose payload is all zeros, and the units register returns a code the firmware does not recognise, so units are correctly left unknown rather than guessed.
  - **Confirmed by the user at the meter (2026-11-04): it IS an ST80, and its own display reads zero for BOTH temperature and flow.** So the ST80 profile is the right profile for this unit, and the controller is reporting what the meter reports — the zeros are not a decode failure. The firmware is not misreading the meter.
  - **But zero matching zero is NOT proof of the register map.** A correct register that happens to hold 0 and a wrong register in a zero-filled block look identical from here. The flow/temperature/total decode (addresses, IEEE binary32/64, word order) therefore remains **unproven** — it can only be confirmed against a **non-zero** reading. Until this meter (or another) is actually sensing, that check cannot be done.
  - **CAUSE OF THE ZEROS, from the user (2026-11-04): this is a DEMO unit with NO PROBE CONNECTED, so it has flow and temperature faults.** That fully explains the zeros, and it retires the earlier guess here (“probably faulted … or in a standby/setup state”), which treated a known configuration as a mystery. Nothing is wrong with the meter or the firmware: with no sensor element there is nothing to measure, the meter reports zero on its own display and over Modbus, and the controller faithfully relays that.
  - **The status flags corroborate it, but are NOT decoded in the firmware and should not be.** Every plausible reading of the pair (`0x0800` / `0x8000`) lands on a sensor / front-end fault. Taken as one 32-bit field it gives bit 27 `SENSOR_ADC_BELOW_MIN_FAULT` (status #1 high) or bit 31 `SENSOR_UNDER_MIN_TEMPERATURE_FAULT` plus bit 11 `FE Board Temperature Out of Limits` (status #1 low); taken as two 16-bit fields, status #1 bit 11 is again the FE temperature fault. All of those are exactly what a missing probe looks like. **But this is a hypothesis, not a decode:** those bit numbers come from **Table 8, which is the NAMUR fatal-fault trigger list**, and the manual never says the Modbus status codes share that numbering or form a 32-bit field. So the firmware keeps showing raw flags with no health verdict, which remains the right call.
  - **Validating the process-value decode now has a clear precondition: a meter with a probe fitted and sensing.** It is not a matter of polling this unit longer or differently — this unit cannot produce a non-zero reading at all. Either fit a probe to it or use a live meter; until then flow/temperature/total (addresses, IEEE binary32/64, word order) stay **unproven**, and that is a limitation of the available hardware, not an open bug.
  - **Tried to validate the float decode WITHOUT a probe, by switching the meter to Celsius (2026-11-04). It did not work, and the attempt is worth recording so nobody repeats it blind.** The idea: the meter sits at 0.0 °F, which is −17.78 °C, so flipping the temperature scale should make the SAME physical state produce a NON-ZERO register value — the one thing an all-zeros meter cannot otherwise give. Predicted beforehand: temp `-17.78`, raw words **`0xC18E 0x38E4`**, unit code **71 -> 66**. **Result: no change.** The bus still reports unit code 71 and words `0000 0000`. The configurator setting did not reach the Modbus engineering-units register (not committed, display-only, or blocked while the FE is faulted — not determined).
    - **Worth keeping from it: the predicted failure modes.** A reversed word order would have decoded as **0.000109**, which DISPLAYS AS 0; byte-swapped words as -4.8e-30. So every all-zeros reading taken so far is equally consistent with a word-order bug — **the zeros cannot clear the decode, only a non-zero value can.** That is the precise reason the decode stays unproven.
  - **Confirmed by the user from the FCI configurator (2026-11-04): connected to the ST80 it shows the same state — just FE errors from the uninstalled probe.** Independent agreement between the configurator, the meter's own display and our Modbus readings.
  - **The Modbus status codes have NO published bit map, now established by elimination rather than caution.** Three candidate tables were checked and all three ruled out:
    - **Table 8** is the NAMUR fatal-fault TRIGGER list, not a register layout.
    - **Table 33** (Detailed CORE Fault Register, 6 bytes) is read with the **CORE `2V` serial command**, not Modbus.
    - **Table 32** (Basic CORE Fault Register, 4 bytes, CORE `CY` command) is 32 bits like our two status words, so it looked like the match — **but it is contradicted by the data.** Its bits 8-15 are all “FCI Reserved (Not Used)”, yet our words set bits in that range; and `FE_01_FAULT` is **bit 0**, which is **CLEAR** in our reading even though the configurator confirms the FE *is* faulted. Mapping our `0x0800`/`0x8000` onto Table 32 would have reported “Process Alarm #2 Tripped” — confidently wrong. **Do not decode the status words from these tables.**
  - **Tooling note: FCI makes an `FES-200` flow element simulator** (manual p.~4095 of the text extract) that stands in for the probe. That, or a meter with a probe fitted, is what the process-value validation needs.
  - **CORRECTION (2026-11-04, later): the units DO decode. The earlier "units do not decode" reading was wrong.** A raw unit-code readout was added to the diagnostics page, and on the real meter it shows **70 71 999** (flow / temperature / total). With live polling on, the screens read **Flow SFPS**, **Temp 0 deg F**, **Total 0 unit #999**. So flow code 70 and temperature code 71 are both recognised and applied.
  - **What actually caused the "units ?":** `mbUnit()` gates on `mbFresh(MB_UNITS)`, which requires the units sample to be under 10 s old. While polling is paused — which is how the first bench run was inspected — the units go stale and every screen falls back to "units ?". That is the designed safety behaviour (unverified or stale units are never applied), not a decode failure. **Judge units only with LIVE polling on, or within 10 s of a read.**
  - **Code 999 chased down (2026-11-04) against FCI's published tables: it is NOT a unit code, and the register we read it from is the right one.**
    - Source: **ST100 Series Modbus Operation Manual 06EN003406a** (fluidcomponents.com), Process Data Table 1 and the engineering-units tables, cross-checked against the MT100 Table 17 codes. FCI's **Totalizer Units** table has exactly six codes: **168 NL, 173 kg, 180 lb, 190 NCF, 194 NCM, 199 tonnes**. The entire engineering-units space is 65-199 (plus 1-11 for pressure). **999 is nowhere in it.**
    - **The addressing is confirmed correct, and "wire = register number - 1" holds consistently.** FCI lists FLOW ENG UNITS at register **4020**, TEMP at **4021**, TOTALIZER at **4022**; we read wire 4019 for 3 words, which is exactly those three, in that order. Likewise flow regs 4101-4102 = wire 4100, temperature 4103-4104 = wire 4102, totalizer 4105-4108 = wire 4104, status #1/#2 at 4025/4026 = wire 4024. Every address the firmware uses lines up one-for-one.
    - **Empirically confirmed on this ST80:** word 0 = 70 = SFPS (a velocity flow unit) and word 1 = 71 = degrees Fahrenheit, both landing exactly where FCI says flow and temperature units live. So word 2 really is the TOTALIZER units code, and its value really is 999.
    - **Conclusion: 999 is the meter's own unset / not-configured value for the totalizer unit**, not a unit we are failing to decode. It fits a meter that is not sensing, reads 0 everywhere and has no configured totalizer. The firmware shows `unit #999` rather than guessing, which is right. To confirm, set a totalizer unit on the meter (or read its configurator): the code should then become one of the six above. **Do not add 999 to the units table.**
    - **CORRECTION to the "address-family seam" note above: it is not a seam and not a bug.** Registers 4100/4102/4104/4117 and 4019/4024 are all the SAME standard FCI map; the firmware is not mixing two families. The primaries 4119/4124 are the ST80 Table 24 variants that this meter simply does not implement. The old `ST80_Modbus_Trial.zip` README's "register 4100 = PDU 4099" used a different register base and does not match the published map; the current firmware is the consistent one.
  - **RETRACTED: the "unit table discrepancies" reported earlier were a FALSE ALARM, and the tables are correct.** They were compared against the ST100/MT100 tables, which are the wrong reference. The ST80 Rev E manual was then fetched and **Table 22 machine-compared against `mbFlowUnit` / `mbTotalUnit`: every numeric code matches.** Nothing was changed, and nothing should be.
    - **ST80 Table 22 really does differ from the ST100's**, which is what caused the false alarm: `86-89` are **NMPS/NMPM/NMPH/NMPD** on the ST80 but SMPS/SMPM/SMPH/SMPD on the ST100; totalizer `190` is **SCF** (Standard Cubic Feet) on the ST80 but NCF on the ST100; tonnes are **246/77/78/79** on the ST80 but 99-102 on the ST100. The firmware had the ST80 values right all along. A warning block now sits above the tables in `app_rs485.cpp` so nobody "fixes" them from the wrong manual later.
    - **`78` and `79` are now shown as BOTH meanings (2026-11-04): `NCMH|MT/H` and `NCMM|MT/D`.** Table 22 lists each **twice** — 78 = NCMH *and* MT/H, 79 = NCMM *and* MT/D — and **no Modbus register reports which flow type is selected** (checked: neither Table 20 nor Table 24 has a volumetric/mass/velocity entry), so the meaning genuinely cannot be resolved from the bus. Showing both adds the information without ever asserting a single wrong unit: calling tonnes/hour "normal cubic metres per hour" would be wrong by orders of magnitude *and* in the wrong dimension. The reading itself is exact either way. Truly unknown codes (e.g. 999) still show numerically. Tests assert both strings, and a screenshot check confirms `Flow  NCMM|MT/D` fits the header without clipping.
    - Table 22 prints code `87` as "NMPS", plainly a typo in the 86-89 run (86 NMPS, 88 NMPH, 89 NMPD); the firmware uses NMPM. Remaining differences are naming style only (`lb/min` vs the manual's `LBPM`).
  - **Also confirmed from ST80 Table 20/21 (same fetch): the whole address convention is right, including the one that could have been dangerous.** Table 20 matches the ST100 map exactly (flow 4101-4102, temp 4103-4104, totalizer 4105-4108, units 4020/4021/4022, status 4025/4026). Table 21 shows **4117 = Totalizer Reset, WRITE ONLY** and **4118 = Totalizer Start/Stop, read/write**. Under `wire = register - 1` the firmware's wire 4117 reads register **4118**, the read/write one — correct, and it never writes, so the reset register is never touched. Pressure is confirmed ST100A-only.
  - Manual kept out of the repo (vendor document): `FC_ST80_SeriesCompleteManual-06EN003490e.pdf` from assets.dwyeromega.com, Table 20 p72, Table 21 p73, Table 22 p75.
  - **The “address-family seam” concern is now largely dissolved, and its old reasoning was wrong.** `mbAlternateMap` still switches only MB_UNITS (4119/4019) and MB_STATUS (4124/4024), while flow 4100, temperature 4102, total 4104 and totalizer-enabled 4117 have no alternate, so when the fallback fires the firmware does mix the 40xx and 41xx families. **But the earlier claim that “both families give some real data and some zeros” was based on two mistakes:** 4019 was recorded as returning zeros when it actually returns the real unit codes 70/71/999 (that was the staleness bug), and the 41xx process-value zeros are now explained by the missing probe. Corrected, **every address the firmware uses returned real data wherever real data physically exists** — so there is no longer any evidence pointing at a wrong map. Still do not “fix” it by guessing; a sensing meter would confirm it outright.
  - **Real defect found in the manual check and FIXED on hardware (2026-11-04): the third status word was a phantom on the alternate map.** Table 20 defines exactly TWO status registers — `Device (Sensor 1) Status Code #1` at **4025** and `#2` at **4026** — whereas Table 24 defines three (4124/4125/4126). The firmware asked for 3 words on both maps, dropping to 2 only after an illegal-address exception, and **this meter answers the 3-word read at wire 4024 without any exception**, so undocumented register **4027** was read and its `0x0000` displayed as “Status 3”. Harmless to the meter (read-only, FC03) but it dressed an undefined register as meter data.
    - **Fix:** the word count now follows the MAP, not the exception — `mbCountFor(MB_STATUS)` returns 2 whenever `mbAlternateMap` is set. The 3-to-2 exception fallback is kept for the Table 24 map, where three words really do exist. `mbCount()` now delegates to `mbCountFor()` so there is one source of truth, and the status page distinguishes **`not in map`** (this map has no such register) from `--` (no value yet).
    - **The test proves it rather than assuming it:** the fake bus now asserts that a request to wire 4024 asks for **exactly 2** words, and the scenario checks `!mbStatusTwo && mbCount()==2` so the count demonstrably comes from the map and not from an exception; a second scenario re-enters the page (which clears the sticky map flags) and confirms the Table 24 map still falls back 3->2 on an exception. **Verified by reintroducing the bug: the suite aborts on the transport guard.**
    - **Confirmed on the real meter (2026-11-04):** status page reads Status 1 `0x0800`, Status 2 `0x8000`, Status 3 **`not in map`**, Totalizer Enabled, LIVE; diagnostics 4019/4024, unit codes 70 71 999, **0 CRC errors** over 151 requests. Build RAM 36,756 B, Flash 223,908 B (+136 B).
  - **Added 2026-11-04 and it earned its keep:** the diagnostics page now carries a **Unit codes F/T/Tot** row showing the raw units reply, captured *before* the code is judged (the unrecognised-map path returned early, so the words never reached `mbSamples`; they are kept in a separate `mbUnitRaw` that is diagnostic only and can never label a value). White = accepted, orange = received but rejected, `--` = none. This is what revealed that the units were stale rather than undecodable. The three error counters were merged into one `Err / t-out / CRC` row to make space. Build cost: +8 B RAM, +224 B flash. Tool: `jlink_dbg.py both` now takes a duration (`both6000`), because the Generator swallows EV_SELECT and needs a 5 s developer hold (`main.cpp`) — the old 1.5 s `both` could never leave it, which is the real reason it was called "flaky".
  - Screens checked on hardware: overview, flow, temperature, totalizer, meter status, communications diagnostics. Navigation, pause and the stale marking ("Last good / 48s ago", values greyed, "(old)") all behaved as designed.
- **ST100:** 06EN003406 Rev A documents the same RTU/ASCII protocol and FC03/04 reads, but different units and model-specific status. This build is an **ST80 profile only**, not a bench-validated ST100 one. Pressure is not polled (ST100A-only per the unit table).
- Notes: `RS485/ST80-readout.txt` (register map and reasoning), `RS485/README.txt` (the diagnostics side and its bench checks). Code: `src/app_rs485.cpp`, `src/rs485_rx.*`.

## Powering the board from the meter's RJ11 5 V: the DISPLAY is the load (user test, 2026-10-21)
- With the display unplugged from J7 the meter's service-port 5 V can power the rest of the board; with the display fitted its backlight (J7 pin 8, tied to 3.3 V) overloads the pin, the meter's display fades and the meter restarts. Not measured in mA (my estimate: backlight 40-100 mA of roughly 100-150 mA total), the conclusion is the user's observation.
- **Options if meter power is wanted:** (1) a series resistor or a transistor on the backlight (J7 pin 8) to cut it to about 15-20 mA, or PWM dimming (rev B: a backlight control transistor from a spare GPIO); (2) run the CPU slower and keep the LED and buzzer quiet in a power-saver mode; (3) a soft-start so plugging in does not surge. **DECISION (user, 2026-10-21): keep this display and do NOT power the board from the meter.** Power it from the 24 V adapter or USB; in the field a small USB power bank in the carrying case does it (the board takes 5 V on USB). Keep J5.2 empty (red and blue shorted at the RJ11 socket only).

## ST51 UI pass, finished for now (2026-10-22)
- **Dialog style (FC88 spirit), all committed locally (last `48aa154`), flashed and checked on a real ST75 (serial 650633):** every screen shows the meter's own text first, then short highlighted choices with the safe default. Y/N questions read `Change?  (Y) (N) (ESC)` with (N) highlighted (V has no ESC: the meter and the FC88 ignore it there; answer N through its 7 questions to leave). "Enter to continue" pages show `(Continue) (ESC)`. Short menus (E/M, round/rectangular duct) show the meter's text over the choices; long lists (units) keep the scrolling menu. The V "Enter 2 to make the selection" pick screen is a Y/N too.
- **Passwords:** choosing Z, F or S sends 639, K or Y sends 357, with no password list (W's is unknown and keeps the list). K opens straight on `BreakPt`. The value entry screen shows the current value first (`KFactor2: 5.0000`, `New value:`).
- **Fixes found on the real meter:** the connect step no longer mistakes the E/M question for the ST51A mode menu; a short numeric reply after an exact echo is kept (units code 11 = NMPS); the live-flow parser accepts flow+temp without a total; the dump steps through `USER Area / Change it?`; units 11 is named NMPS, other codes show as `unit <n>`.
- **Meter 650633 facts:** baseline SCFM, line size 1.049, 4 mA 0.0, 20 mA 100.0, K factors 0, 2, 0, 0 (all restored after the tests). Here a units change converts the 20 mA point (SCFM to GPM = x7.48052), and ending K does not reset Z; the demo 650634 zeroed the 20 mA point and K reset Z. The full K prompts, the K factors and the Z restore test are in the memory note `st51-second-meter-650633`.
- **Not done / open:** stuck-meter recovery without a power cycle (a half-finished dialog leaves the meter answering `ESC 04 @@@`; ESC at a password prompt leaves it silent); how the meter's ESC behaves on the other screens (untested); Z screens for rectangular duct and the other units; W's password; the mode-menu path for HART/Modbus meters; an RJ12 coupon result is in `rj12-coupon-result`. The RTD question at the end of K (`RTD_SLP_385 is ON, turn OFF ?`) is answered (N) and untested for Yes.

## WHERE WE LEFT OFF (2026-10-21, end of session)
- **Goal in progress: entering and getting calibration factors (coefficients) with the controller.** Everything below is written up in the sections that follow; all work is committed locally (last commit `4337a52`), nothing pushed. The board runs the NORMAL firmware (verified against the build; the raw-command development hook is not in it).
- **Done:** FCI's procedure and the demo meter's data sheet read (K menu, command line, Z menu; "New Parameters" sheet = the standard file); K menu prompts recorded; command-line write syntax proven (plain `WMN 13.9`, persists, save = `WS2` then `357`); read-only Calibration data screen; saved dumps ring + PC fetch web page; CSV in the page's layout.
- **Key facts for the loader:** ending the K menu RESETS the Z settings (units, line size, Cmin/Cmax, flow factor), so order is snapshot Z, K, command line, Z LAST; typed numbers read back with a last-digit difference (compare with ~1e-6 tolerance); ENTER means No at `...?>` questions; passwords 357 or 639.
- **Next steps:** (1) test a K *Yes + value* write on the demo meter (one coefficient) and restore; (2) decide how the new parameters get to the controller (paste the New Parameters text in the fetch web page, parse by pattern) and the confirmation screen on the controller; (3) build the loader as a sequence runner with snapshot, read-back, restore; (4) then the "get" side: read the current coefficients out (the Calibration data screen already does, add them to the web page / CSV).
- **Demo meter 650634 state:** customer (Z) settings at defaults (SCFM, line size 5, 4-20 mA 0.7..8.1) after the K walk, left on purpose; minflow restored to 13.884269; its own segment 1 coefficients differ from its data sheet.
- **Other open items:** RJ11 socket soldering and recheck, BT1 RTC cell not fitted, ST51A test of the HART/Modbus leave feature, W Totalizer password unknown, filament and enclosure work, display tearing (rev B TE pin), splash "compiled" stamp stale, repo is public: passwords 357/639 and a demo serial are in committed files (decide before any push).

## RJ12 mount redone: the wall goes into the jack's groove (2026-10-23)
The cradle design failed on the coupon, so it was removed from `build_handheld.py` and rebuilt panel-mount style around the jack's real groove
(Kobiconn 623K6): the groove runs all round the jack, so the end wall gets a pad 4.0 mm thick (the groove is 4.2) and a slot 12.24 + 2 x 0.15 wide
(the jack's width at the bottom of the groove); the front of the jack stands about 6.85 mm out of the wall. Measured by the user: groove 4.2 mm wide, 12.24 mm
across at its floor, 6.75 mm from the front face (taken as the NEAR edge), nose 12.4 x 11.6, body 14.7 wide. GUESSES to measure and tune in the sheet:
`RJ_GROOVE_FLOOR_H` 11.4 (jack height at the groove floor), `RJ_NOSE_LEN` 3.0, `RJ_BACK_LEN` 5.5, body height 12.0. All in the RJ_ rows of the Parameters sheet.
**Update, same day:** the user placed the jack flush with the end wall (face not standing out), nose 13.0 x 10.6, body 14.6, FACE 2.5. The script now has `RJ_FACE_OUT` (0 = flush, 6.85 = the wall-pad version). Flush mode builds a collar block in each half behind the wall with the jack's profile cut in (nose opening, ridge pocket, 4.0 mm tongue in the groove); wall slot 13.30 x 10.90. Back half grips the whole groove, front half about 51% (display rails limit it). Also 2026-10-23: lip now cut exactly to the collar outline (sliver gap closed, unconfirmed against the user's screenshot), and triangle fins (GUSSET_ON/L/H/T = 1/5/7/1.2) added at the base of all six screw bosses (20 fins, back half from the floor, front half from the face, trimmed clear of amplifier/battery/display). Scratch build clean. Coupon export NOT yet re-run: the user wants it when the case work is done.
Scratch build clean (no interference). `export_handheld.py` still writes the RJ12 coupon halves around the jack: reprint those to test before the whole case.

## RJ12 coupon (2026-10-20)
- `export_handheld.py` now also writes `FCI-Handheld-RJ12_coupon_front.step` and `_back.step`: a slice of both shells around the jack (33 x 25 mm, front 19.5 mm tall, back 16.5 mm), cut from the finished model, so it follows the measured RJ12 numbers (face 12.4 x 11.6, body 14.7 wide, 14.14 deep, fit 0.15) and the 3.25 mm face. The main STEP exports in the folder are still the Oct 12 ones: re-run the macro before printing the case. A headless scratch run of the whole export was clean (0 bad faces).

## Command-line WRITE syntax proven on the demo ST75 (2026-10-21)
- **Method:** a development-only build (`-DFCI_DEV`: "CLI <command>" over USB, semicolons chain commands in one session; NOT in the normal firmware, checked) and `tools/fci_fetch_client.py cli "..."`. The session code (`Session::cliCommand`, Y + 357 + commands + back to the menu) stays in the normal firmware for the future loader.
- **Reads** (`RMN RMX RDM RDX`) give `<value> | Enter Cmd:` (SFPS for the flows): 13.884269, 333.22250, 40.880001, 98.150001, equal to the dump's Minflow, Maxflow, dR Min, dR Max.
- **Write = plain text, no quote character:** `WMN 13.9` replied `0` (status), then `RMN` read 13.899999. The "shift" in FCI's procedure is just the FC88 keypad's shift for digits. A spaced `WS 2` and nonsense commands give `... not legal`. After a write the meter stays at `Enter Cmd:` (the procedure says it leaves the CLI; it did not here).
- **A CLI write persists by itself:** after a real meter power cycle minflow still read 13.899999 (the user power-cycled the meter).
- **Save = `WS2` then the password:** `WS2` answers `Enter Password #`; sending `357` returns to `Enter Cmd:` with no error. Not needed for persistence (see above) but the procedure lists it, so a loader should send `WS2;357` after its writes.
- **Number quirk:** the meter's parser and printer differ in the last digit: typed 13.884269 reads back 13.884268, typed 13.88427 reads back 13.884269. Read-back checks must allow about 1e-6 relative.
- **Restored:** minflow back to 13.884269 and saved; RMN, RMX, RDM, RDX equal the baseline.
- **Loader recipe so far:** snapshot the Z settings; K menu (Y + value for BreakPt, DeltaR min/max, coeff1/2[1..5]; No for the rest; ENTER at the RTD question); CLI `WMN <min>` `WMX <max>` (SFPS) then `WS2;357`; then the Z menu LAST (units, line size, full scale, zero). Not built yet.

## K menu walked on the demo ST75, No only (2026-10-21): REAL PROMPTS and a side effect
- **Access:** More commands > **K Cal parameters** (new; a confirmation screen with the warning below comes first). Password **357 accepted** (the sheet says 357 or 639).
- **Prompts in order, with the demo meter's values (all `... Change? (Y/N)`, answered No):** BreakPt 60.950000; CalRef 1082.2500; Tcslp 0.0007493; Tcslp0 -0.034787; Tcslp2 0.0000000; Density 0.0723999; DeltaR min 40.880001; DeltaR max 98.150001; coeff1[1..5] 3.8881998, -17.30499, 3171.0639, -266016.4, 84219.945; coeff2[1..5] 25.992750, -178.4270, 47401.000, -5680772., 2576032.0; then `RTD_SLP_385 is ON, turn OFF ?>` (no "Y/N" text; **ENTER = No**, RTD_SLP_385 stayed ON in the dump; the procedure presses N). This is exactly the order in FCI's procedure; `coeff1[k]` = segment 1 = the controller's C1[k], `coeff2[k]` = segment 2 = C2[k] (confirms the mapping).
- **SIDE EFFECT: ending the K menu resets the meter's Z (flow units) settings to defaults, even with every answer No.** Before: NMPS, line size 26.644598 (via NCMM duct), Cmin 0, Cmax 0, Flow Factor 0.3048, temp range -17.77777..65.555557. After: SCFM, line size 5.0000000, 4 mA 0.7, 20 mA 8.1000004, Flow Factor 8.1812305, Cmintemp 0.7. The V settings (output mode, NAMUR, pulse, ...) were NOT touched. This is why FCI's procedure runs K first, the command line second and the Z menu LAST. **The demo meter was left in this default state** (user may want to restore: Z, 639, M, 7 (NCMM), R, Yes at Diameter 26.644598, ..., then Z again with units 11 NMPS; or leave it).
- **Loader consequence:** snapshot the customer config (units, line size, Cmin/Cmax, flow factor, temps) BEFORE touching K, run K (Y + value for the sheet's fields, N for the rest), then the command-line writes, then ALWAYS the Z menu to set the sheet's units, line size, full scale and zero. A new warning screen now precedes the K menu.
- **Controller changes:** K added to More commands with a warning confirmation (Go back is the default); the `... turn OFF ?>` question is a Yes/No screen (ENTER = No), parser test added.

## FCI procedure for new coefficients / range change, and the data sheet of the demo meter (read 2026-10-21)
- **Sources (kept in the user's Downloads, NOT copied here: customer data):** `cal-factor-procedure.pdf` ("Model ST50/75/OEM03 Range Change & New Coefficient Entry Procedure for Version 2.xx EPROM", written for non-factory personnel with an FC88) and `650634.pdf` (the Delta R Data Sheet of the demo ST75 650634, "Cal2 saved 23-May-2018", Eprom 6.04, C#C090069, which match the meter's S/W version and shop order).
- **The "standard file" given to the customer is the factory "New Parameters" sheet** (the procedure's last page is a sample for another serial): Curve fit 2 (two-segment polynomial) coefficients C1..C5 for segment 1 and segment 2, dR-max, dR-min, BRK PT / Xover; Max-flow and Min-flow in SFPS; Units, Line size, Customer full scale Cmaxflow, Zero/Cminflow. It states "PASSCODE: 357 or 639".
- **The procedure has three parts:** (1) **K menu** (password 357 or 639), prompts in order: `BrkPT` Y + value; `Cal Ref`, `TCSLP`, `TCSLP0`, `TCSLP2`, `Density` N; `DeltaR min` Y + value; `DeltaR max` Y + value; `coeff1[1]` ... segment 1 coefficients #1-#5 Y + value each, then segment 2 #1-#5; a possible `RTD_SLP_385 is on, turn off?` -> N; then T. (2) **Command line** (Y, 357): `RDM/WDM` dR min, `RDX/WDX` dR max, `RMN/WMN` minflow, `RMX/WMX` maxflow (values in SFPS), `WS"2"` = save all CLI data; format `WMN <space><shift>x.x<shift>` (the FC88 shift key, probably a quote character: UNVERIFIED); **the meter leaves the CLI after each complete write command**, so Y and the password must be repeated per command; read back with the R command. (3) **Z menu** for units, line size, customer full scale and zero (our Z screens already follow it; remember that picking units zeroes the 20 mA point on this meter).
- **Mapping confirmed against the sheet:** the meter's `*C1[k]` is segment 1 coefficient k and `*C2[k]` is segment 2 coefficient k (the sheet writes C_k(segment)). The demo meter's C2[1..5] (25.992750, -178.4270, 47401.000, -5680772., 2576032.0) match the sheet's segment 2 within entry rounding. Min flow 13.884269 vs 13.88429 and max flow 333.2225 vs 333.2229 SFPS agree; Cal Ref 1082.25, TCSLP, TCSLP0 agree.
- **Differences on the demo meter vs its own sheet:** segment 1 (meter C1[1..5] 3.888, -17.30, 3171.06, -266016, 84219.9 vs sheet 0.51292, 0.40387, -281.17, 30346.05, -10327.92) is completely different; density 0.0723999 vs 0.0724882, dR max 98.150001 vs 98.15358, dR min 40.880001 vs 40.87776, Xover 60.95 vs 60.952. So this demo unit does not carry its own sheet's calibration (it is not trustworthy, as the user said).
- **What it means for the loader:** the existing dialog engine already handles every prompt type in the K menu (Y/N, then a `#` value) like F and V; the loader is mostly a sequence runner (answer Y + value for the fields on the sheet, N for the rest) plus CLI writes and the Z menu. Plan: (a) walk the K menu on the demo meter answering N only to record the real prompts (safe, like F); (b) prove the CLI write syntax on one field and restore it; (c) the web page takes the New Parameters text (paste from the PDF; its lines like `C1(1) 44.929672  C1(2) -0.6034796` parse by pattern), shows old vs new, the controller confirms on its screen, saves the current values, writes, reads back, can restore. K and the whole loader are not built yet.

## IDEA (user, 2026-10-21): load new calibration coefficients from a PC over the same USB link
- The fetch link (`fetch_proto`) and the web page could also carry a customer's NEW calibration factors to the meter: choose the standard calibration file in the page, the page shows old vs new (old read through the Calibration data screen's reads), sends the values to the controller, the controller asks for confirmation ON ITS OWN SCREEN (knob push; never from the web page alone), saves the current values first, writes one field at a time through the command line (Y, 357), reads each back, reports mismatches to the page, and can restore the old values.
- **Needed first:** the standard file's format (sample or layout) from the manual; the real WRITE mnemonics (the page's example `WC11` hints they differ from the read ones `RC1`, `R12`..): test one field on the demo ST75 and restore it; decide who may use it (factory-level data, password 357). Not started.

## Fetch the saved dumps from a PC over USB (2026-10-21, built, flashed, tested; real browser run still to do)
- **Protocol** (`src/fetch_proto.*`, text lines over the USB serial port; answered while the ST51 product or the product menu is on screen, not in FS10/Generator/RS-485/Service): `PING` -> `FCI-UC <fw> <date>`; `LIST` -> `LIST <n>`, then `<seq><TAB><serial><TAB><time><TAB><bytes>` per file newest first, then `END`; `GET <seq>` -> `FILE <seq> <bytes>`, exactly that many bytes of CSV, then `\r\nEND` (or `ERR no such file`). The port must be open on the PC (DTR) or nothing is sent.
- **Tested:** host test `tools/test_fetch_proto.cpp` (9 checks); on the real board over USB with `tools/fci_fetch_client.py` (`ping`, `list`, `get N [file]`, `getall`): 8 files listed, each 1650 bytes with correct framing, file #5 byte-identical to the CSV the controller pushed earlier, `GET 99` -> error.
- **Web page** `tools/fetch_saved_dumps.html` (copy in ~/Downloads): Web Serial, so Chrome or Edge on the desktop, no install: Connect (pick the port), the list of saved dumps, Save per file or Save all as `ST51_D-Menu_<serial>_<number>.csv`. Its whole flow (connect, ping, list, save one, save all, unsupported-browser message) was tested against a mock controller in the built-in browser; **confirmed by the user in Chrome with the real port (2026-10-21): it works.** While Chrome has the port connected, no other program (e.g. `fci_fetch_client.py`) can open it ("Resource busy"): close the tab first. The screen-by-screen answer test (which screens answer) was not run; the code runs the service at the top of the ST51 run loop and in the product menu.
- RAM: static use is now 34.5 KB (8 KB left over the frame buffer): keep an eye on it.
- **Product feature, documented in `docs/brochure-feature-inventory.md`** (ST51 section). **Possible improvements to the web page** (user, 2026-10-21): design not decided yet; ideas listed there (compare two dumps, preview, date-based file names). A USB-drive mode and loading customer calibration coefficients from the standard file are listed as planned.

## Saved dumps: flash ring named by serial number (2026-10-21, built, flashed, tested)
- **What:** every finished D dump is saved automatically in the chip's flash (no SD card needed) as a CSV named by the meter's serial number (entry `650634  #7  <time>`); More commands > **# Saved dumps** lists them newest first, push sends the highlighted file over USB (use `tools/save_st51_csv.command` on the Mac to catch it). The file sent from the store is byte-identical to the live CSV.
- **Ring:** 64 KB at 0x6C000-0x7C000 (`src/dump_store.*`); the linker script now stops the program at 0x6C000 (it uses about 187 KB of the 416 KB). Eight 8 KB blocks, a file is 5 pages (about 2.5 KB incl. header): **21 to 24 files kept**, when full the next block is erased and its oldest files go. A file's header page is written LAST, so a power failure mid-save leaves no half file and the earlier files intact; flipped bits are caught by a CRC. Host test `tools/test_dump_store.cpp` (60 saves, wrap, interrupted save, corrupted file): all pass. On the board: dumps #1-#7 saved, the numbering and files survived a firmware re-flash.
- **Not stored:** a dump that stopped early (note shown) is not saved. The time in a file is "clock not set" until BT1 (RTC battery, not fitted) or a manual clock set gives the board a time.
- **Warning:** a chip erase (e.g. the bootloader burn script on a blank board) wipes this ring and the settings; the normal firmware flash (0x4000 upward, to 0x32000) does not.
- **Also fixed:** a dump ended with a false "Stopped: meter stopped answering" when the meter's first live-flow group came more than 0.3 s after `ESC T` (the controller took the lone `ESC T` for silence). It now counts as the end of the dump; the simulator can delay the first group (`tDelayMs`) and the test fails without the fix.
- Still open: the saved CSVs have no way to be deleted from the controller (the ring simply overwrites), and there is no Mac-side "list or fetch without touching the controller" yet.

## CSV over USB tested (2026-10-21)
- **Works:** the board enumerates as `/dev/cu.usbmodem11301` ("FCI Universal Controller"); `tools/capture_csv.sh` records it (open the port first: the board sends only while a host has it open). D dump then "push = send CSV": 70 data rows, CRLF line endings, no stray NUL/ESC bytes, `Serial No.,650634`, ends at `Model#,0`.
- **Fixed:** the first two rows were junk (`D Menu...,USER Area Change it? >` and `USER Data,S/W Version: 6.04>`); the banner is now skipped and the first pair is read under its heading, so row 1 is `S/W Version,6.04` (simulator updated to the real banner shape). The clock line says `"clock not set"` instead of `2000-01-01 00:00:51`. The on-screen message no longer runs off the edge.
- **CORRECTION:** the ST75 D dump DOES contain C1[1..5] and C2[1..5] (and Breakpt); my earlier notes saying it did not were wrong (the RTT log I used had dropped those rows). They match the command-line reads in the Calibration data screen in the same order, so the RC1, R12-R15, RC2, R22-R25 mapping is confirmed. The "0 of 60 values differ" checks earlier did not cover those rows (the sweep did not write them; the later CLI read and this dump agree).
- **Clock:** BT1 (RTC backup battery) is not fitted on this board, so the DS3231 restarts from 2000-01-01 at every power-down. Fit a CR2032 (or set the clock each time in Service > I2C & clock).
- **Getting the file onto the Mac:** the CSV is NOT stored on the board; it is streamed over the USB serial port only at the moment of "push = send CSV", and only if a program on the Mac has the port open. `firmware/controller/tools/save_st51_csv.command` (double-click) listens, waits for the push, and saves `~/Downloads/ST51_D-Menu_<serial>_<date-time>.csv` (opens it unless NO_OPEN is set). The list stays in the controller's memory, so the push can be repeated while the dump screen is open. No USB-drive mode and no SD-card save exist yet.
- **Layout matched to the ST51 page's export (2026-10-21, flashed, captured over USB):** title line, `Exported`, `Source,Live instrument (9600 8N1)`, `Serial No.`, blank line, `Response,Label,Value`, then numbered rows (1..70), CRLF. The labels are the meter's own names, so they differ from the page's `table24Labels` where the ST75 words them differently; the exported time is ISO (`2026-10-21 14:03:05`) or `clock not set`, not the page's locale format.
- One run right after a flash showed "Stopped: meter stopped answering" at the end of the dump although all 70 values arrived; a rerun ended cleanly. Watch for it.

## J-Link tool left the buttons dead (2026-10-21, fixed)
- **Symptom:** the panel button (and the knob push and turn) did nothing; the Service > Inputs page never showed "down". **Cause: `tools/jlink_dbg.py`** set PA20/PA21 (encoder), PA27 (knob push) and PB11 (panel) to OUTPUTS to inject presses and never set them back, so the processor held the real buttons high. Port direction registers confirmed it (`DIR` PB11 set).
- **Fix:** every `jlink_dbg.py` run now ends with DIRCLR on those four pins. Verified: after the fix the panel pin sampled over the J-Link went down for the user's presses. After any older run, the board needed a reset (or this DIRCLR) to get its buttons back.
- **Confirmed by the user (2026-10-21): knob turn, knob push and panel button all work again.**
- Not a hardware fault: SW2 / R5 / C29 are fine. (The "Panel button during a read" fix below was still a real, separate bug.)

## Panel button during a read (2026-10-21, fixed, flashed)
- On Meter info (and the new Calibration data screen) the Panel button was ignored while the meter was still answering (a read takes a few seconds), so it looked dead. An early press is now remembered and acts as soon as the read ends; if the meter never finishes, after 6 s the read is aborted and the controller reconnects (ENTER leaves the command line). Checked in the preview (`st51_17b/17c`) and on the real board (Panel 0.2 s after opening Meter info returned to the menu).

## Calibration data screen (read only), tried on the demo ST75 (2026-10-21)
- **More commands > C Calibration data** reads the Cal Flow Data block of the Delta R Data Sheet through the command line (Y, 357, then read-only `R` + mnemonic, ENTER ENTER back). No write command exists in this screen.
- **Real ST75 650634 answers:** MinFlow (RMN) 13.884269, MaxFlow (RMX) 333.22250, Std. Dens. (RDN) 0.0723999, Breakpt (RBK) 60.950000: **all four equal the D dump values** (Minflow, Maxflow, Density, Breakpt), so those mnemonics are confirmed. C1[1..5] (RC1, R12..R15): 3.888199808, -17.304998400, 3171.06396484, -266016.40625, 84219.9453125. C2[1..5] (RC2, R22..R25): 25.992750144, -178.42700196, 47401.0000000, -5680772.0000, 2576032.00000. The C1/C2 values look like a real polynomial, but their mnemonic order (which of R12..R15 is which index) is NOT yet confirmed: compare with the meter's own Delta R Data Sheet. The ST75 D dump does not list the C1/C2 rows.
- Simulator and `tools/test_st51_session.cpp` (case 7b) cover the read with invented values; the preview shows it as `st51_19b/19c`.
- Next (needs the standard file format from the manual): load a customer's new coefficients from the SD card: show old/new, save the old values first, write one field at a time (`W` + mnemonic), read each back, flag mismatches. The page's `WC11` example suggests the write mnemonics may differ from the read ones: confirm on the meter before any write.

## Leave the meter in another comm mode (2026-10-21, built, flashed, NOT yet tried on an ST51A)
- **Ask:** when the meter is not in RS-232 (ST51A mode menu), the switch prompt now has four choices: switch saying it is in HART, in Modbus, not sure, or do not switch. The answer is remembered (`origMode`).
- **Exit:** after a switch, the panel button on the ST51 menu opens "Leave the meter in: Back to HART / Back to Modbus / Stay in RS-232" (the mode it came in is highlighted first; Panel cancels). The knob+panel hold still exits without asking. The controller sends ESC, ENTER, then `3` (HART) or `2` (Modbus) at the meter's mode menu; the meter then stops answering, which is expected ("Meter left in HART").
- **Any time:** More commands > "M  Meter mode" opens the same screen. Config (4) and Update Firmware (5) are never offered.
- **Simulator checks** (in `tools/host/render.cpp`, run by `preview.sh`): switch from HART, work, leave in HART -> the simulated meter ends silent (ok); More > Meter mode > Back to Modbus -> silent (ok).
- **Real ST75 (no mode menu):** More > Meter mode > Back to HART showed "No mode menu: this meter did not show a mode menu, so it was left as it is", and Meter info afterwards read the same values. Nothing changed on the meter.
- **Still unknown (needs an ST51A):** does RS-232 mode survive a meter power cycle; does the real mode menu accept `2` / `3` the way the simulator does.

## Power-cycle storage test: DONE (2026-10-21)
- Changed V Sample Period 2.000 -> 3.000 and F KFactor4 4.0 -> 4.5, the user power-cycled the demo meter (off 5 s), both values read back unchanged (**3.000 and 4.5000: settings survive a real power cycle**), then both were restored. Final D dump vs the pre-change baseline: 0 of 60 values differ.
- Capture tip: start `tools/st51_drive.sh` with `wait3500` before the first press so the RTT log is connected before the dump starts (without it the first rows are missed), and make sure the controller is at the ST51 main menu first (the panel button on that menu goes UP to the product menu).

## ST51 change-and-verify sweep, V / F / S / warm reset (2026-10-21)
- **Meter ends as found** (final D dump vs the baseline taken before any change: 0 of 60 values differ; 20 mA point still 0.0 from the first Z walk).
- **V Output config, every item changed, read back, restored:**
  - *Output mode:* answer Yes, then ENTER steps through the options, typing the shown number selects: 1 = #1 Flow / #2 Temp, 2 = Flow / Flow, 3 = Temp / Flow, 4 = Temp / Temp (wraps). Chose 3, stored.
  - *NAMUR:* 1 Off, 2 Low (probably 3 High, not seen). Chose 2, stored.
  - *Pulse out:* 1 Source Pulse / Sink Pulse, 2 Pulse / Alarm1, 3 Alarm0 / Pulse, 4 Alarm0 / Alarm1. Chose 2, stored.
  - *PFactor* 1000 -> 500, *Sample Period* 2.000 -> 3.000: Yes -> `#` -> typed number, stored.
  - *Source state / Sink state:* Yes (the `Y` key works on `Change to ...?`) toggles Low to High / High to Low; a `SWITCHpoint1: 0.0000000 NMPS / Change?` question follows only after the source change. Both stored.
- **F K-factor (639): K1..K4 changed to 1.5, 2.5, 3.5, 4.5, read back, restored to 0, 2, 3, 4.**
- **S Totalizer menu accepts 639** (`Totalizer Menu: ON / Change to OFF?`, ENTER = No): Yes -> OFF, read back OFF, Yes -> ON restored. W still refuses both 639 and 357.
- **Warm reset (More > N):** the meter goes silent for several seconds; ENTER after about 10 s gets it back. **All V settings survived the warm reset.** A warm reset is not a power cycle: survival across a full power loss still needs a check (change a value, power-cycle the meter, read it).
- **Controller changes this session:** the `#` entry prompt is recognised from the last line (a long prompt was cut before the `#`), "Enter N to make the selection#" is a pick screen (Select this one / Show the next one, the highlight starts on Show the next one), a meter found mid-dialog is resumed as "Meter dialog" instead of failing with "Unexpected reply", the live-flow Done screen offers only ENTER.
- Digit entry on the controller: hold the knob, DEL three times to clear "0.0", then pick digits (palette order SEND 0-9 . - DEL).

## ST51 change-and-verify sweep, first part (2026-10-21, while the user was away)
- **Meter ends as found, except the 20 mA point (still 0.0, zeroed earlier) .** Units NMPS (11), line size 26.644598, 4 mA 0.0.
- **Units are stored the moment they are picked** (Meter info showed NCMM although the Z flow was interrupted).
- **Volume units (tried NCMM = 7) add a duct question:** `R round duct or S rectangular>`, then (round) `Diameter: mm 26.644598 / Change? (Y/N)`. **Yes -> `Enter value: #` -> the value is stored at once**: typed 26.7, the meter printed `area: 559.90252` and Meter info then read line size 26.700001 (single precision). Restored by typing 26.644598 (`area: 557.58135`). The rest of the flow follows (`CMinflow` with the area shown, `Maximum flow: 3.41` for NCMM vs 101.57 for NMPS, `CMaxflow`, temps, percent of range).
- **ESC while the meter streams leaves it silent until a power cycle** (also ESC at a password prompt). Fixed in the app: the "Done: live flow again" screen offers only ENTER ("Back to meter menu"), Panel sends ENTER there, never ESC. **The meter is silent right now** (my last run pressed ESC before this fix): it needs a power cycle.
- Controller: the duct question is a menu; the ST51 menus start at the top on every entry (deterministic for automation).
- Not done: V, F, S changes; the warm-reset storage test; the other units (0-6, 8-10, 12) and the rectangular duct; Yes paths for CMinflow, CMaxflow, temps and percent of range.
- **Automation notes:** `tools/st51_drive.sh` records the RTT conversation during a J-Link run, but the log LOSES lines while the J-Link is injecting (a 639 echoed as 633, gaps), so verify storage from screenshots (Meter info, the question screens show the current values). The product and menus WRAP: `ccw5` on a 5-row menu does nothing, so use known moves. The product menu highlights the last product opened, so never leave through another product.

## ST51 deeper: V recorded, F/S/W need passwords (2026-10-21)
- **V (Output config) walked on the ST75, no password, all answered No (nothing changed):** `V Menu... Output Mode Selectd / 4-20mA #1: Flow / 4-20mA #2: Temp / Change? (Y/N)>`, then `NAMUR Mode Selected / NAMUR: Off / Change?`, `Pulse Out Selected / Source: Pulse / Sink: Pulse / Change?`, `PFactor: 1000. / Change?`, `Sample Period: 2.000 / Change?`, `Source state: Low to High / Change to High to Low?` and `Sink state: High to Low / Change to Low to High?` (these two without "Y/N", ENTER = No), then the live reading. ESC does NOT leave V: it moved on to the next item.
- **F (K-factor): password 639 works** (walked, all No): `KFactor1: 0.0000`, `KFactor2: 2.0000`, `KFactor3: 3.0000`, `KFactor4: 4.0000`, each `Change? (Y/N)`, then live flow. The demo meter's K factors 0, 2, 3, 4 look like placeholders.
- **W (Totalizer): neither 639 nor 357 works** (the meter drops to live flow, nothing changed). Its password is still unknown; S not tried yet (probably the same as W). Need the user's password list.
- **Backing out of a password prompt (ESC) left the meter silent**; a meter power cycle clears it. The "No answer" screen now says so (power OFF, 5 s, ON, Try again).
- **Fixed:** the reader only looked at the first 55 characters of a reply, so a long menu's "(Y/N)" was missed and V showed as plain text; the Yes/No screen now lists every line the meter printed (current setting included). The "Z finished" headline is now "Done: live flow again" (V ends the same way).
- Still to build: proper V/F/S/W screens (today they use the generic dialog, which already works), saving and comparing D dumps.

## Automated run-through over the J-Link (2026-10-21)
- `tools/jlink_dbg.py` now looks up its RAM addresses itself after every build (nm on the ELF, frame buffer pointer read from the board), so it no longer goes stale. Gestures: `both` (knob + panel held 1.5 s) opens the product menu but was flaky from some screens (RS-485 tester, ST51 live flow): leave the screen with `panel` first, check with a `shot`.
- Walked on the real board: product menu, FS10 monitor (no FS10: "No 24 V", USB BRIDGE), Generator (fork 1 of 9, 174 Hz, volume 2 %, off), RS-485 tester (idle, 9600 8N1), Service menu and its pages (Inputs, LEDs & buzzer, Serial ports, I2C & clock, 4-20 mA calibration). No crashes or resets.
- **Fixed:** on the LEDs & buzzer and Serial ports pages the title, hint line and clock were drawn at 2-3x size, because `ftext()` never set the text size back to 1 after big built-in text. Reset in `ftext`, `status` and `info` (`ui.cpp`).
- Left: on those two pages some built-in-font hint lines run past the right edge (cut off); the J-Link RS-485 run changed the tester's baud and format on screen to 4800 8E1 (listen only; reset it in the tester if it is saved).
- Random reboots of 2026-10-16: caused by the J-Link being attached (user), closed.
- **Generator walked (real board):** forks 174, 285, 396 (UT), 528 (MI), 963 Hz checked on screen, titles only on some forks (the rest are placeholders). Tone played at 2 % volume: one push starts it (green, ON), the next push enters volume adjust (orange, still playing, hint "Push: stop"), a third push stops it. Worth a look: the middle push is easy to mistake for stop.
- **RS-485 tester walked:** baud turns through 4800, 9600, 19200, 38400, 45450, 57600, 93750 (more beyond); push moves BAUD -> FORMAT; format cycles 8E1, 8O1, 8N1 (clockwise). Left at 9600 8N1. No traffic to test (no bus attached).

## ST51 / ST75 on the real meter: Z flow recorded, screens fixed (2026-10-21)
- **Meter used:** an ST75, serial 650634, a DEMO unit (do not trust its values). Meter info and the D dump work on it (71 values; the old simulator list had 104 from another meter). Its K factors read 0, 2, 3, 4 (placeholder-looking); compare the CSV against the DR sheet.
- **Passwords:** the command line (Y) takes **357**; Z takes **639** (357 is refused and the meter drops to live flow). The password screen is now a pick-list (639 Z, 357 Y, "Type another code") with the right one first; other commands' passwords (S, W, ...) are still unknown.
- **The real Z flow** (recorded, `Z` then 639): warning "Changing Units resets Totalizer and Rollover", about 4 s later `E for English / M for Metric >`; then a units list (English `0=SFPS 1=SCFM 2=SCFH 3=LB/H 4=GPM`, metric `5=SMPS 6=NCMH 7=NCMM 8=KG/H 9=LPM 10=SCMH 11=NMPS,12=SCMM`, a lone `#` asks for the number); then `CMinflow: x Change? (Y/N)`, `Maximum flow: 101.57 / Enter to continue`, `CMaxflow`, `CMintemp (C)`, `CMaxtemp (C)` (each Y/N), `Percent of Range is: OFF  Change to ON?>` (ENTER alone = No; the Yes key is unverified), then the live reading, one ENTER back to `menu: >`. The meter takes a letter or number plus ENTER.
- **WARNING, seen on the demo unit:** picking a units entry (even the same NMPS) **zeroed the 20 mA point** (CMaxflow 2.4909172 -> 0.0) although every later answer was No. Check Meter info after any Z run. Not restored yet (user decides); to restore: Z, 639, M, 11, No, ENTER, Yes at CMaxflow, enter 2.4909172.
- **Controller fixes:** `E for English` style and comma-separated option lists (`11=NMPS,12=SCMM`), lone `#` = number prompt, `Change to ...?>` yes/no with ENTER = No, a reply that continues after a pause (the 4 s E/M question: the session listens 8 s after a dialog reply), live reading after Z shown as "Z finished", stuck-meter screen. Found by the preview: menu key storage was 3 bytes, a 3-digit password sent as `639357`; now 8.
- **Simulator** (`st51_meter_model.*`) now plays the real Z flow including the delay and the Cmax zeroing; the Yes paths (lone `#`, then the number) are still invented. Host tests and `tools/host/preview.sh` (screens `st51_05..16`) updated.
- **Tools:** `tools/jlink_dbg.py` drives the board over the J-Link (knob and panel presses, screenshots from RAM); its two RAM addresses (`FB`, `ENCQ`) are updated for the 2026-10-21 build, look them up again after changing the firmware. It and `tools/fs10_log.sh` both need the J-Link: only one at a time. If `fs10_log.sh` says "There already is an active connection", kill any `JLinkExe`, wait about 10 s and start it again; start it AFTER the board has booted into the product.
- Display tearing and the flash order are in the section below; an old FS10-era note "Z screens are still invented" no longer applies.

## ST51 wiring: FINAL for the enclosure RJ11 socket (2026-10-21)
- **The board must NOT be powered from the meter.** J5.2 is the VUSB net (Schottky-ORed into +5V_SYS), so the meter's blue wire fed the whole board and its 5 V pin could not carry it: the meter display faded and the meter power-cycled. Run the board from USB or the 24 V adapter. USB 5 V reads 4.6 V on the board rail (diode drop, fine; nothing needs a full 5 V).
- **The enclosure's RJ11 socket is wired:** yellow on J5.4 (T1OUT), green on J5.3 (R1IN), ground to J5.1, and **blue shorted to red** (in the socket, not connected to the board; J5.2 stays empty). Tested repeatedly with full restarts: nothing passes without the red-blue link, data passes the moment it exists. The meter's own 5 V (blue) enables its red input; no power comes from the board.
- This replaces the 2026-10-20 line below that said blue = board power and red "tied to 5 V": the data and ground wires are right, the power idea was wrong.
- A second cord (no blue wire) did not work without the link and was skipped; the FC88 works on it, so its adapter must drive the enable input itself (an RS-232 high, like DTR/RTS). If ever needed: tie that wire to +5 V or drive it from a spare MAX3232 output (rev B).
- **Display tearing (2026-10-21):** the blue cursor band in the diagnostics list tears when the knob spins. The ILI9341 module on J7 (9 pins: 3.3 V, GND, CS, RST, DC, MOSI, SCK, LED, MISO) has no TE (tearing-effect) pin, so the write cannot be synced to the panel scan. Tried a 24 MHz clock (reasoning: slower writes tear more, reverted) and a one-pass top-to-bottom flush with 24 bands per pass (slightly worse on the board, reverted). Left at 60 MHz, 8 bands. Rev B: a display module that brings TE out, wired to a GPIO.
- **Stuck-meter screen (2026-10-21, built, tests pass, not yet flashed):** a reply containing `@@@` (the meter's `ESC 04 @@@` after a half-finished dialog) now ends any operation as `C_STUCK` and shows "The meter is stuck: turn the meter's power OFF, wait 5 seconds, ON, push to try again" (any screen, plus a low beep). Host test case 13 in `tools/test_st51_session.cpp`; preview `st51_21_meter_stuck`. The real reply bytes are unrecorded: detection is just three `@` in a row.

## ST51 brought up on the real meter (2026-10-20)
- **It works.** Connect, T live flow and the V menu read all answered by a real ST51A. Wiring on this 6-wire cord, by wire, measured with the meter off (ohms to white): **white = GND (J5.1), blue = +5 V (J5.2, the meter powers the board), green = meter TX (J5.3 R1IN, idles -9 V), yellow = meter RX (J5.4 T1OUT, 5.8 kOhm to GND), red = a second 5.8 kOhm input that must be held at +5 V** (tie red to blue); black is not connected. With red floating or alone on J5.4 the meter never answers: a handshake/enable input, like a PC adapter's DTR/RTS. Colours differ from the 025859 drawing, so check any other cord with ohms.
- Board checks: TX +/-5.5 V correct, loopback J5.4-J5.3 echoes every byte, so the RS-232 path is good.
- **Fixed:** the live-flow parser needed flow, temp and total; the real T stream has only flow and temp (`ESC L0.000 NMPS`, `30.2 Degrees C`, no total), so the screen sat on "waiting for the meter". Now a group ends at the next ESC L, total optional, temperature unit taken from the meter. Not committed.
- **Gotcha:** a half-finished V dialog left the meter answering every ENTER with `ESC 04 @@@`; power-cycling the meter cleared it. A power cycle also reboots the board (the meter powers it), so restart `tools/fs10_log.sh` (it also needs two starts after a kill, and a long timer: it stops after its seconds argument).
- Over USB without the J-Link: `tools/make_uf2.py` makes `.pio/build/fci_uc/firmware.uf2`; double-tap RESET and drop it on FCIBOOT. Settings survive.
- (Superseded 2026-10-21: Meter info, D dump and Z are all done, see the section above.)


## Next revision (rev B): plan, not started
- **Storage on J6 (no board change needed for the card):** a microSD breakout on the spare SPI header J6, sharing SERCOM0 with the display. J6 already has MOSI, SCK, MISO, CS_SPARE (PB23, J6 pin 3), 3.3 V and GND. The card gets its own chip select; the display keeps CS on PA11.
  - Firmware: SdFat on the shared bus, chip selects switched per transfer, card access never during a display DMA transfer.
  - Output: the D dump as a timestamped CSV (RTC time), written when the user presses push; the existing "send CSV over USB" stays as it is.
  - Clear `PIN_USB_HOST_ENABLE` (defined on PIN_CS_SPARE in `variant.h`) when the card's chip select uses that pin. Harmless today because USB host is never started.
- **SAMD71 for rev B (to check against its datasheet before committing):** more RAM and flash than the SAMD51G19A, so long logs and buffers fit. Expect a different package and pinout, so the board, the variant files and the SERCOM/DMA assignments all change. The firmware is written against the SAMD51 peripherals, so it needs a port pass.
- Not decided: whether rev B keeps the 9-pin display header and J6 as they are.

## Carrying case (idea, not started)
- Sized for the SAMD51 handheld with its accessories: the 24 V wall power adapter (CE-marked, see the compliance notes), the M12 adapter/cable for the FS10, the RJ12 cable for the ST51 meter, and the printed instructions.
- Option: a small 24 V power bank in the case, so the unit can run away from mains. Check the bank's output voltage and current against the FS10 and the 24 V input range before buying.
- Foam or cut-out insert for the handheld, plus a pocket for the instructions sheet.

## 2026-10-14/15 session
- **No GitHub push.** Everything is committed locally only (latest `6eb1d36`); the notes live here. Pushes wait until the product is in hand.
- **ST51 menu: parked until after the FS10 demo.** J5 (4-pin "to RJ12"): 1 GND, 2 VUSB (leave empty), 3 R1IN, 4 T1OUT. Board TX confirmed good on a scope.
  Meter TX idles at about -9 V (yellow on the user's cut, reversed 6-wire curly cord; wire by voltage, not colour). The ST51 menu has never run against a real meter.
  Next: open the ST51 product, run `tools/fs10_log.sh`, look for `UC>` (sent) and `ST>` (answer); swap J5.3/J5.4 if only `UC>` shows.
- **Display turned 180 degrees** (`ui.cpp` `setRotation(3)`): the case uses the display flipped. Verified on the board.
- **Status LED = one WS2812B** on LED1's red pad (PB10), module run from 3.3 V (VCC J4.2, GND J4.1, DIN LED1 pad 1). Code is in `board.cpp`; the case already has the LED window and a label over it will diffuse the light.
  Wiring and fallbacks: `docs/status-led-rework.md`. **2026-10-16: verified on the second board** (module on 3.3 V, standard WS2812B timing, G-R-B order): red, green, blue and white all show correctly. Gotcha: a J-Link session switches the DWT cycle counter off on disconnect, which froze the bit-bang loop (interrupts off); `ws2812()` now re-enables the counter on every send.
  **LED effects (2026-10-16):** `board::led(Rgb)` base colour, `flash(Rgb, ms)` over it, an automatic white/base-colour pulse on every knob click, power-up rainbow during the splash; palette in `board.h` (`col::`). FS10 relay LO->HI flashes amber, HI->LO violet; generator is green while playing, red when silent. Rainbow verified on the board; knob pulse, relay flashes and generator colours built but not yet seen (no knob fitted, no FS10 connected). **Display and clock (2026-10-16):** the black/banded screens were the display connection (loose, then freshly soldered header pins), not speed. With a good connection the display worked at every SPI clock tried, up to 100 MHz at a 200 MHz CPU; the CPU also ran at 150, 180 and 200 MHz. Committed: CPU 120 MHz (rated), display SPI 60 MHz (`TFT_SPI_HZ` in `ui.cpp`, override with `-DTFT_SPI_HZ=`), compiled with -O3 (flash 34.5 %). The LED bit-bang now scales with `F_CPU`, so other clocks work. `-DTFT_NO_DMA` draws through the library (slower, test only). Test-only overclock: a scratch ini with `board_build.f_cpu`.
  **UI (2026-10-16):** splash shows `FW <version>  compiled <date time>` in light orange above the clock; product pages show only the clock, centred. RS-485 tester: 9 pt value fields with white frame and blinking cursor, IDLE/RX badge. Generator starts at 2 %.
  **Redraw (2026-10-16):** the framebuffer marks only pixels that change, so static screens send nothing; the splash redraws only its meters (and the clock once a second); the RS-485 caret blinks in the traffic area, after the newest frame. Host preview: `firmware/controller/tools/host/preview_rs485.sh`.
  **Enclosure labels (to do):** the panel button's Back function is labelled on the printed case with a reverse arrow (drawn as a shape, since the screen fonts have no arrow glyph). No firmware change.
  **Open: random reboots (2026-10-16, second board, J-Link attached, board idle):** a few self-reboots, one caught at about 13:49 (uptime counter 394 s -> 4 s, about 6.6 min after the previous boot). Reset cause (RSTC.RCAUSE at 0x40000C00) was 0x10 = external reset pin, with no watchdog, brown-out or fault. No J-Link/PlatformIO process on the Mac. Suspect the J-Link's reset line or the board's reset wiring. Next: run with the J-Link ribbon off J3 and count chirps; if it persists, look at the reset circuit. Could also log the reset cause and a boot counter in firmware (Service > System).
  **Open (check later):** each LED send blocks interrupts about 30 us and the 48 kHz generator tick is 21 us, so knob pulses while a tone plays may crackle; if heard, switch the knob pulse off while `gen::running()`. Written for one pixel; a strip needs hardware-timed output (the bit-bang blocks interrupts about 30 us per pixel). Remove any plain LED from the red pad before flashing this build.
- **Native compiler:** Rosetta installed, and PlatformIO now builds with a native arm64 GCC 12.2 (copy in `~/.platformio/native-toolchains/`, selected by the gitignored `firmware/controller/platformio_local.ini`; `platformio.ini` loads it if present). Clean build about 3 s.
  The firmware on the first board was built before this; the new GCC 12.2 build is flashed only on the second board.
- **Second board (new, 2026-10-15):** J-Link connected once powered (VTref 3.31 V, Cortex-M4, DID 0x60060507, flash blank); bootloader burned, app flashed at 0x4000, code runs. No display fitted, so it shows nothing.
  Plain LED between the red pad and 5 V lights when PB10 is pulled low over SWD, so the pin and pad are right.
- **Case:** printed board pillars, ears rounded separately, STEP export re-checks (`d3f4e07`); resin print sheet in `docs/`. Two duplicate STEP export folders (`SAMD51-univesalcontroler` and `... 2`) were committed; deleted 2026-10-29.
  2026-10-15: resin print had the power switch about 4.06 mm behind the outside (design: PCB edge 2.7 mm in, switch overhang about 2 mm); unexplained, PCB edge to outside and USB flushness still to measure. No more resin. Next print is FDM (PLA+, Ed): `docs/FDM printing - full case.pdf`; package `FCI-controller/mechanical/enclosure-handheld/FCI-Handheld-PLA-plus-for-Ed.zip` (3 STEP + sheet, not committed).
  Note: no 180-degree display flip was found in `build_handheld.py`; check whether the sheet or script already turns the display.
- **Case check (2026-10-15, read-only on the STEP exports in `FCI-controller/mechanical/enclosure-handheld`, FreeCAD 1.1 `freecadcmd`):** front shell, back shell, plunger, board model, fit-check envelope and display coupon are each valid closed solids with 0 bad faces
  (front shell 3238 faces, 1 solid). Interference (common volume) between front, back, board, fit-check and plunger is 0 mm3 everywhere. Smallest gaps: board envelope to front shell 0.20 mm, plunger to front shell 0.20 mm,
  plunger to board 0.31 mm. The board envelope touches the back shell (0.00 mm, no overlap) at (x 31.9, y 50.0, z 0.0): the end opposite the connectors, at the board's bottom plane; user confirmed 2026-10-15 that this contact is intended (a locating rim), not a collision.
  The two `SAMD51-univesalcontroler` export folders match the main exports byte for byte. Not covered: the TFT is not in the exported board model, so the SD socket vs M12 clearance is still unchecked (print the coupon with the real display; it fit well on 2026-10-11).

## Boards
- 5 assembled rev A boards ordered from JLC, arriving about **2026-10-20**.
  All 85 parts placed, including J3 (SWD).
- Rev A fix to do by hand: 1 kΩ in series at J9.6 (RELAY_NO) and J10.4 (RELAY_NC), plus a
  4.7-10 kΩ pull-up to 3.3 V. Confirm the FS10 relay common goes to COM, never 24 V.
- Rev B list: `docs/design-notes/rev-B-changes.md`.

## Firmware (PlatformIO in VS Code; open `firmware/bringup`)
- `firmware/bootloader/`: custom UF2 bootloader (FCIBOOT, green LED). Burn once per board with
  the J-Link on J3: `JLinkExe -CommandFile burn.jlink`. Pin 1 (3.3 V) is top-left, marked "3p3".
- `firmware/common/`: FCI board definition (33 pins checked against the netlist).
- `firmware/bringup/`: test program. Builds; not yet run on hardware. Menu in its README.
- `firmware/controller/`: main firmware. Product menu (knob + panel 1 s to reselect), FS10 monitor,
  USB bridge and programmer (hold knob), service & bring-up pages incl. 3-point 4-20 mA calibration.
  Builds (87 KB); not yet run on hardware. ST51, Generator, RS-485 are placeholders.
  FS10 checks on hardware: SN item 032 vs #6; value survives FS10 power cycle after *EXIT (bank 0).
- Later: run the clocks from the 16 MHz crystal; get our own USB VID/PID before shipping.

## Grand Central test bench: RETIRED 2026-10-13 (the real board is the development board)
- Removed: the `grandcentral*` PlatformIO environments, `common/gc_pins.h`, `fs10_sim.cpp`, `gc_serial2.cpp` and every `FCI_GC_DEV` / `FCI_FS10_SIM` / `FCI_FAKE_SUPPLY_V` /
  `FCI_RAM_BALLAST` / `FCI_USB_PRESENT_FIXED` / `FCI_NO_RTC` block. The bench test programs are in `archive/test programs with GC/`. The notes below are history; the PC previews
  and host tests do not need the Grand Central. The FS10 / ST51 simulators that remain live in `tools/host` and `st51_meter_model.*`.
- `archive/test programs with GC/` (moved): `display-encoder` (ILI9341 + EC11 knob, works) and `pin-finder`.
  Pins and lessons in its README. **`tft.readcommand8()` stopped all drawing on the GC**; the
  bring-up display test uses it too, so suspect it first if that screen is blank on real hardware.
- PlatformIO cheat sheet: `docs/platformio-cheatsheet.pdf`.
- **Display layer** (`firmware/common/fb.h`, used by `controller/src/ui.*`): all drawing goes to a 150 KB RAM frame
  buffer; only changed 8-row bands are sent, by transmit-only DMA at the full 24 MHz SPI rate (23.8 Mbit/s measured;
  the library's own transfer manages 9.8). Full screen 51 ms, a text field about 1.6 ms, no flashing. Not yet run on
  the real board: if the screen is blank or garbled, set `tft.dmaBegin()` aside in `ui::begin()` (writePixels fallback).
  **RAM: about 32 KB free on the real chip** (measured on the Grand Central with 64 KB held back): budget new
  buffers against that. Service > System shows the live number.
- **FS10 menu** (turn or push the knob on the monitor): Monitor / Set flow range, relay / Advanced parameters.
  The guided setup sets flow min (#107), flow max (#108), relay point as % of span (#112, written in flow units) and
  relay separation (#113, default 2 %), each step showing the value that will be programmed; one confirm screen, one
  write session (password, set, read back, restore on any mismatch, `*EXIT` saves). Tested against a **simulated FS10**
  on the Grand Central (the former `fs10_sim.cpp`, removed with the bench), including a refused-write run.
  **Not yet tried on a real FS10**: its reply to a write, and whether it checks min < max itself, are unknown.
- **FS10 manual facts** (06EN003394 Rev M, firmware 4.10; PDF on fluidcomponents.com, not copied here): #107/#108 are
  CUST_FLOW_MIN/MAX in SFPS and are the 4 mA / 20 mA points; relay limit #112 is a flow in FPS and relay hysteresis
  #113 is % of that span (default 2); #114 puts the hysteresis above (1, default) or below; page 28 (Figure 23) shows
  flow 0-100 % against the 4-20 mA output, the hysteresis and the relay delays. The button "capture" stores the live
  flow (#231 FLOW_FINAL, SFPS) as min, max or switch point; the manual lists no serial capture command. Scope decision:
  the on-board setup stays as it is (typed/knob values, no capture screens, no alarm-direction screen); deeper
  settings are the advanced list or the PC software (an HTML guide for it is a later job, like the ST51 one).
- **ST51 / FC88 replacement** (`controller/src/app_st51.cpp`, protocol in `st51_session.*`, `st51_parse.*`): connects to the
  meter's RS-232 port (Serial1, 9600 8N1). Detects the mode: ENTER, else **ESC then ENTER** shows the ST51A `Mode?` menu
  and the controller asks "switch to RS-232 for this session?". Screens: Live flow (T stream + chart), Diagnostics dump
  (D menu read into RAM, scroll, push = CSV over USB in the ST51 page's layout), Flow set-up (Z) and More commands (V, F,
  S, W, N) as a **meter-driven dialog** (menu / Y-N / value / passcode / continue classified from what the meter prints;
  the user answers everything, 357 is only pre-filled; numbers are entered by **spinning the knob**: a flat 0.1 per detent, never below 0 (no speed-up, so values like pipe size stay easy to hit), push sends, hold the knob to type digits instead), Meter info (serial, units, line size, 4-20 mA range via the
  command line, Y then 357). Origin of the protocol: the ST51 browser page (`st51_builder_*.html` in Downloads) and its
  recorded D dumps. Host tests: `controller/tools/test_st51_*.cpp` (compile commands in the file headers); they run the
  session against a simulated meter (`st51_meter_model.*`) that replays a recorded D-menu sample sheet. Bench: the
  same simulated meter answers on Serial2 (jumpers D1-D19, D18-D0); bench USB keys: h = silent (HART) mode, e = reset to
  letter menu, z = print its state. **Not yet tried on a real meter**; the Z screens in the simulator are INVENTED
  (the real Z dialog is not recorded). Open: "commit to USB drive" is CSV over the USB cable for now (option: show up
  as a drive later; the board has no USB-A host port). RAM: the ST51 product adds about 8.5 KB static (about 23 KB free).
- **Knob decoder** (`controller/src/knob_accel.h`, pure C++, host test `tools/test_knob_accel.cpp`): counts whole detents
  and a smoothed turning speed; menus move exactly one row per click, however fast. Fixed the earlier skipping/jumping
  (merged clicks were mishandled). Bench boards also debounce the EC11 in the ISR (`ENC_DEBOUNCE_US`).
- **Fonts**: `ui::put/wrap` draw FreeSans (small to huge, bold, alignment, auto-shorten with "..") on the ST51 and FS10
  screens and the splash (+18 KB flash, 134 KB total). Service and bring-up pages still use the built-in font.
- **PC screenshot previews** (`controller/tools/host/`, see its README): the real UI and app code runs on the Mac against
  a fake display and simulated meter/FS10 and writes PNGs (`preview.sh` ST51, `preview_fs10.sh` FS10), so layouts can be
  checked without a board. Found and fixed clipped text this way.
- (Bench-only settings in `gc_pins.h` are gone with the bench.)
- `firmware/controller/experimental-i2c/`: a time-limited I2C layer, written and never tested against a working
  device, not built. Wire is still used. The bench bus had no pull-ups; the real board has R10/R11 (4.7 kOhm).

## Bring-up log (first real board, 2026-10-12)
- J-Link on J3 connects (Cortex-M4 found, VTref 3.27 V). Bootloader burned and verified; FCIBOOT enumerates once the
  board's USB goes to the Mac. RGB LED not fitted; the firmware now drives a WS2812B on LED1's red pad (see docs/status-led-rework.md, untested).
- `firmware/bringup` flashed (J-Link `loadbin ... 0x4000`) and running. Passing: I2C (0x2E, 0x68), DS3231 RTC (clock
  was stopped, no coin cell?), 16 MHz crystal, RS-485 self-echo, buzzer (heard), TFT (second display works; the first
  showed ID 0x0 and nothing). Readings with nothing connected: VIN 0.08 V, VUSB 5.21 V, loop 0.05 mA.
- Not yet run: audio out (o), RS-232 loop (2), knob/buttons/relays (k), LEDs (WS2812B code written, module not wired yet).
- (Fixed 2026-10-15: Rosetta installed and a native arm64 compiler is used; see the 2026-10-14/15 section.) Flash with
  `JLinkExe` (native). SEGGER tools (RTT viewer/logger, Ozone, SystemView, J-Scope) are in /usr/local/bin.
- Pin map checked against the netlist: `docs/pinout/mcu-pin-map.md`.

## Handoff (2026-10-12 evening)
- **Controller firmware is on the board** (native build, `fci_native`; bootloader upgrades by UF2 work: double-tap RESET or RAM flag, drop the .uf2 on FCIBOOT).
  All screens walked with `firmware/controller/tools/jlink_dbg.py` (knob/buttons injected over SWD, screenshots from RAM). Not tried on a real FS10 yet.
- **Next: plug in the real FS10.** J10 (M12 side): 1 = 24 V (white), 2 = COM (brown), 3 = 4-20 mA (green), 4 = RELAY_NC (yellow). J9: 8 = R1IN (red), 7 = T1OUT (blue),
  5 = COM (grey), 6 = RELAY_NO (pink). Relay inputs use the MCU pull-ups; the Rev A fix (1 k series + 4.7-10 k pull-up) is still on the list.
  Check the FS10 relay common goes to COM, never 24 V. USB present = bridge mode; unplug USB for the stand-alone FS10 menu.
- **Known monitor issue:** the "24V IN" number on the FS10 monitor only redraws when something else marks the screen dirty, so it can look stale. Plan: replace it with an ON/OFF
  status (24 V present, FS10 answering / loop 3.6-21 mA) and keep the number on Service > Inputs. Not done.
- **Flow graph** now draws from the 4-20 mA loop (100 ms per column) when the loop is live, else from serial; relay/gap steps show a small mA-vs-flow diagram. In `src/app_fs10.cpp`, uncommitted.
- **Enclosure for Ed (resin):** board pillars are printed on the back floor, 6 mm, M3 x 6 down through the board, pilot = `PILOT_D` 2.7. `build_handheld.py` now rounds ears separately, builds the logo from flat outlines
  and `export_handheld.py` writes STEP with pcurves and re-checks each part (0 failing faces; front STEP is 15 MB, zips to ~2.6 MB). Print sheet: `docs/Resin printing - full case.pdf`.
  Run `export_handheld.py` in FreeCAD and send front/back/plunger STEP. Display is wired (soldered), not plugged in.
- **Not committed:** app_fs10.cpp, build/export scripts, FCI-Handheld.FCStd, the resin PDF. GitHub pushes wait until the finished product is in hand.

## FS10 bridge fix (2026-10-13)
- Stand-alone FS10 monitor/write worked on the real FS10 (TX/RX good). The PC software saw the COM port but not the FS10:
  the Arduino core's `Serial.write()` drops everything unless the host sets DTR (lineState read 0 over SWD, `_usbLineInfo`
  at 0x2000033c on that build) and the FS10 software never does. `serviceBridge()` now sends FS10 bytes with
  `USBDevice.send(CDC_ENDPOINT_IN, ...)`. **PC FS10 software now connects through the board.**
- Native build recipe (no Rosetta): copy `platformio.ini` to a scratch file with `../common` made absolute, add
  `[env:fci_native] extends = env:fci_uc`, `platform_packages = toolchain-gccarmnoneeabi@file:///Users/jesse/.platformio/packages/toolchain-gccarmnoneeabi`,
  run `~/.platformio/penv/bin/pio run -c <file> -e fci_native`; flash with J-Link `loadbin firmware.bin 0x4000`.
- **RTT tee** (`src/rtt_tee.h`, `src/rtt/`, `tools/fs10_log.sh [seconds]`): logs `PC>` (PC software), `UC>` (this controller) and `FS>` (FS10)
  lines with ms timestamps through the J-Link; works in bridge, stand-alone and programmer modes. The script needs `</dev/null`
  when run in the background (nc quits on stdin EOF); the J-Link is busy while it runs. Log: /tmp/fci_fs10_log.txt.
- **What the PC software does (captured 2026-10-13, fw 4.02):** polls *236, *235, *238 every 0.5 s, ~100 ms between commands.
  **"Capture" is done in the PC software, not the FS10:** it reads #232 (live flow, SFPS) and writes that number to #107/#108/#112, e.g.
  `*232` -> `232>2.186893E+00`, then `*108=2.186893`. So min/max/relay are in the same unit as the live flow (SFPS); typing a value is the same write.
  Write sequence: `*PASSWD <pw>` (echoed), `*NNN=value`, `*EXIT` (echoed, no reply line). The FS10 answers a write with `NNN=>value`
  (stored value, rounded to float precision, e.g. `107=>2.187885E+00`); no error text was seen. #118 reads 000.
  Reads in its programming page: 105, 106, 107, 108, 112-119, 232. This unit: #113 = 2.7, #114 = 1, #115 = 1, #116 = 3, #117 = 2, #119 = 18.
  **Two passwords seen:** a second, higher-level password (not recorded here) for the #107/#108/#112 writes in the first two sessions, `19113` (ours) for #112 writes later. Not yet known whether
  19113 is accepted for #107/#108 (our setup uses it for all). Second capture: with **19113** the FS10 accepted #112 (`112=>1.242900E+01`),
  **#113 = 20** (`113=>2.000000E+01`, so #113 is written in percent) and #114 = 1 / 0 (reply `114=>001` / `114=>000`); #107/#108 were again
  written only with that second password (min 2.18857 then max 2.299 / 24.945, both stored). **Persistence verified (11:40):** after removing the FS10's 24 V
  (the board reboots with it) the stand-alone monitor read back 107 = 2.18857, 108 = 24.94508, 112 = 12.429 (= the PC's 45 % of span: 2.18857 + 0.45 x 22.757).
  The PC software's UI gives the relay point as % of span, same as our guided setup. Stand-alone reads (107, 108, 112, 238, 227, 032 then *meas
  every 0.5 s) work on the real unit. **Our guided setup is verified on the real FS10 (2026-10-13, stand-alone):** `*PASSWD 19113`, then
  107 = 6.9, 108 = 69.9, 112 = 50.37 (69 % of span), 113 = 7; every write answered `NNN=>value`, `*EXIT`, read-backs matched. **19113 is
  enough for min and max**; the PC software's second password is not needed. Also done this day: bridge sends past DTR, RTT tee, live 24 V number
  (0.5 s, 0.1 V steps), FS10 function menu wraps around. **24 V calibration (Service > "24 V calibration", flashed and verified 2026-10-13):** one point. Turn "Meter" to what a voltmeter reads at J10 pin 1/2, push once;
  the firmware stores scale = meter / board (offset 0) in flash and `board::vin()` is corrected (`vinRaw()` is not). Hold = clear. The error on this board is
  proportional (about 1.2 % high, the ADC reference), stored **x 0.9880**; accurate everywhere against the meter afterwards (15, 19, 24 V). An earlier 2-point
  version was dropped: entering two numbers at one voltage stored a wrong offset. Idea: make 0.988 the default for uncalibrated boards. Old next test: run our guided setup stand-alone on the real unit and compare the read-back.

## FS10 alarm simulation = item #123 (captured 2026-10-13)
- The PC software's "alarm simulation" writes `*PASSWD 19113`, `*123=<value>`, `*EXIT` (each sent twice; accepted with 19113): **10000000 = high (loop to ~20 mA),
  0 = low (loop to ~4 mA), 1 = normal** (reply `123=>1.000000E+00`). Reads like a multiplier on the flow, normal = 1 (inference). Intermediate values untested.
  Plan: use it so the board can drive the FS10 loop to known points for the 4-20 mA calibration (reference = a current meter in series, value typed
  with the knob, points not fixed at 4/12/20). Always write 1 afterwards. Not built yet.
  **Decision 2026-10-13: not doing the meter-based loop calibration; the uncalibrated 150 ohm reading is good enough.** At the two alarm points the board read
  4.07 and 20.26 mA (about +1.2 % gain, same size as the 24 V error: probably the ADC reference, VDDANA about 3.26 V vs the assumed 3.300 V; J-Link VTref read 3.24-3.27 V).
  The existing 3-point 4-20 mA page stays for anyone who wants to calibrate.
- Not flashed yet (built): 24 V calibration page; panel button in USB bridge mode shows the knob's notice instead of leaving the app.

## Later on 2026-10-13
- **Display start-up:** `ui::begin()` sends the ILI9341 init list itself (copy of the library's, `panelInit` in `ui.cpp`) and switches the display ON only after the first
  background-coloured frame is in its memory; the library's own begin() showed the controller's power-up noise for 150 ms+. PC preview keeps the library path (`FB_HOST`).
- **Splash** (`main.cpp`): flow traces, title band, "Firmware 0.1.0" (`FW_NUMBER` in `app.h`) and build date; six tumbling insertion flow meters drawn from polygons
  for about 2.4 s with the two chirps played from inside the loop.
- **Knob:** menus move one row per two physical clicks (decoder counts 4 quarter-steps per detent; this EC11 gives 2 per click). Number editors listen to a second event,
  `EV_FINE`, one per physical click (`ENC_QUARTERS_PER_CLICK` 2), with the speed boost kept: FS10 guided and Advanced numeric rows, ST51 number spinner, 24 V "Meter".
  Word rows (simulation, F/C, ...) stay on `EV_TURN`. The PC preview harness sends both events.
- **RTT log** also carries `LP>` loop-sense samples every 20 ms (volts, divide by 0.150 for mA, uncalibrated) while the FS10 app is open.
- **Step response (simulation #123 as the step source):** the 4-20 mA output goes from 4.07 to 20.26 mA and back within 40-60 ms of the write being sent (the command itself takes ~15 ms at 9600),
  with the filter (#119) at 18: the multiplier acts after the filter, so this measures the output stage only. The filter's effect on a real flow change is not measured
  (needs a real flow step with the monitor open: loop at 20 ms against `*meas` every 0.5 s). The controller does not poll flow while the Advanced menu is open.

## Settings store (2026-10-13): user settings live OUTSIDE the firmware image
- The old FlashStorage library kept the settings inside the program image, so every flash erased the calibration and the last product. Now `src/settings_store.*` keeps them in the
  **last 16 KB of flash (0x7C000-0x7FFFF)**: two 8 KB blocks, a record per 512-byte page (magic "FCIS", sequence, version, length, CRC32, payload up to 496 bytes). The newest valid record
  wins, a half-written record fails its CRC and the previous one is used, and a full block rotates to the other one (wear levelling). Tested on the board: 40 saves, two rotations.
- The linker script (`common/variants/fci_uc/linker_scripts/gcc/flash_with_bootloader.ld`) and `fci_uc.json` (`maximum_size` 491520) stop the program at 0x7C000, so neither a
  J-Link flash nor a UF2 update touches the store. The `khoih-prog/FlashStorage_SAMD` dependency is gone.
- **To add a setting:** append a field to `board::Settings` (`board.h`) and give it a default in `loadSettings()` (`board.cpp`). A record written by an older firmware is shorter, so the new
  field keeps its default. Never reorder or resize existing fields. Up to 496 bytes in total.
- **Gotcha found on the bench:** the SAMD51 flash cache keeps serving the old contents of an erased or rewritten page unless it is invalidated, and the invalidate only works with the cache
  disabled (`invalidateCache()` in `settings_store.cpp`). Without that fix new records were invisible.
- Clear all settings with the J-Link: `erase 0x7C000 0x7FFFF`. A reflash with `loadbin ... 0x4000` leaves them alone. Existing boards lost their old calibration once, at this change.

## Generator (2026-10-13)
- `src/app_generator.cpp`: one tuning-fork tone on the audio output J2, sine. The knob push steps through three stages: **Fork** (turn: choose, push: output ON), **On** (turn: change fork live,
  push: volume), **Volume** (turn: volume in %, push: output OFF and back to Fork). Panel button: back to the products (the output ramps out first). Screen: the frequency large, the fork's
  name under it in the light font, a caption, nine dots and a volume bar. **Every start begins at 20 % volume** (`START_PCT`, TPL0401 level 25 of 127); the volume is not saved, the last fork is.
- Forks (`src/gen_titles.h`): the nine Solfeggio frequencies from the user's picture (174, 285, 396, 417, 528, 639, 741, 852, 963 Hz). **The names under the frequency are placeholders**
  (the traditional syllables UT, RE, MI, FA, SOL, LA for 396..852; 174, 285 and 963 blank); the user is checking Kris's emails. Keep the order stable once units ship (the saved choice is the row number).
- Engine (`src/gen_engine.*`): 32-bit phase accumulator in a 48 kHz TC2 interrupt writing the DAC (PA02) directly; sine (1024-entry table, interpolated), square, triangle, 0.1..5000 Hz, 50 ms
  amplitude ramp on start and stop, DAC idles at mid-scale (2048, +/-1900 counts). The screen offers only sine for now. `tone()` (the beeper) uses TC0, so TC2 is free.
- Settings added through the new store: `genWave`, `genTitle`, `genLevel`, `genFreq` (older records keep the defaults).
- **Not yet verified on hardware:** DC at J2 while idle and running (the design files do not show whether the path to the amp is AC-coupled), the real waveform and frequency on a scope, the pot direction,
  loudness at 20 %. The oscilloscope check was starting at the end of this session. Open ideas: sweep, square/triangle on the screen, frequency-response calibration.
- PC preview: `tools/host/preview_gen.sh` renders the screens with a stand-in engine.
- **DAC reference (found 2026-10-13 chasing "no signal"):** the Arduino core sets the SAMD51 DAC reference to the external VREFA pin (PA03, `wiring.c`: `DAC_CTRLB_REFSEL_VREFPU`), right on Adafruit boards where AREF is tied to 3.3 V.
  On our board PA03 is **VIN_SENSE** (the 24 V divider, about 2.2 V at 24 V, near 0 V on USB power alone), so the audio had no or a supply-dependent amplitude. `board::begin()` now sets
  `DAC->CTRLB = REFSEL_VDDANA` (3.3 V) before the DAC is first enabled (CTRLB is enable-protected); read back over SWD: CTRLB = 0x02. Applies to the Service audio test too. Not yet confirmed on the scope after the fix.
- **USB auto-reset disabled** (`-Wl,--wrap=initiateReset` in `platformio.ini`, `src/no_autoreset.cpp`): the core rebooted the board into the bootloader when a PC opened the port at 1200 baud; the blank screen seen twice
  (bootloader PC 0x574, no fault flags). Double-tap RESET still enters the bootloader. Direction: ship without a bootloader (see memory), a `fci_prod` build is not made yet.

## RS-485 tester (first version) and ST51 logging (2026-10-13)
- **RS-485 tester** (`src/app_rs485.cpp`, `src/rs485_rx.*`): LISTEN ONLY (DE low, RE_N low), SERCOM5 with its own receive interrupt (the variant's SERCOM5 handlers have a `sercom5_hook`), so parity / framing /
  overrun errors are counted per byte with a microsecond time stamp. Screen: BAUD and FORMAT boxes (turn changes, push switches), byte / frame / rate / error counters, last seven frames as hex (a frame = burst ended by
  38.5 bit times of idle; error lines orange). Baud list includes the PROFIBUS rates (45450, 93750, 187500, 500000, 1500000); formats 8N1, 8E1, 8O1. Preview with a fake PROFIBUS-style bus: `tools/host/preview_rs485.sh`.
  **Not yet tried on a real bus** (an unterminated pair will show garbage: needs termination and bias; the board has no galvanic isolation). Next: decoding (PROFIBUS SD1/SD2/SD3/SD4/SC, Modbus RTU), station list, timing statistics.
- **RAM is now the tight resource:** 31 KB static + the 150 KB frame buffer leaves about **12 KB free** (measured over SWD: frame buffer at 0x2000788C, heap ends 0x2002D08C, top of RAM 0x20030000). Flash: 149 KB of 480 KB.
  The static growth came from the 4 KB RTT buffer, the 6 KB RS-485 ring and the 2 KB sine table (easy to shrink if needed: ring 512, quarter-wave table, RTT 2 KB).
- **ST51 traffic is in the RTT log too** (`tools/fs10_log.sh`): `UC>` what the controller sends the meter, `ST>` what it answers (tag set with `rtt_tee::meterTag`). Open the ST51 product, then run the script.
- FCI HART EDD for the ST100 series (user's Downloads, NOT copied into the repo: FCI's own files, repo is public): HART, not PROFIBUS/Modbus; manufacturer 0x00A6, type 0xA67F; `shapes.txt` lists the ST100's variables
  (flow in volume/mass/velocity, totalizers, temperature, pressure, plenum size, K factors, 8-point tables, 3 analog channels, fault bits). Useful if an ST100 product is ever built.

## When the boards arrive
1. Check for solder bridges; measure each rail's resistance to ground; power up with a
   current-limited supply.
2. Burn the bootloader with the J-Link, upload the bring-up program, and go through the menu.
3. Fit the real board into a printed case.

## Enclosures
- **ATmega32U4 / FS10 handheld:** finished. Sent out for printing. Files checked clean.
  This board is retired for this application.
- **SAMD51 handheld** (`FCI-controller/mechanical/enclosure-handheld/`): script updated (2.7 mm pilots, bosses run into
  the wall, filled rail corners, detailed TFT model with header pockets; your sheet values update
  when you next run `build_handheld.py`). **Open item:** the TFT's back-side SD socket overlaps
  the M12 body by about 1.5 mm. Measure the socket height and how far the M12 reaches in behind
  the wall; fallback `MDC_Z_OFFSET` -2. Then refine and send it out for
  printing. Exports are STEP files only.
  2026-10-10: M12 moved 3 mm down (`MDC_Z_OFFSET` -3) to clear the TFT's back SD socket; user re-ran the script and saved
  `FCI-Handheld.FCStd`. Brochure renders and an assembly animation (Blender, from the saved model) are in `assets/`.
  2026-10-11: printed display coupon with the real 2.4" TFT in it: fits quite well (even bezel, PCB held by the
  corner clips). The SD socket probably clears the M12 now; if it still touches, just remove the socket. For later
  production runs the plan is to turn the display 180 degrees (the SD socket then sits away from the M12). That
  would need the display orientation in `build_handheld.py` flipped (header end, header pin pockets, pixel offset
  sign): not done yet.
- **Presentation**: 13-slide deck (source in `docs/presentation/`, live copy is a private claude.ai artifact; download
  .pptx/PDF from its page). Pictures and GIFs in `assets/`.

## Bioresonance probe
Separate product on the same SAMD51, in `bioresonator/mechanical/probe/` (kicad, mechanical, firmware, docs; moved 2026-10-29). Shares the controller's bootloader and `firmware/common`. Skeleton only so far.
