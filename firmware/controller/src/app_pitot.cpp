// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Pitot check: a one-point sanity check of a flow meter against a pitot tube, before spending more time on the job.
// The technician enters the site data and the meter reading with the knob, then goes to the live page: pitot dP on the left, the
// flow it means on the right, worked out again at every click.  He turns the dP to what the manometer shows, wherever the pitot
// tube is, and sees at once if the meter is in the right place.  One point, not a traverse.  Hold the knob for the details page.
// Nothing is read from or sent to a meter.  The arithmetic is in pitot_math.h.  The site data is kept through power-off.
#include "app.h"
#include "pitot_math.h"
#include "ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {
using namespace pitot;

enum Screen : uint8_t { SC_LIST, SC_EDIT, SC_LIVE, SC_RESULT };
enum LiveSel : uint8_t { L_DP, L_UNIT, L_METER, N_LIVE };       // what the knob turns on the live page
uint8_t liveSel = L_DP;
enum Row : uint8_t { R_UNITS, R_GAS_, R_CH4, R_CO2, R_O2, R_BAL, R_H2O, R_MW, R_TEMP, R_LINE, R_BARO, R_DP, R_TYPE, R_COEF, R_PROFILE, R_SHAPE, R_DIM1, R_DIM2, R_UNIT, R_NORM, R_METER,
                     R_RESULT, R_NEW };
Screen screen = SC_LIST;
uint8_t rows[R_NEW + 1], nRows = 0, sel = 0, top = 0;           // the rows that apply to this gas and duct
float editV = 0;                                         // value being edited, in screen units (or the choice index)
bool dirty = false;

Site &site() { return board::settings().pitot; }

void buildRows() {
  const Site &s = site(); nRows = 0;
  for (uint8_t r = R_UNITS; r <= R_NEW; r++) {
    if (r >= R_CH4 && r <= R_BAL && s.gas != G_BIOGAS) continue;
    if (r == R_H2O && s.gas == G_CUSTOM) continue;
    if (r == R_DIM2 && !s.rect) continue;
    if (r == R_DP) continue;                              // belongs to the live page
    if (r == R_NORM && !unitIsNormal(s.unit) && !unitIsNormal(liveUnit(s))) continue;
    rows[nRows++] = r;
  }
}

// ---- numbers: screen units <-> the stored SI value
struct Num { const char *unit; int dec; float lo, hi, scale, offset; };   // screen = SI x scale + offset
Num numFor(uint8_t r) {
  const bool m = site().metric;
  switch (r) {
    case R_CH4: case R_CO2: case R_O2: return { "%", 1, 0, 100, 1, 0 };
    case R_H2O:     return { "%", 1, 0, 60, 1, 0 };
    case R_MW:      return { "", 2, 1, 200, 1, 0 };
    case R_TEMP:    return m ? Num{ "C", 0, -70, 1000, 1, 0 } : Num{ "F", 0, -100, 1800, 1.8f, 32 };
    case R_LINE:    return m ? Num{ "kPa g", 2, -90, 10000, 1, 0 } : Num{ "inH2O", 2, -400, 40000, 1000 / PA_INWC, 0 };
    case R_BARO:    return m ? Num{ "kPa a", 1, 50, 110, 1, 0 } : Num{ "inHg", 2, 15, 33, 1000 / PA_INHG, 0 };
    case R_DP:      return m ? Num{ "Pa", 1, 0, 25000, 1, 0 } : Num{ "inH2O", 3, 0, 100, 1 / PA_INWC, 0 };
    case R_COEF:    return { "", 3, 0.5f, 1.2f, 1, 0 };
    case R_PROFILE: return { "", 2, 0.5f, 1.2f, 1, 0 };
    case R_DIM1: case R_DIM2: return m ? Num{ "mm", 1, 0, 10000, 1000, 0 } : Num{ "in", 3, 0, 400, 1 / M_IN, 0 };
    default:        return { unitName(site().unit), site().unit == U_SCFH || site().unit == U_SCFD || site().unit == U_NCMD ? 0 : 1, 0, 9999999, 1, 0 };   // R_METER
  }
}
float *slot(uint8_t r) {
  Site &s = site();
  switch (r) {
    case R_CH4: return &s.ch4;     case R_CO2: return &s.co2;       case R_O2: return &s.o2;       case R_H2O: return &s.h2o;
    case R_MW: return &s.mw;         case R_TEMP: return &s.tempC;  case R_LINE: return &s.lineKPa;
    case R_BARO: return &s.baroKPa; case R_DP: return &s.dpPa;      case R_COEF: return &s.coef;   case R_PROFILE: return &s.profile;
    case R_DIM1: return &s.dim1;   case R_DIM2: return &s.dim2;     default: return &s.meter;
  }
}
float snap(const Num &n, float v) { const float g = powf(10.0f, (float)n.dec); return roundf(v * g) / g; }

