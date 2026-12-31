// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// What each D-menu (diagnostics) value is, in plain words, for the dump and saved-dump screens (2026-11-19, user).
// Source: FCI cal procedure 19EN000050 Appendix 7 "Diagnostics List & Descriptions" and the ST51A/ST75A IOM
// (06EN003426) CLI table. Entries marked INFERRED in the comment are our reading (from the name, units or value),
// not FCI's words: check them with FCI before relying on them.  About 90 characters max (two lines on screen).
// Publishing (user, 2026-11-19): fine. These are the field names customers see on their own meters, described in our
// own words; the procedure document itself is not in this repo.
// Keys: the label lower-cased, letters, digits and '[' only; an indexed label (C1[3]) matches its stem ("c1[").
#pragma once
#include <string.h>
#include <ctype.h>

struct St51Help { const char *key, *text; };
static const St51Help ST51_HELP[] = {
  { "swversion",    "Meter firmware version." },
  { "userdataswversion", "Meter firmware version." },
  { "flowfactor",   "Converts the meter's internal SFPS to the customer's flow units." },
  { "cminflow",     "Lowest flow of the range (4 mA), in customer units." },
  { "cmaxflow",     "Highest flow of the range (20 mA), in customer units." },
  { "engunits",     "Flow units shown (SCFM, NCMH, LB/H ...)." },
  { "linesize0",    "Pipe inside diameter (round pipe), or duct width." },
  { "linesize1",    "Duct height. 0 for a round pipe." },
  { "cmintemp",     "Lowest temperature of the range, customer units." },
  { "cmaxtemp",     "Highest temperature of the range, customer units." },
  { "minflow",      "Lowest calibrated flow, in SFPS (used internally)." },
  { "maxflow",      "Highest calibrated flow (120 %), in SFPS (used internally)." },
  { "density",      "Gas density, lb/ft3. Used only for mass flow units." },
  { "c1[",          "Curve fit, low-flow segment: polynomial coefficient. Must match the cal file." },
  { "coeff1[",      "Curve fit, low-flow segment: polynomial coefficient. Must match the cal file." },
  { "breakpt",      "Where the curve fit switches from the first segment (C1) to the second (C2)." },
  { "c2[",          "Curve fit, high-flow segment: polynomial coefficient. Must match the cal file." },
  { "coeff2[",      "Curve fit, high-flow segment: polynomial coefficient. Must match the cal file." },
  { "drmin",        "Delta R at the high-flow end (5 % below). Below this the meter reads over range." },
  { "deltarmin",    "Delta R at the high-flow end (5 % below). Below this the meter reads over range." },
  { "drmax",        "Delta R at the low-flow end (5 % above). Above this the meter reads zero." },
  { "deltarmax",    "Delta R at the low-flow end (5 % above). Above this the meter reads zero." },
  { "calref",       "Sensor RTD resistance (ohms) at the calibration temperature, e.g. 1082 at 70 F." },
  { "processdegf",  "Process temperature now, F." },                              // INFERRED (name)
  { "internaldegf", "Electronics temperature now, F." },                          // INFERRED (name)
  { "tcslp",        "Temperature compensation coefficient (from the EDS sheet)." },
  { "tcslp0",       "Temperature compensation coefficient, used with Tcslp. 0 for default comp." },
  { "tcslp2",       "Temperature compensation coefficient, normally 0." },
  { "totmenu",      "Totalizer menu on or off." },
  { "totflag",      "Totalizer running or not." },
  { "totalizer",    "Total flow counted so far (last saved value)." },
  { "rollovercnt",  "How many times the totalizer has rolled over past its maximum." },
  { "fixptflag",    "Totalizer counts in thousands (for very large flows)." },
  { "pulsefactor",  "Pulses per flow unit on the pulse output (0.001 to 1000)." },
  { "pulseout",     "Pulse / alarm outputs: source or sink, pulse or level." },
  { "hours",        "Hours the totalizer has been running." },
  { "sampleperiod", "Pulse output update time, seconds." },
  { "pulsewidth",   "Not used (left over from older firmware)." },
  { "actrslope",    "Active sensor: A/D to ohms, slope (set at the factory normalization)." },
  { "drslope",      "Active sensor: A/D to ohms, slope (set at the factory normalization)." },
  { "actroffset",   "Active sensor: A/D to ohms, offset (set at the factory normalization)." },
  { "droffset",     "Active sensor: A/D to ohms, offset (set at the factory normalization)." },
  { "actrohmadj",   "Active sensor: ohms trim. Normally 0." },
  { "refrslope",    "Reference sensor: A/D to ohms, slope (set at the factory normalization)." },
  { "refroffset",   "Reference sensor: A/D to ohms, offset (set at the factory normalization)." },
  { "refrohmadj",   "Reference sensor: ohms trim. Normally 0." },
  { "spanidac0",    "Output 1, flow: DAC count for 20 mA (set with Output trim L)." },
  { "spandac0",     "Output 1, flow: DAC count for 20 mA (set with Output trim L)." },
  { "zeroidac0",    "Output 1, flow: DAC count for 4 mA (set with Output trim L)." },
  { "zerodac0",     "Output 1, flow: DAC count for 4 mA (set with Output trim L)." },
  { "spanidac1",    "Output 2, flow: DAC count for 10 V (or 20 mA)." },
  { "spandac1",     "Output 2, flow: DAC count for 10 V (or 20 mA)." },
  { "zeroidac1",    "Output 2, flow: DAC count for 0 V (or 4 mA)." },
  { "zerodac1",     "Output 2, flow: DAC count for 0 V (or 4 mA)." },
  { "twodac0",      "Output 1: DAC count for 8 mA (check point)." },               // INFERRED (value: 1/4 of span)
  { "threedac0",    "Output 1: DAC count for 12 mA (check point)." },              // INFERRED (value: 1/2 of span)
  { "fourdac0",     "Output 1: DAC count for 16 mA (check point)." },              // INFERRED (value: 3/4 of span)
  { "tspanidac0",   "Output 1, temperature: DAC count for 20 mA." },
  { "tspandac0",    "Output 1, temperature: DAC count for 20 mA." },
  { "tzeroidac0",   "Output 1, temperature: DAC count for 4 mA." },
  { "tzerodac0",    "Output 1, temperature: DAC count for 4 mA." },
  { "tspanidac1",   "Output 2, temperature: DAC count for 10 V (or 20 mA)." },
  { "tspandac1",    "Output 2, temperature: DAC count for 10 V (or 20 mA)." },
  { "tzeroidac1",   "Output 2, temperature: DAC count for 0 V (or 4 mA)." },
  { "tzerodac1",    "Output 2, temperature: DAC count for 0 V (or 4 mA)." },
  { "state0",       "Alarm / pulse output 0: switches High to Low or Low to High." },
  { "switchpt0",    "Alarm 0 set point, customer units (default 10 SFPS)." },
  { "state1",       "Alarm / pulse output 1: switches High to Low or Low to High." },
  { "switchpt1",    "Alarm 1 set point, customer units (default 10 SFPS)." },
  { "kfactor1",     "Field correction factor (F menu): polynomial term applied to the flow." },
  { "kfactor2",     "Field correction factor (F menu): straight multiplier on the flow. 1 = none." },
  { "kfactor3",     "Field correction factor (F menu): polynomial term applied to the flow." },
  { "kfactor4",     "Field correction factor (F menu): polynomial term applied to the flow." },
  { "acttslope[",   "Active sensor temperature compensation: slope, one per temperature band." },
  { "reftslope[",   "Reference sensor temperature compensation: slope, one per temperature band." },
  { "acttoffst[",   "Active sensor temperature compensation: offset, one per temperature band." },
  { "reftoffst[",   "Reference sensor temperature compensation: offset, one per temperature band." },
  { "ifactorlim",   "Limit for the circuit-board temperature correction (I Factor)." },   // INFERRED (name; App. 7 has IFactor1/2)
  { "ifactor",      "Circuit-board temperature correction (set at the factory)." },
  { "ifactor1",     "Circuit-board temperature correction (set at the factory)." },
  { "ifactor2",     "Circuit-board temperature correction (set at the factory)." },
  { "tempflag",     "Show temperature with flow and total." },
  { "outmode",      "What outputs 1 and 2 carry: flow or temperature, mA or V (V menu)." },
  { "namurmode",    "NAMUR NE43: on a sensor fault, drive the 4-20 mA to a fault level." },
  { "drnamurmin",   "NAMUR: Delta R below this counts as a sensor fault." },        // INFERRED (name)
  { "drnamurmax",   "NAMUR: Delta R above this counts as a sensor fault." },        // INFERRED (name)
  { "boxcarmax",    "Averaging filter length that smooths spikes (3 to 100, default 100)." },
  { "hartdamping",  "HART output response time, seconds (0.1 to 100)." },
  { "rtdslp385",    "Sensor RTD type: ON = 0.00385 (current), OFF = 0.00375 (older)." },
  { "heaterdac",    "Sensor heater drive setting (DAC count)." },
  { "htrcuradj",    "Heater current adjust. Normally 0." },
  { "refcuradj",    "Reference sensor current adjust. Normally 0." },             // INFERRED (name)
  { "ofrange",      "Show flow as % of full scale instead of flow units (Z menu)." },
  { "lcdmultiplier","Local display scaling: x1, /1000, x1000 or /1,000,000 (Z menu)." },
  { "username",     "Firmware variant. FCI = standard." },
  { "shoporder",    "FCI shop order number (on the EDS)." },
  { "serial",       "FCI serial number (on the EDS)." },
  { "serialno",     "FCI serial number (on the EDS)." },
  { "model",        "Model number." },
  { "userarea",     "Which set is shown: USER (default) or FACTORY." },
  { "dmenu",        "Start of the diagnostics list (heading, not a value)." },
};

// The help text for a label, or nullptr.
inline const char *st51Help(const char *label) {
  char k[24]; size_t n = 0;
  for (const char *p = label; *p && n + 1 < sizeof k; p++) {
    char c = *p;
    if (isalnum((unsigned char)c)) k[n++] = (char)tolower((unsigned char)c);
    else if (c == '[') { k[n++] = '['; break; }              // indexed: match the stem
  }
  k[n] = 0;
  for (const St51Help &h : ST51_HELP) if (!strcmp(h.key, k)) return h.text;
  return nullptr;
}
