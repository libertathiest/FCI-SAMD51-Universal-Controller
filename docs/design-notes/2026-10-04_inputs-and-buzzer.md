# Design notes — panel inputs & buzzer (2026-10-04)

## 1. PANEL-SW (PB11) debounce — final topology

    3.3V ─ R2 10k ─┬──────── PANEL-SW (PB11)
                   │
                 C29 100nF
                   │
                  GND
    PANEL-SW node ─ R5 1k ─ SW2 ─ GND

| Edge    | Path                        | τ                              | Notes |
|---------|-----------------------------|--------------------------------|-------|
| Press   | C29 discharges via R5 ‖ R2  | 909 Ω × 100 nF ≈ **0.09 ms**   | settles at 3.3 × 1k/11k ≈ **0.30 V** (valid low) |
| Release | C29 charges via R2          | 10 kΩ × 100 nF ≈ **1.0 ms**    | |

- R5 also limits capacitor discharge current through the switch contacts.
- Rejected first version (1k in series with the cap, switch directly on the node): press edge
  unfiltered, release ≈ 1.1 ms. Fixed.
- Software debounce (10–20 ms) still does the real work; RC = clean edges + ESD.
- Suggested note on schematic: "0.1 ms press / 1 ms release".

## 2. Encoder

- A/B: existing pull-ups + small denoise caps (ESD/EMI, not debounce).
  10 kΩ × 10 nF = 0.1 ms; 10 kΩ × 1 nF = 0.01 ms. Keep ≤ ~0.1 ms so fast spins don't smear A/B.
- Debounce for A/B is done by the quadrature state-machine (Gray-code transition table):
  bounce on one channel = step forward + step back → cancels.
- ENC_SW: software debounce (10–20 ms). Optional DNP 10 nF to GND if room. SAMD51 EIC also
  offers per-pin hardware filter/debounce.

## 3. Buzzer (BZ1, R24, Q_BZ1 2N7002, D6 US1A)

    I = 5 V / (R24 + R_coil + R_ds(on) ≈ 3 Ω)        P_R24 = I² × R24 × duty
    Loudness change ≈ 20·log10(I1 / I2) dB

Coil resistance not yet confirmed — typical 5 V magnetic buzzers are 16 Ω or 42 Ω:

| R24   | 16 Ω coil: I | P_R24 (cont.) | vs 47 Ω | 42 Ω coil: I | P_R24 (cont.) | vs 47 Ω |
|-------|--------------|---------------|---------|--------------|---------------|---------|
| 0 Ω   | 263 mA       | —             | +10.8 dB| 111 mA       | —             | +6.2 dB |
| 47 Ω  | 76 mA        | **0.27 W**    | 0 dB    | 54 mA        | **0.14 W**    | 0 dB    |
| 82 Ω  | 50 mA        | 0.20 W        | −3.7 dB | 39 mA        | 0.13 W        | −2.8 dB |
| 100 Ω | 42 mA        | 0.18 W        | −5.1 dB | 35 mA        | 0.12 W        | −3.9 dB |
| 200 Ω | 23 mA        | 0.10 W        | −10.4 dB| 20 mA        | 0.08 W        | −8.5 dB |

Conclusions
- R24 was 0603 (0.1 W): over rating at 47 Ω with continuous drive, marginal at 50 % tone duty.
  → change to **1206 (0.25 W)**. Value stays 47 Ω (Jesse's tested choice: 0 Ω too hot, 200 Ω too quiet).
- Raising R24 reduces *buzzer* heat a lot (coil P ∝ I²) but R24's own dissipation drops only
  slowly — e.g. 100 Ω is still 0.12–0.18 W. (Correction to chat: earlier "82–100 Ω ≈ half the
  heat" was wrong for the resistor; 47→200 Ω is 8.5–10.4 dB, not 7–10 dB.)
- 2N7002 fine at these currents (few mW).
- If BZ1 is a passive transducer: drive at its rated resonant frequency for max output; use PWM
  duty as volume control.

## 4. R24 part options (JLCPCB, checked 2026-10-04)

| LCSC    | MPN             | Value | Pkg  | Rating | Type     |
|---------|-----------------|-------|------|--------|----------|
| C17969  | 1206W4F470JT5E  | 47 Ω  | 1206 | 0.25 W | Extended (loading fee) |
| C17901  | 1206W4F1000T5E  | 100 Ω | 1206 | 0.25 W | Basic    |

- Option: keep 47 Ω → C17969 (extended fee per order).
- Option: C17901 100 Ω basic (≈4–5 dB quieter), or 2 × C17901 in parallel = 50 Ω, 0.5 W, basic.

**Decision (2026-10-04):** R24 = **C17901, 100 Ω 1206 0.25 W, basic part** (no loading fee).
Expect ≈ 4–5 dB quieter than the 47 Ω prototype; R24 dissipation 0.12–0.18 W continuous, within 0.25 W.