// ---- choices
constexpr float TYPE_K[3] = { 1.00f, 0.84f, 0.81f };     // L type, S type, straight 3 ft (FCI); the 4th choice is any other K
uint8_t typeNow() { for (uint8_t i = 0; i < 3; i++) if (fabsf(site().coef - TYPE_K[i]) < 0.0005f) return i; return 3; }
uint8_t choiceCount(uint8_t r) { return r == R_UNITS || r == R_SHAPE || r == R_BAL || r == R_NORM ? 2 : r == R_TYPE ? 4 : r == R_GAS_ ? N_GAS : r == R_UNIT ? N_UNIT : 0; }
const char *choiceText(uint8_t r, uint8_t i) {
  switch (r) {
    case R_UNITS: return i ? "Metric" : "US";
    case R_SHAPE: return i ? "Rectangular" : "Round";
    case R_BAL:   return i ? "Air" : "Nitrogen";
    case R_NORM:  return i ? "0 C" : "21.1 C";
    case R_TYPE:  return i == 0 ? "L type" : i == 1 ? "S type" : i == 2 ? "Straight 3 ft" : "Other";
    case R_GAS_:  return gasInfo(i).name;
    default:      return unitName(i);
  }
}
uint8_t choiceNow(uint8_t r) { const Site &s = site(); return r == R_UNITS ? s.metric : r == R_SHAPE ? s.rect : r == R_BAL ? s.balAir : r == R_NORM ? s.norm0 : r == R_TYPE ? typeNow() : r == R_GAS_ ? s.gas : s.unit; }

const char *rowName(uint8_t r) {
  switch (r) {
    case R_UNITS: return "Units";        case R_GAS_: return "Gas";         case R_CH4: return "CH4";           case R_CO2: return "CO2";
    case R_O2: return "O2";              case R_BAL: return "Balance";      case R_H2O: return "Moisture";      case R_MW: return "Mol. weight";
    case R_TEMP: return "Line temp";      case R_LINE: return "Line press";  case R_BARO: return "Barometer";    case R_DP: return "Pitot DP";
    case R_TYPE: return "Pitot type";    case R_COEF: return "Pitot K";   case R_PROFILE: return "Profile";  case R_SHAPE: return "Duct";
    case R_DIM1: return site().rect ? "Width" : "Line I.D.";               case R_DIM2: return "Height";
    case R_UNIT: return "Meter unit";    case R_NORM: return "Normal is at";    default: return "Meter reads";
  }
}
void rowValue(uint8_t r, char *b, size_t n) {
  const Site &s = site();
  if (choiceCount(r)) { snprintf(b, n, "%s", choiceText(r, choiceNow(r))); return; }
  const Num u = numFor(r);
  const float v = r == R_MW ? molWeight(s) : *slot(r);
  if ((r == R_METER && v < 0) || ((r == R_DP || r == R_DIM1 || r == R_DIM2) && v <= 0)) { strncpy(b, "enter", n); return; }
  snprintf(b, n, "%.*f %s", u.dec, v * u.scale + u.offset, u.unit);
}

