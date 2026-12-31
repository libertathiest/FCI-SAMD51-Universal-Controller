// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Pitot check: the arithmetic, pure C++ (no Arduino calls) so it is tested on a PC (tests/pitot_math_test.cpp).
//
// Site data is kept in SI whatever units the screen shows:
//   density    rho  = P x MW / (R x T)                 P absolute, T kelvin, ideal gas
//   velocity   V    = C x K x sqrt(2 x DP / rho)       C pitot coefficient, K profile factor (average / measured point)
//   standard   Vstd = V x (P / Pstd) x (Tstd / T)      what a thermal mass flow meter reports
// The inputs follow FCI's Pitot Tube Survey / Pitot Tube Traverse Data forms, for one point instead of a traverse.
// Standard is FCI's: 70 F and 14.7 psia (1.01325 bar).  "Normal" units (NMPS, NCMH) depend on the meter: FCI's GF90 manual says 21.1 C
// ("Normal is the metric equivalent of Standard"), its newer data sheets say 0 C.  21.1 C is the default, Site::norm0 selects 0 C.
#pragma once
#include <math.h>
#include <stdint.h>

namespace pitot {

constexpr float R_GAS = 8.314463f, P_STD = 101325.0f, T_STD = 294.261f, T_NORM = 273.15f, KELVIN = 273.15f;
constexpr float PA_PSI = 6894.757f, PA_INWC = 249.089f, PA_INHG = 3386.39f, M_IN = 0.0254f, M_FT = 0.3048f, KG_LB = 0.45359237f;

enum Gas : uint8_t { G_AIR, G_BIOGAS, G_NATGAS, G_METHANE, G_CO2, G_N2, G_O2, G_ARGON, G_HYDROGEN, G_PROPANE, G_CUSTOM, N_GAS };
struct GasInfo { const char *name; float mw; };
constexpr float MW_CH4 = 16.043f, MW_CO2 = 44.010f, MW_O2 = 31.998f, MW_N2 = 28.014f, MW_AIR = 28.9644f, MW_H2O = 18.0153f;
inline const GasInfo &gasInfo(uint8_t g) {
  static const GasInfo G[N_GAS] = {
    { "Air", MW_AIR }, { "Biogas / mix", 0 }, { "Natural gas", 17.4f }, { "Methane", MW_CH4 }, { "CO2", MW_CO2 }, { "Nitrogen", MW_N2 },
    { "Oxygen", MW_O2 }, { "Argon", 39.95f }, { "Hydrogen", 2.016f }, { "Propane", 44.10f }, { "Custom", 0 } };
  return G[g < N_GAS ? g : 0];
}

enum MeterUnit : uint8_t { U_SFPS, U_SCFM, U_SCFH, U_SCFD, U_LBH, U_SMPS, U_SCMH, U_NMPS, U_NCMM, U_NCMH, U_NCMD, U_KGH, N_UNIT };
inline const char *unitName(uint8_t u) {
  static const char *const N[N_UNIT] = { "SFPS", "SCFM", "SCFH", "SCFD", "LB/H", "SMPS", "SCMH", "NMPS", "NCMM", "NCMH", "NCMD", "KG/H" };
  return N[u < N_UNIT ? u : 0];
}
inline bool unitIsNormal(uint8_t u) { return u >= U_NMPS && u <= U_NCMD; }
inline bool unitIsVelocity(uint8_t u) { return u == U_SFPS || u == U_SMPS || u == U_NMPS; }

constexpr uint32_t SITE_MAGIC = 0x50544F32;            // "PTO2": change it if Site changes shape
struct Site {
  uint32_t magic;
  uint8_t metric, gas, rect, unit;                     // screen units; Gas; duct shape; MeterUnit
  uint8_t balAir, norm0, live, pad;                              // biogas / mix: the balance is nitrogen (0) or air (1)
  float ch4, co2, o2;                                  // biogas / mix: % by volume, dry
  float h2o;                                           // % water vapour, any gas except G_CUSTOM
  float mw;                                            // G_CUSTOM: molecular weight, g/mol
  float tempC, lineKPa, baroKPa;                       // gas temperature; line pressure (gauge); barometer (absolute)
  float dpPa, coef, profile;
  float dim1, dim2;                                    // metres: diameter, or width and height; 0 = not entered
  float meter;                                         // the live reading, in `unit`; negative = not entered
};
inline Site defaults(bool metric = false) {
  Site s = { SITE_MAGIC, metric, G_AIR, 0, (uint8_t)(metric ? U_SMPS : U_SFPS), 0, 0, 0, 0, 60, 40, 0, 0, MW_AIR, (float)(metric ? 21.0 : 21.1111), 0, 101.325f,
             0, 1.0f, 1.0f, 0, 0, -1.0f };
  return s;
}

inline float molWeight(const Site &s) {
  if (s.gas == G_CUSTOM) return s.mw;                    // entered as it is, wet or dry
  float dry = gasInfo(s.gas).mw;
  if (s.gas == G_BIOGAS)
    dry = (s.ch4 * MW_CH4 + s.co2 * MW_CO2 + s.o2 * MW_O2 + (100.0f - s.ch4 - s.co2 - s.o2) * (s.balAir ? MW_AIR : MW_N2)) / 100.0f;
  return dry * (1.0f - s.h2o / 100.0f) + MW_H2O * s.h2o / 100.0f;
}
inline uint8_t liveUnit(const Site &s) { return s.live && s.live <= N_UNIT ? s.live - 1 : s.unit; }   // live page unit: 0 = the meter's
inline float area(const Site &s) { return s.rect ? s.dim1 * s.dim2 : 0.7853982f * s.dim1 * s.dim1; }

// Standard velocity (m/s) -> the meter's unit.  Flow units need the duct size (0 without it).
inline float toUnit(const Site &s, uint8_t u, float vStd) {
  const float q = vStd * area(s), rhoStd = P_STD * molWeight(s) / 1000.0f / (R_GAS * T_STD), ft3 = M_FT * M_FT * M_FT, n = s.norm0 ? T_NORM / T_STD : 1.0f;
  switch (u) {
    case U_SFPS: return vStd / M_FT;
    case U_SCFM: return q * 60.0f / ft3;
    case U_SCFH: return q * 3600.0f / ft3;
    case U_SCFD: return q * 86400.0f / ft3;
    case U_LBH:  return q * rhoStd * 3600.0f / KG_LB;
    case U_SMPS: return vStd;
    case U_SCMH: return q * 3600.0f;
    case U_NMPS: return vStd * n;
    case U_NCMM: return q * 60.0f * n;
    case U_NCMD: return q * 86400.0f * n;
    case U_NCMH: return q * 3600.0f * n;
    default:     return q * rhoStd * 3600.0f;          // KG/H
  }
}

enum Verdict : uint8_t { V_NEED_DP, V_NEED_DUCT, V_BAD_DATA, V_NO_METER, V_LOW_DP, V_GOOD, V_BORDER, V_OFF };
enum Hint : uint8_t { H_NONE, H_LOWDP, H_FAST, H_DENSE, H_ACTUAL, H_FT_M, H_MIN_HOUR, H_ZERO, H_LOW, H_HIGH };
constexpr float GOOD_PCT = 10.0f, BORDER_PCT = 20.0f;   // agreement limits of a one-point check
// Landfill and biogas lines are often down at 0.02 to 0.04 in H2O, so a low DP is still judged, but the limits are widened by
// what a 0.005 in H2O reading error does to the velocity.  Under 0.01 in H2O there is nothing to judge.
constexpr float LOW_DP_PA = 0.0099f * PA_INWC, DP_ERR_PA = 0.005f * PA_INWC;

struct Result {
  Verdict verdict; Hint hint;
  float rho, vAct, vStd;                               // kg/m3, m/s, m/s
  float expect;                                        // what the meter should read, in its unit (0 = duct size missing)
  float diffPct;                                       // (meter - expected) / expected: "Percent Reading Error" on the FCI form
  float offset;                                        // expected / meter: "FCI Unit Offset Factor"; 0 = no meter reading
  float limit;                                         // the "good" limit used, %
};

inline bool near(float a, float b, float pct) { return b != 0 && fabsf(a / b - 1.0f) * 100.0f <= pct; }

inline Result solve(const Site &s) {
  Result r = {}; r.hint = H_NONE;
  const float P = (s.baroKPa + s.lineKPa) * 1000.0f, T = s.tempC + KELVIN;
  if (P <= 0 || T <= 0 || molWeight(s) <= 0) { r.verdict = V_BAD_DATA; return r; }
  r.rho = P * molWeight(s) / 1000.0f / (R_GAS * T);
  if (!(s.dpPa > 0)) { r.verdict = V_NEED_DP; return r; }
  r.vAct = s.coef * s.profile * sqrtf(2.0f * s.dpPa / r.rho);
  const float act2std = (P / P_STD) * (T_STD / T);
  r.vStd = r.vAct * act2std;
  r.expect = toUnit(s, s.unit, r.vStd);
  if (s.dpPa > 0.06f * P) r.hint = H_FAST;              // about Mach 0.3: the simple formula starts to read high
  else if (P > 1.0e6f) r.hint = H_DENSE;                // over about 10 bar: not an ideal gas any more
  const float extra = 100.0f * DP_ERR_PA / (2.0f * s.dpPa);
  r.limit = GOOD_PCT + (extra > 1 ? extra : 0);
  if (!unitIsVelocity(s.unit) && area(s) <= 0) { r.verdict = V_NEED_DUCT; return r; }
  if (s.meter < 0) { r.verdict = s.dpPa < LOW_DP_PA ? V_LOW_DP : V_NO_METER; return r; }
  r.diffPct = (s.meter / r.expect - 1.0f) * 100.0f;
  r.offset = s.meter > 0 ? r.expect / s.meter : 0;
  if (s.dpPa < LOW_DP_PA) { r.verdict = V_LOW_DP; return r; }
  const float d = fabsf(r.diffPct);
  r.verdict = d <= r.limit ? V_GOOD : d <= r.limit + BORDER_PCT - GOOD_PCT ? V_BORDER : V_OFF;
  if (r.verdict != V_OFF) { if (extra > 5 && r.hint == H_NONE) r.hint = H_LOWDP; return r; }
  // Off: does it look like one of the usual slips?  (only when the slip would explain it within 5 %)
  const float k = s.meter / r.expect;
  if (k < 0.02f) r.hint = H_ZERO;
  else if (near(k, 1.0f / act2std, 5)) r.hint = H_ACTUAL;                        // meter = actual, not standard, flow
  else if (unitIsVelocity(s.unit) && (near(k, 1 / M_FT, 5) || near(k, M_FT, 5))) r.hint = H_FT_M;
  else if (near(k, 60, 5) || near(k, 1 / 60.0f, 5)) r.hint = H_MIN_HOUR;
  else if (r.diffPct < 0) r.hint = H_LOW;
  else r.hint = H_HIGH;
  return r;
}

}  // namespace pitot
