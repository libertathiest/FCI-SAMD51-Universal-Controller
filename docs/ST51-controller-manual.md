# ST51 / ST75 controller: operator manual (draft)

This controller replaces the FC88 for field work on ST51 and ST75 flow meters. It talks to the meter's RS-232 service port.
This draft describes the firmware as of 2026-10-26. Items marked **(untested)** have not been checked on a real meter yet.

## Important: one connection at a time

**Connect only one of these at a time: the ST51 / ST75 cable (RJ12) or the FS10 (M12, 24 V).** They share the same RS-232 port and transceiver inside the controller. Connecting both at once can damage the port, and the ST51 will then not read.

If the FS10 is powered (24 V) and the ST51 product is selected, the controller shows a warning. Unplug the FS10 before using the ST51.

## Connecting

1. Connect the RJ12 cable from the meter to the controller's socket.
2. Power the controller (USB or the 24 V adapter). **Do not power it from the meter.**
3. Choose **ST51 / ST75** from the product menu and press the knob.
4. The controller checks the meter. If the meter is in HART or Modbus mode, it asks whether to switch to RS-232.

If the ST51 does not read, check the port first with a loopback (service only; the controller has no loopback screen yet):

1. Unplug everything from the ST51 socket.
2. With the board powered from USB, connect a short jumper between J5 pin 3 (R1IN) and J5 pin 4 (T1OUT).
3. Send a few characters from the bench tool. Every character should come back. If nothing comes back, the port is damaged; do not connect a meter.

If the screen says **No answer from the meter**, turn the meter's power off, wait 5 seconds, turn it on, then press **Try again**.

## Controls

| Control | What it does |
|---|---|
| Turn | Moves the highlight, or changes a value |
| Push | Selects, or sends the answer shown |
| Hold (about 1 s) | In a value screen, opens typed entry |
| Panel | Goes back one level. On some screens it is not available (see "No ESC" below) |

## Main menu

The main menu lists the read-only items first, then the items that change the meter. The letter after each name is the meter's own command.

| Item | Letter | Password | Banner | What it does |
|---|---|---|---|---|
| Live flow | T | none | blue | Shows flow, temperature and totalizer, with a chart |
| Diagnostics dump | D | none | blue | Reads the meter's diagnostic values; push sends a CSV over USB |
| Delta R | B | none | blue | Shows Delta_r and Ref_r, live |
| Calibration Data | C | none | blue | Shows the Cal Flow Data, read only |
| Saved dumps | — | none | blue | Lists the last dumps kept in the controller; push sends one over USB |
| Output Config | V | none | blue | 4-20 mA and pulse output settings |
| Meter comms mode | — | none | blue | Leaves the meter in HART or Modbus mode when finished |
| Warm Reset | N | none | blue | Restarts the meter |
| Flow set-up | Z | 639 | orange | Units, pipe size, full scale and zero |
| Totalizer Menu | S | 639 | orange | Turns the totalizer menu on or off |
| Totalizer | W | 639 | orange | Totalizer settings |
| K-factor | F | 639 | orange | The four K-factors (KFactor1 to 4) |
| Cal Parameters | K | 357 | darker orange | Calibration coefficients |
| Advanced | Y | 357 | red | Flow factor, DeltaR slope and offset (see below) |

The banner colour shows how much a screen can change: blue is safe, orange changes settings, darker orange and red change calibration.
The highlighted row on the main menu takes the same colour as the item it opens.

## Dialogs: answering the meter

Several items are dialogs with the meter. The meter asks a question, the controller shows it, and you answer.

- **Yes / No:** the highlighted answer is **No**. Turn to change it, push to send it.
- **Values:** turn the knob to change the number. Hold to type a number.
- **Menus:** turn to choose, push to send.

**Important: some dialogs must be answered to the end.** On **Output Config (V)**, **Cal Parameters (K)** and **Flow set-up (Z)** the meter ignores ESC. Panel does not leave these screens. Each question must be answered, normally with No, until the screen says **Done: live flow again**. The screen shows the note **"Meter has no ESC here: answer every question"**.

On the other dialogs, Panel asks **"Leave this dialog?"**. Choose **(ESC) Leave the dialog** to leave, or **Keep going** to stay.

**Note:** finishing Cal Parameters (K) or K-factor (F) can reset the units to SFPS. Check the units after either one.

## Flow set-up (Z)

1. Choose **English** or **Metric**.
2. Choose the units (for example SCFM).
3. For volume units, choose **round** or **rectangular** duct, then the diameter or dimensions.
4. Answer the remaining questions (CMinflow, CMaxflow, temperatures, percent of range).
5. The screen then shows **Completed Z entry.** The meter is now in its live stream, shown in a box labelled **Live stream**.
6. Press **Back to main menu** to stop the stream and return.

Changing units resets the totalizer and rollover. The Z warning says so.

## Advanced (Y)

Advanced is the technician list for three values. Each one is read from the meter, changed on the controller, confirmed, written, then read back.

- **Flow factor (FF)**
- **DeltaR slope (DS)**
- **DeltaR offset (DF)**

Steps:

1. Choose the value. The controller reads the current value from the meter.
2. Turn the knob to change the new value. Each click moves the last digit shown (0.00001). A faster turn moves further. Negative values are allowed for DeltaR slope and offset.
3. To type a value, hold the knob. Use the palette: turn to choose a character, push to add it, choose **SEND** to keep it.
4. Push. The confirmation asks "Write … ?". Choose **Yes, write it** to write it, or **No, go back**.
5. The controller writes the value, reads it back, and reports whether they match.

Writes use password 639. Flow factor asks for it; the DeltaR values have not needed it.

## Live stream and Delta R

The live flow screen and the Delta R screen both show a stream from the meter. Panel stops the stream and returns to the main menu.

## Diagnostics dump and saved dumps

- **Diagnostics dump (D):** reads the meter's diagnostic values into the controller. Push sends them as a CSV over USB. The 4-20 mA range (Cmin and Cmax flow) is in the dump, not on the live screen.
- **Saved dumps:** the last dumps are kept in the controller. Push sends the chosen one over USB.

## Serial number

The serial number is read once per session, on the first Live flow, and shown next to the title: **Live flow  650633**.

## Troubleshooting

| Screen | Likely cause | What to do |
|---|---|---|
| No answer from the meter | The meter stopped answering, often after a dialog was left half done | Power the meter off for 5 seconds, then on, then press Try again |
| The meter is stuck | The meter printed an error code (@@@) | Power the meter off and on |
| Not in RS-232 mode | The meter is in HART or Modbus | Choose to switch to RS-232 when asked |

## Open items (for the next revision)

- ESC on **Totalizer Menu (S)**, **Totalizer (W)** and **K-factor (F)** is not yet tested on a meter.
- Whether the 4 s "no reply" wait is long enough on every meter.
- Panel on the Z finish page has not been tested; the button has.
- The DeltaR slope and offset values have not been checked against the meter's own data sheet.