// ---- the list: the same rows as the other product menus (ui.cpp), without keeping the text in RAM
constexpr int16_t Y0 = ui::HEADER_H + 8, ROW_H = 34; constexpr uint8_t VISIBLE = 5;
void drawList() {
  ui::tft.fillRect(0, Y0, ui::W, VISIBLE * ROW_H, ui::BG);
  for (uint8_t i = top; i < nRows && i < top + VISIBLE; i++) {
    const int16_t y = Y0 + (i - top) * ROW_H; const bool on = i == sel; const uint8_t r = rows[i];
    ui::tft.fillRoundRect(8, y, ui::W - 16, ROW_H - 5, 5, on ? ui::ACCENT : ui::PANEL);
    if (r == R_RESULT || r == R_NEW) {
      ui::put(ui::FNT_BOLD, 8, y, ui::W - 16, ROW_H - 5, r == R_NEW ? "New site" : "Go live", on ? ui::FG : r == R_NEW ? 0xC618 : ui::OK, ui::AL_CENTER);
      continue;
    }
    char v[24]; rowValue(r, v, sizeof v);
    const bool missing = !strcmp(v, "enter");
    ui::put(ui::FNT_BOLD, 16, y, 144, ROW_H - 5, rowName(r), on ? ui::FG : ui::DIM);
    const int16_t vw = ui::W - 146 - 16;
    ui::put(ui::textWidth(ui::FNT_BOLD, v) > vw ? ui::FNT_TEXTB : ui::FNT_BOLD, 146, y, vw, ROW_H - 5, v, missing ? ui::WARN : ui::FG, ui::AL_RIGHT);
  }
  if (top > 0) ui::tft.fillTriangle(ui::W - 7, Y0 + 8, ui::W - 1, Y0 + 8, ui::W - 4, Y0 + 2, ui::DIM);
  if (top + VISIBLE < nRows) { const int16_t yb = Y0 + VISIBLE * ROW_H - 8; ui::tft.fillTriangle(ui::W - 7, yb, ui::W - 1, yb, ui::W - 4, yb + 6, ui::DIM); }
}
void selectRow(int i) {
  if (i < 0) i = 0;
  if (i >= nRows) i = nRows - 1;
  sel = (uint8_t)i;
  if (sel < top) top = sel;
  if (sel >= top + VISIBLE) top = sel - VISIBLE + 1;
}
void showList() {
  screen = SC_LIST; board::led(board::col::OFF);
  buildRows(); selectRow(sel);
  ui::clear(); ui::header("Pitot check", "SITE DATA", ui::OK);
  drawList();
  ui::status("Push: change   Hold: go live");
}

