# BOM cost-down — passives & diodes to Basic/Preferred (2026-10-05)

Basis: BOM-FCI-SAMD51-Universal-Controller-v2.csv, 27 Extended parts (~$3 loading fee each per order).
Basic/Preferred = no loading fee. Classifications checked on jlcpcb.com 2026-10-05; re-check in the
KiCad JLCPCB plugin before ordering.

| Ref | Was (Extended) | Net / duty | New | Class | Footprint change | Notes |
|-----|----------------|-----------|-----|-------|------------------|-------|
| D2, D4 | SS34B C13762 (SMB) | D2 reverse-polarity shunt on 24Vraw; D4 BUCK_RAW→+5V | **SS34 C8678** (40 V 3 A, SMA) | Preferred | D_SMB → D_SMA | same electrical rating |
| D6 | US1A C18199125 | buzzer flyback | **SS14 C2480** (40 V 1 A) | Basic | none (D_SMA) | already on BOM |
| D3 | BAT54S C7420333 | CURRENT_SENSE clamp to 3.3V/COM | **BAT54S C2688221** (WPMtek) | Basic | none (SOT-23) | confirm pin 1/2/3 matches (1=COM, 2=3.3V, 3=CURRENT_SENSE) |
| C10, C11, C14, C15 | 22 µF 1206 C5672 | BUCK_RAW (~5.3–5.6 V), +5V, 3.3V | **22 µF 25 V X5R 0805 C45783** | Basic | 1206 → 0805 | alt: C12891 22 µF 25 V 1206 (keeps footprint; class not confirmed) |
| R1 | 150 Ω 1206 C17917 | 4–20 mA sense (60 mW @ 20 mA) | **150 Ω 0603 C22808** | Basic | 1206 → 0603 | 60 % of 0.1 W rating |
| R8 | 169 k C22817 | AP63300 FB top (VFB 0.8 V), R9 = 30 k | **180 k C22827** | Basic | none | Vout 5.31 → **5.60 V**; +5V after SS34 ≈ 5.2 V. Already on BOM |
| R14, R15 | 110 k 0805 thin film C351619 | VIN_SENSE divider top | **100 k 0603 C25803** | Basic | 0805 → 0603 | already on BOM |
| R16 | 20.0 k 0805 thin film C328439 | VIN_SENSE divider bottom | **20 k 0603 C4184** | Preferred | 0805 → 0603 | ratio 1/12 → **1/11**: firmware Vin = Vadc × 11; 24 V → 2.18 V, FS 36.3 V; 1 % parts → calibrate if needed |

Not swapped (kept Extended for now)
- C1, C4 10 µF 50 V 1210 (24 V rails): no Basic 50 V 10 µF confirmed. Candidates C77092 (Murata 1206) /
  C170075 (FH 1206) — class not shown on page; check in plugin. Do not drop below 35 V rating.
- L1 4.7 µH SWPA5040S: buck inductor, keep (saturation/DCR matter).
- F1 MF-MSMF050-2: candidate BSMD1812-050-60V C883142 (same 1812, 0.5 A hold, 60 V) — class unclear.

Result: 8 Extended → Basic/Preferred ≈ $24 per order saved. With the 6 THT parts hand-soldered, ≈ $40–45.

## Implemented 2026-10-05
- Schematic fields (Value/Footprint/LCSC/Description/MPN) updated for D2, D3, D4, D6, C10, C11, C14, C15,
  R1, R8, R14, R15, R16. Backup: kicad/FCI-SAMD51-Universal-Controller.kicad_sch.bak-20261005-bomswap
- New BOM: kicad/jlcpcb/production_files/BOM-FCI-SAMD51-Universal-Controller-v3.csv (82 placements, 43 lines;
  includes R24 = C17901). Extended unique parts 27 -> 19.
- TODO in KiCad: Update PCB from Schematic (footprints D2/D4 SMB->SMA, C10/11/14/15 1206->0805,
  R1 1206->0603, R14/15/16 0805->0603), re-route, DRC, regenerate CPL.
- TODO firmware: VIN_SENSE scale = x11 (was x12).
- Note: R1 description previously claimed 0.1% thin film (TE RP73D2B150RBTDF) but its LCSC was C17917
  (1% thick film) - the old BOM was already 1%. If 4-20 mA accuracy matters, a 0.1% part is a deliberate
  Extended exception.
- Decision: 4-20 mA needs repeatability, not absolute accuracy; 3-point field calibration absorbs tolerance.
  R1 = C22808 (1 %, ±100 ppm/°C) accepted. Residual: ambient tempco ≈ ±0.1 % per 10 °C; self-heating at
  20 mA (60 mW) is repeatable and handled by the 3-point cal.
- Revision: R8/R9 changed to **150 k C22807 / 27 k C22967** (both Preferred). 180k/30k (5.60 V) put +5V up to
  ~5.45 V at light load (SS34 Vf ~0.15 V) — too close to OPA2340 (U2) 5.5 V absolute max on +5V.
  New: Vout = 0.8 × (1 + 150/27) = 5.24 V nominal; worst case (VFB ±1.5 %, 1 % resistors) ≈ 5.41 V on BUCK_RAW,
  +5V ≤ ~5.26 V at no load, ~4.85–5.05 V typical. Other +5V loads: AP2112K (6 V max), THVD2450 VCC, LED1, buzzer.
