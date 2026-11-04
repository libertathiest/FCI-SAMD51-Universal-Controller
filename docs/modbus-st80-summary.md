# Modbus Tester — ST80 readings

**Status report, 4 November 2026.** FCI SAMD51 Universal Controller.

---

## What it is

The controller reads an FCI ST80 thermal flow meter over RS-485 using Modbus RTU,
as a **read-only master**. Six values are polled in a cycle: flow, temperature,
totalizer, engineering units, meter status and totalizer state. Each keeps its own
last-good value and goes stale on its own after 10 seconds, so one failed read never
hides the others.

Only function code 03 is ever sent. There are **no write commands anywhere** — no
totalizer reset, no start/stop, no configuration. The meter cannot be changed by this tool.

The technician selects the meter's **unit id (1–247), baud rate and format** on the
controller. Defaults are the ST80 factory settings (1, 9600, 8E1), so a bench meter
works with no setup, while a meter already commissioned on a bus can be read as it
stands — without renumbering a customer's instrument.

## What is proven on real hardware

| Area | Evidence |
|---|---|
| Transport | 1073 of 1075 replies valid, **0 CRC errors**, ~76 ms reply time |
| Addressing | Confirmed against FCI Tables 20, 21, 22 and 24; `wire = register − 1` throughout |
| Units | Flow code 70 (SFPS) and temperature code 71 (°F) decode and apply correctly |
| Status handling | Reads the two status words the map defines, and no more |
| Totalizer register | Table 21 and Table 24 independently confirm 4117 is the read/write Start/Stop, not the write-only reset |
| Unit id selection | At address 2 the meter correctly goes silent (6 sent, 0 valid); back at 1 it recovers (120 sent, 117 valid) |

## What is NOT proven, and why

The **process-value decode** — the register addresses, IEEE binary32/64 interpretation
and word order for flow, temperature and totalizer — remains **unverified**.

Every reading taken so far has been zero, because the meter on the bench is a demo unit
with **no probe installed**; it reports flow and temperature faults and reads zero on its
own display too. The controller is relaying that faithfully.

But zero cannot confirm a decode. A correct register holding zero and a wrong register in
a zero-filled block look identical. Worse, the arithmetic shows that if the word order
were reversed, the value would decode as **0.000109 — which displays as 0**. So the zeros
are not weak evidence of correctness; they are *no* evidence either way.

Clearing this needs a **non-zero reading**, which means a meter with a probe fitted, or
FCI's FES-200 flow element simulator. It cannot be settled by polling this unit longer.

An attempt to dodge the problem by switching the meter to Celsius — which would have
turned the same physical state into a non-zero value — did not work: the configurator
setting never reached the Modbus engineering-units register.

## Judgement calls worth recording

**Ambiguous unit codes show both meanings.** FCI Table 22 lists codes 78 and 79 twice, and
no Modbus register reports which flow type is selected, so the meaning cannot be resolved
from the bus. They display as `NCMH|MT/H` and `NCMM|MT/D`. Labelling tonnes/hour as normal
cubic metres per hour would be wrong by orders of magnitude *and* in the wrong dimension.

**Status words are shown raw, with no health verdict.** Three candidate bit maps in the
manual were checked and all three ruled out — Table 8 is the NAMUR trigger list, Table 33
is read by a CORE serial command, and Table 32 is contradicted by the observed data.
Decoding from any of them would have reported a confident, wrong fault description.

**The ST80 unit tables are not the ST100's.** Codes 86–89, 190 and the tonnes group all
differ between the two models. Correcting one table from the other manual would mislabel
real readings; a warning now sits above the tables in the source.

**No address scan.** Probing a live plant bus is a different act from reading one meter.

**No model picker.** ST100/ST100A needs different unit tables and adds pressure, and there
is no bench-validated ST100 profile. This build is an ST80 profile only.

## Open items

- Validate the process-value decode against a sensing meter or an FES-200 simulator.
- Confirm totalizer unit code 999 is the meter's unset value by configuring a totalizer unit.
- ST100 profile, if that model is ever to be supported, with its own bench validation.

---

*Detail, including the full reasoning and the corrections made along the way, is in
`docs/STATUS.md` and the commit history. Register notes are in
`firmware/controller/RS485/ST80-readout.txt`.*