// ---- editor
const char *help(uint8_t r) {
  switch (r) {
    case R_GAS_:    return "Any other gas: pick Custom, then set its mol. weight.";
    case R_CH4:     return "% by volume, dry. The rest goes to CO2, O2 and the balance.";
    case R_CO2: case R_O2: return "% by volume, dry.";
    case R_BAL:     return "What makes up the rest to 100 %.";
    case R_H2O:     return "Water vapour in the gas, % by volume. 0 if you do not know it.";
    case R_TYPE:    return "L type K 1.00, S type 0.84, straight 3 ft 0.81.";
    case R_MW:      return "Changing this sets the gas to Custom.";
    case R_TEMP:    return "Gas temperature at the pitot tube.";
    case R_LINE:    return "Static pressure in the line, gauge. Minus for suction.";
    case R_BARO:    return "Local pressure at the site, not corrected to sea level.";
    case R_DP:      return "Velocity pressure: the pitot's high side minus its low side.";
    case R_COEF:    return "The K factor on the pitot tube or its paperwork.";
    case R_PROFILE: return "1.00 = pitot at the meter's own spot. 0.90 = pitot in the centre, meter shows the average.";
    case R_DIM1: case R_DIM2: return "Inside size. Needed only for flow units, not for velocity.";
    case R_UNIT:    return "S units are at 70 F, 14.7 psia. For N units the next line asks.";
    case R_NORM:    return "21.1 C on the GF90, ST51 and ST80. Some newer meters use 0 C: 7 % apart, so check the meter's manual.";
    case R_METER:   return "What the meter shows right now.";
    default:        return "";
  }
}
void drawEdit() {
  const uint8_t r = rows[sel]; char b[24];
  if (choiceCount(r)) {
    ui::put(ui::FNT_BIG, 8, 56, 304, 54, choiceText(r, (uint8_t)editV), ui::FG, ui::AL_CENTER, ui::BG);
    if (r == R_TYPE && (uint8_t)editV < 3) { snprintf(b, sizeof b, "K %.2f", TYPE_K[(uint8_t)editV]); ui::put(ui::FNT_BOLD, 8, 112, 304, 26, b, ui::DIM, ui::AL_CENTER, ui::BG); }
    else if (r == R_TYPE) ui::tft.fillRect(8, 112, 304, 26, ui::BG);
    if (r == R_GAS_) {
      Site t = site(); t.gas = (uint8_t)editV; snprintf(b, sizeof b, "Mol. weight %.2f", molWeight(t));
      ui::put(ui::FNT_BOLD, 8, 112, 304, 26, b, ui::DIM, ui::AL_CENTER, ui::BG);
    }
    return;
  }
  const Num u = numFor(r);
  snprintf(b, sizeof b, "%.*f", u.dec, editV);
  ui::put(ui::FNT_HUGE, 8, 56, 304, 54, b, ui::FG, ui::AL_CENTER, ui::BG);
}
void startEdit() {
  const uint8_t r = rows[sel]; screen = SC_EDIT;
  ui::clear(); ui::header(rowName(r), "", ui::OK);
  if (choiceCount(r)) { editV = choiceNow(r); ui::status("Turn: choose   Push: OK   Panel: cancel"); }
  else {
    const Num u = numFor(r); float v = r == R_MW ? molWeight(site()) : *slot(r);
    if (r == R_METER && v < 0) v = 0;
    editV = snap(u, v * u.scale + u.offset);
    ui::put(ui::FNT_BOLD, 8, 112, 304, 26, u.unit, ui::DIM, ui::AL_CENTER);
    ui::status("Spin faster: bigger steps   Push: OK");
  }
  drawEdit();
  ui::wrap(ui::FNT_TEXT, 12, 146, 296, 18, 3, help(r), 0xC618);
}
float turned(const Num &u, float value, const board::Event &e) {
  const float g = powf(10.0f, (float)-u.dec);
  const float step = g * (e.rate > 40 ? 1000.0f : e.rate > 25 ? 100.0f : e.rate > 12 ? 10.0f : 1.0f);
  const float v = snap(u, value + e.clicks * (step > (u.hi - u.lo) / 10 ? (u.hi - u.lo) / 10 : step));   // never the whole range in ten clicks or fewer
  return v < u.lo ? u.lo : v > u.hi ? u.hi : v;
}
void acceptEdit() {
  const uint8_t r = rows[sel]; Site &s = site(); const uint8_t i = (uint8_t)editV;
  switch (r) {
    case R_UNITS: s.metric = i; break;
    case R_SHAPE: s.rect = i; break;
    case R_BAL:   s.balAir = i; break;
    case R_NORM:  s.norm0 = i; break;
    case R_TYPE:  if (i < 3) s.coef = TYPE_K[i]; break;                                            // Other: keep K, set it on the next line
    case R_GAS_:  if (i == G_CUSTOM && s.gas != G_CUSTOM) s.mw = molWeight(s); s.gas = i; break;   // start from the gas just left
    case R_UNIT:  if (i != s.unit) s.meter = -1; s.unit = i; break;                                // the old number was in the old unit
    default: {
      const Num u = numFor(r);
      if (r == R_MW) { if (editV == snap(u, molWeight(s))) break; s.gas = G_CUSTOM; }              // looked, did not change it
      *slot(r) = (editV - u.offset) / u.scale;
      if (r == R_CH4 || r == R_CO2 || r == R_O2) {                                                 // never over 100 %: the others give way
        float *const o[2] = { r == R_CO2 ? &s.ch4 : &s.co2, r == R_O2 ? &s.ch4 : &s.o2 };
        for (int k = 0; k < 2; k++) { const float over = s.ch4 + s.co2 + s.o2 - 100.0f; if (over > 0) *o[k] = *o[k] > over ? *o[k] - over : 0; }
      }
    }
  }
  dirty = true;
  buildRows();
  for (uint8_t k = 0; k < nRows; k++) if (rows[k] == r) sel = k;
  selectRow(sel + 1);                                    // on to the next line: push, turn, push walks down the page
  showList();
}

