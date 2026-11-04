# RS-485 wiring card — controller ↔ ST80

**Lab reference, 4 November 2026.** Taken from this repo's own KiCad files and the
FCI ST80 manual 06EN003490 Rev E. Everything on the controller side is **from the
schematic, not guessed**; the meter-side pin numbers are flagged where they still
need confirming on the board.

---

## Controller side — connector J11

RS-485 transceiver is **U7, THVD2450VDRCR** (VSON-10).

| J11 pin | Signal | From |
|---|---|---|
| **1** | **A**  (FCI `DATA (A)−`) | U7 pin 8 |
| **2** | COM / GND | board ground |
| **3** | **B**  (FCI `DATA (B)+`) | U7 pin 9 |

J11 is the 3-pin 2.54 mm header (`Conn_01x03`).

**No termination and no bias are fitted on the controller.** Nothing but U7 and J11
sits on the A/B nets — no 120 Ω, no pull-up/pull-down. If the bus needs them they must
come from the meter's own jumpers or be added externally.

MCU pins, for reference: `PB02` TX, `PB03` RX, `PA05` DE, `PA04` RE_N.

## Polarity convention

FCI's Figure 25 labels the bus **`DATA (B)+`**, **`DATA (A)−`**, **`GND`** — so A is the
inverting line. Connect **like to like**:

> controller J11-1 (A) → meter `DATA (A)−`
> controller J11-3 (B) → meter `DATA (B)+`
> controller J11-2 (COM) → meter `GND`

## Meter side — ST80

- **Signals: Phoenix connector J8** on the main board. Shared with FOUNDATION Fieldbus
  and PROFIBUS — only one interface can be active at a time.
  **J8 pin numbers are only given in Figure 24, an image — confirm on the board.**
- **Modbus mode (Table 3):** 2 mm jumper shunt on **J12 pins 1–2** and **J13 pins 1–2**.
- **Bus options (Table 4):** **J9** = line bias pull-up, **J10** = 150 Ω termination,
  **J11** = line bias pull-down.

> ⚠ **Name collision.** The meter's **J11 is a bias jumper**. The controller's **J11 is the
> RS-485 connector**. They are different things on different boards.

> ⚠ The controller's setup screen shows `Wiring  J12/J13 pins 1-2`. That refers to the
> **meter's mode jumpers**, not to any wiring. The label is misleading and is noted to be
> renamed.

## Known-good settings

Unit id **1**, **9600 baud**, **8E1**, function code 03 only, no writes.
Leaving the ST80 page and re-entering resets the controller to exactly these.

## Ohming it out (power off, both ends unplugged)

1. **A:** continuity from **U7 pin 8** to **J11 pin 1**.
2. **B:** continuity from **U7 pin 9** to **J11 pin 3**.
3. **GND:** **J11 pin 2** to any ground point.

U7 is a VSON-10: pin 1 is at the dot/bevel, pins 1–5 along one side, 6–10 returning
along the other, so **pin 8 is opposite pin 3** and **pin 9 opposite pin 2**.

## If it does not talk

Swapping A and B does **not** give partial or garbled data — an RS-485 receiver sees the
signal inverted, so you get framing/parity errors or complete silence. **Try the pair
swapped first**; it is the single most likely wiring fault and costs nothing to test.

Then check, in order: the meter's J12/J13 mode jumpers are on pins 1–2; GND is connected
(a 2-wire pair with no common can work on the bench and fail in the field); termination
and bias (meter J10, J9/J11); and that no second master is on the bus.

If the controller reports nothing at all, confirm it is **not paused** — a paused page
transmits nothing, and a scope on a quiet line looks identical to a dead board.