// ---- live page
void number(char *b, size_t n, float v, const char *unit) { snprintf(b, n, "%.*f %s", v < 1000 ? 1 : 0, v, unit); }
// The biggest of the fonts that fits.
void fit(int16_t x, int16_t y, int16_t w, int16_t h, const char *t, uint16_t c, uint16_t bg) {
  const ui::Font F[] = { ui::FNT_HUGE, ui::FNT_BIG, ui::FNT_BOLD, ui::FNT_TEXTB };
  uint8_t i = 0; while (i < 3 && ui::textWidth(F[i], t) > w) i++;
  ui::put(F[i], x, y, w, h, t, c, ui::AL_CENTER, bg);
}
void liveBox(int16_t x, const char *name, const char *value, const char *unit, bool nameOn, bool unitOn) {
  const uint16_t bg = nameOn ? ui::ACCENT : ui::PANEL;
  ui::tft.fillRoundRect(x, 30, 152, 92, 6, bg);
  ui::put(ui::FNT_TEXTB, x + 4, 33, 144, 18, name, nameOn ? ui::FG : ui::DARK_YELLOW, ui::AL_CENTER);
  fit(x + 5, 52, 142, 42, value, ui::FG, bg);
  if (unitOn) ui::tft.fillRoundRect(x + 8, 95, 136, 25, 5, ui::ACCENT);
  ui::put(ui::FNT_BOLD, x + 8, 95, 136, 25, unit, nameOn || unitOn ? ui::FG : 0xC618, ui::AL_CENTER);
}
void verdictLed(Verdict v) {
  board::led(v == V_GOOD ? board::col::GREEN : v == V_OFF ? board::col::RED : v == V_NO_METER ? board::col::BLUE : board::col::AMBER);
}
void drawLive() {
  const Site &s = site(); const Result r = solve(s); char v[24], f[24];
  const uint8_t lu = liveUnit(s); const Num d = numFor(R_DP);
  snprintf(v, sizeof v, "%.*f", d.dec, s.dpPa * d.scale + d.offset);
  liveBox(5, "Pitot dP", v, d.unit, liveSel == L_DP, false);
  const float q = toUnit(s, lu, r.vStd);
  if (r.verdict == V_BAD_DATA || (!unitIsVelocity(lu) && area(s) <= 0)) strcpy(f, "--"); else snprintf(f, sizeof f, "%.*f", q < 1000 ? 1 : 0, q);
  liveBox(163, "Pitot flow", f, unitName(lu), false, liveSel == L_UNIT);

  uint16_t c = ui::PANEL; const char *t = "";                          // the comparison
  switch (r.verdict) {
    case V_NEED_DP: t = "Turn to the pitot dP"; break;         case V_NEED_DUCT: t = "Need the line size"; c = ui::WARN; break;
    case V_BAD_DATA: t = "Check the site data"; c = ui::WARN; break;    case V_NO_METER: t = "No meter reading yet"; break;
    case V_LOW_DP: t = "dP too low to judge"; c = ui::WARN; break;      case V_GOOD: t = "Looks good"; c = ui::OK; break;
    case V_BORDER: t = "Borderline"; c = ui::WARN; break;               default: t = "Something is off"; c = ui::BAD; break;
  }
  const uint16_t tc = c == ui::WARN || c == ui::OK ? ui::BG : ui::FG;
  ui::tft.fillRoundRect(5, 126, 310, 30, 6, c);
  if (r.verdict >= V_GOOD) {
    ui::put(ui::FNT_BOLD, 15, 126, 200, 30, t, tc);
    if (fabsf(r.diffPct) > 999) strcpy(v, "> 999 %"); else snprintf(v, sizeof v, "%+.*f %%", fabsf(r.diffPct) < 99.95f ? 1 : 0, r.diffPct);
    ui::put(ui::FNT_BOLD, 212, 126, 95, 30, v, tc, ui::AL_RIGHT);
  } else ui::put(ui::FNT_BOLD, 15, 126, 290, 30, t, tc, ui::AL_CENTER);

  const bool on = liveSel == L_METER;                                  // the meter, and the velocity under it
  ui::tft.fillRoundRect(5, 160, 310, 23, 5, on ? ui::ACCENT : ui::BG);
  rowValue(R_METER, v, sizeof v);
  ui::put(ui::FNT_TEXTB, 12, 160, 130, 23, "Meter reads", on ? ui::FG : ui::DARK_YELLOW);
  ui::put(ui::textWidth(ui::FNT_BOLD, v) > 166 ? ui::FNT_TEXTB : ui::FNT_BOLD, 142, 160, 166, 23, v, s.meter < 0 && !on ? ui::WARN : ui::FG, ui::AL_RIGHT);
  const float k = s.metric ? 1.0f : 1.0f / M_FT;
  snprintf(v, sizeof v, "%.1f / %.1f", r.vAct * k, r.vStd * k);
  ui::tft.fillRect(5, 184, 310, 20, ui::BG);
  ui::put(ui::FNT_TEXTB, 12, 184, 130, 20, s.metric ? "AMPS / SMPS" : "AFPS / SFPS", ui::DARK_YELLOW);
  ui::put(ui::FNT_TEXTB, 146, 184, 162, 20, v, ui::FG, ui::AL_RIGHT);
  verdictLed(r.verdict);
}
void liveStatus() {
  ui::status(liveSel == L_DP ? "Turn: dP   Push: next   Hold: details" : liveSel == L_UNIT ? "Turn: unit   Push: next   Hold: details" : "Turn: meter   Push: next   Hold: details");
}
void showLive() {
  screen = SC_LIVE;
  ui::clear(); ui::header("Pitot check", "LIVE", ui::OK);
  drawLive(); liveStatus();
}
void turnLive(const board::Event &e) {
  Site &s = site();
  if (liveSel == L_UNIT) {
    if (e.type != board::EV_TURN) return;
    s.live = (uint8_t)((((int)liveUnit(s) + e.clicks) % N_UNIT + N_UNIT) % N_UNIT + 1); board::beep(2400, 3);
  } else {
    if (e.type != board::EV_FINE) return;
    const Num u = numFor(liveSel == L_DP ? R_DP : R_METER);
    if (liveSel == L_DP) s.dpPa = turned(u, snap(u, s.dpPa * u.scale), e) / u.scale;
    else s.meter = turned(u, s.meter < 0 ? 0 : s.meter, e);
  }
  dirty = true; drawLive();
}

// ---- details page
void line(int16_t y, const char *name, const char *v, uint16_t colour) {
  ui::put(ui::FNT_TEXTB, 12, y, 134, 20, name, ui::DARK_YELLOW);
  ui::put(ui::FNT_TEXTB, 146, y, 162, 20, v, colour, ui::AL_RIGHT);
}
char hintBuf[52];
const char *hintText(const Result &r) {
  switch (r.verdict) {
    case V_NEED_DUCT: return "The meter unit is a flow, so the duct size is needed.";
    case V_NEED_DP:   return "Enter the differential pressure from the pitot tube.";
    case V_BAD_DATA:  return "Line pressure or temperature is below absolute zero.";
    case V_LOW_DP:    return "Under 0.01 inH2O (2.5 Pa) a pitot tube tells you nothing.";
    default: break;
  }
  switch (r.hint) {
    case H_LOWDP: snprintf(hintBuf, sizeof hintBuf, "Low DP, so anything within %.0f %% counts as good.", r.limit); return hintBuf;
    case H_FAST:     return "Very fast flow: the pitot figure reads a little high.";
    case H_DENSE:    return "High pressure: real gas density can be off by a few %.";
    case H_ACTUAL:   return "Meter matches ACTUAL flow. Actual and standard mixed up?";
    case H_FT_M:     return "Off by 3.28: check feet and metres on the meter unit.";
    case H_MIN_HOUR: return "Off by 60: check per minute and per hour.";
    case H_ZERO:     return "Pitot sees flow, meter does not. Check power and wiring.";
    case H_LOW:      return "Meter low. Check line I.D. and gas in the setup, depth, flow arrow.";
    case H_HIGH:     return "Meter high. Check line I.D., a wet sensor, a plugged or turned pitot.";
    default: break;
  }
  if (r.verdict == V_GOOD) return "Meter and pitot agree. Good to go on.";
  if (r.verdict == V_BORDER) return "Close. Take the pitot reading again before going on.";
  return "Enter what the meter reads to compare.";
}
void showResult() {
  const Site &s = site(); const Result r = solve(s); char b[32], v[24];
  screen = SC_RESULT;
  uint16_t c = ui::WARN; const char *t = "";
  switch (r.verdict) {
    case V_NEED_DP: t = "Need the pitot DP"; break;       case V_NEED_DUCT: t = "Need the duct size"; break;
    case V_BAD_DATA: t = "Check the site data"; break;    case V_NO_METER: t = "Should read"; c = ui::ACCENT; break;
    case V_LOW_DP: t = "DP too low to judge"; break;      case V_GOOD: t = "Looks good"; c = ui::OK; break;
    case V_BORDER: t = "Borderline"; break;               default: t = "Something is off"; c = ui::BAD; break;
  }
  const bool dark = c == ui::WARN || c == ui::OK, compared = r.verdict >= V_GOOD;
  ui::clear(); ui::header("Pitot check", "DETAILS", ui::OK);
  ui::tft.fillRoundRect(8, 32, ui::W - 16, 36, 6, c);
  const uint16_t tc = dark ? ui::BG : ui::FG;
  if (compared) {
    ui::put(ui::FNT_BOLD, 18, 32, 200, 36, t, tc);
    if (fabsf(r.diffPct) > 999) snprintf(v, sizeof v, "> 999 %%"); else snprintf(v, sizeof v, "%+.*f %%", fabsf(r.diffPct) < 99.95f ? 1 : 0, r.diffPct);
    ui::put(ui::FNT_BOLD, 212, 32, 90, 36, v, tc, ui::AL_RIGHT);
  } else if (r.verdict == V_NO_METER) {
    ui::put(ui::FNT_BOLD, 18, 32, 142, 36, t, tc);
    number(v, sizeof v, r.expect, unitName(s.unit)); ui::put(ui::textWidth(ui::FNT_BOLD, v) > 140 ? ui::FNT_TEXTB : ui::FNT_BOLD, 162, 32, 140, 36, v, tc, ui::AL_RIGHT);
  } else ui::put(ui::FNT_BOLD, 18, 32, 284, 36, t, tc, ui::AL_CENTER);

  int16_t y = 70;
  if (r.vStd > 0) {
    if (r.expect > 0) { number(v, sizeof v, r.expect, unitName(s.unit)); line(y, "Should read", v, ui::FG); } else line(y, "Should read", "--", ui::DIM);
    y += 19;
    if (s.meter >= 0) number(v, sizeof v, s.meter, unitName(s.unit)); else strcpy(v, "not entered");
    line(y, "Meter reads", v, s.meter < 0 ? ui::DIM : compared ? (r.verdict == V_OFF ? ui::BAD : r.verdict == V_GOOD ? ui::OK : ui::WARN) : ui::FG); y += 19;
    const float f = s.metric ? 1.0f : 1.0f / M_FT;
    snprintf(b, sizeof b, "%.1f / %.1f", r.vAct * f, r.vStd * f); line(y, s.metric ? "AMPS / SMPS" : "AFPS / SFPS", b, ui::FG); y += 19;
    if (r.offset > 0 && r.offset < 1000) snprintf(b, sizeof b, "%.4f", r.offset); else strcpy(b, "--");
    line(y, "Offset factor", b, r.offset > 0 ? ui::FG : ui::DIM); y += 19;
    if (s.metric) snprintf(b, sizeof b, "%.3f kg/m3", r.rho); else snprintf(b, sizeof b, "%.4f lb/ft3", r.rho / KG_LB * M_FT * M_FT * M_FT);
    line(y, "Gas density", b, ui::FG); y += 21;
  } else y = 90;
  ui::wrap(ui::FNT_TEXT, 12, y, 298, 17, 2, hintText(r), 0x07FF);
  ui::status(r.verdict == V_NEED_DP || r.verdict == V_LOW_DP ? "Push: back to the live page" : r.verdict == V_NEED_DUCT ? "Push: enter the line size"
             : r.verdict == V_BAD_DATA ? "Push: check the data" : "Push: back to the live page", ui::DIM);
  verdictLed(r.verdict);
  if (r.verdict == V_GOOD) board::beep2(1200, 1800, 80, 30); else if (r.verdict == V_OFF) board::beep2(450, 450, 180, 80); else board::beep(1500, 40);
}

// ---------------------------------------------------------------- App hooks
void enter() {
  if (site().magic != SITE_MAGIC) site() = defaults();
  sel = top = 0; dirty = false;
  showList();
}
void leave() {
  board::led(board::col::OFF);
  if (dirty) { board::saveSettings(); dirty = false; }   // one flash write per visit, not one per line
}
void run() {}

void goTo(uint8_t r) { buildRows(); for (uint8_t k = 0; k < nRows; k++) if (rows[k] == r) selectRow(k); }

void input(board::Event e) {
  switch (screen) {
    case SC_LIST:
      if (e.type == board::EV_TURN) { const uint8_t was = sel; selectRow(sel + e.clicks); if (sel != was) { drawList(); board::beep(2400, 3); } }
      else if (e.type == board::EV_LONG) { board::beep(1800, 20); liveSel = L_DP; showLive(); }
      else if (e.type == board::EV_PRESS) {
        board::beep(1500, 30);
        if (rows[sel] == R_RESULT) { liveSel = L_DP; showLive(); break; }
        if (rows[sel] == R_NEW) { site() = defaults(site().metric); dirty = true; sel = top = 0; showList(); ui::status("Cleared: ready for a new site", ui::OK); }
        else startEdit();
      }
      break;
    case SC_EDIT: {
      const uint8_t n = choiceCount(rows[sel]);
      if (n && e.type == board::EV_TURN) { editV = (float)((((int)editV + e.clicks) % n + n) % n); drawEdit(); board::beep(2400, 3); }
      else if (!n && e.type == board::EV_FINE) { editV = turned(numFor(rows[sel]), editV, e); drawEdit(); }
      else if (e.type == board::EV_PRESS) { board::beep(1500, 30); acceptEdit(); }
      else if (e.type == board::EV_PANEL) { board::beep(900, 40); showList(); }
      break;
    }
    case SC_LIVE:
      if (e.type == board::EV_PRESS) { board::beep(1500, 30); liveSel = (liveSel + 1) % N_LIVE; drawLive(); liveStatus(); }
      else if (e.type == board::EV_LONG) showResult();
      else if (e.type == board::EV_PANEL) { board::beep(900, 40); showList(); }
      else turnLive(e);
      break;
    case SC_RESULT:
      if (e.type == board::EV_PRESS) {                     // straight to what is missing, else back to the live page
        const Verdict v = solve(site()).verdict;
        board::beep(1500, 30);
        if (v == V_NEED_DUCT || v == V_BAD_DATA) { goTo(v == V_NEED_DUCT ? R_DIM1 : R_TEMP); startEdit(); } else showLive();
      }
      else if (e.type == board::EV_PANEL) { board::beep(900, 40); showLive(); }
      break;
  }
}

}  // namespace

const App appPitot = { "Pitot check", enter, leave, run, input, []() { return screen == SC_LIST; } };
