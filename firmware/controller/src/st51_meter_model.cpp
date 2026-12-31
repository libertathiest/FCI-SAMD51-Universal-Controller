// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#include "st51_meter_model.h"
#include "st51_demo_dump.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

namespace st51sim {

static const char *const UNIT_NAMES[13] = { "SFPS", "SCFM", "SCFH", "LB/H", "GPM", "SMPS", "NCMH", "NCMM", "KG/H", "LPM", "SCMH", "NMPS", "SCMM" };   // the real ST75 list (Z menu 2026-10-21)
static const char *MODE_MENU = "Mode?\r\n1=RS-232   2=Modbus\r\n3=HART     4=Config\r\n5=Update Firmware >";

Meter::Meter(const Config &cfg) : cfg_(cfg), state_(cfg.startAtLetterMenu ? S_LETTER : S_SILENT) { in_[0] = 0; }

const char *Meter::unitName() const { return UNIT_NAMES[units_ >= 0 && units_ < 13 ? units_ : 1]; }

void Meter::putc_(char c) { uint16_t n = (head_ + 1) % sizeof outq_; if (n != tail_) { outq_[head_] = c; head_ = n; } }
void Meter::put(const char *s) { while (*s) putc_(*s++); }
void Meter::prompt() { put("menu: >"); }

size_t Meter::take(char *out, size_t max, uint32_t nowMs) {
  tNow_ = nowMs;
  if (later_[0] && nowMs >= laterAt_) { put(later_); later_[0] = 0; }
  if (state_ == S_T && tStarted_ && (int32_t)(nowMs - tHold_) >= 0 && nowMs - lastT_ >= 500) { lastT_ = nowMs; tGroup(); }
  size_t n = 0;
  while (n < max && tail_ != head_) { out[n++] = outq_[tail_]; tail_ = (tail_ + 1) % sizeof outq_; }
  return n;
}

void Meter::tGroup() {
  float mid = 0.5f * (cmin_ + cmax_);
  float flow = mid * (0.6f + 0.35f * sinf(tNow_ / 7000.0f));
  total_ += flow / 120.0f;
  char b[100];
  snprintf(b, sizeof b, "\x1bL%.3f%*s%s \r\n%.1f   Degrees F \r\n%.1f%*s SCF\r\n", flow, 8, "", unitName(), 86.0f + 0.4f * sinf(tNow_ / 9000.0f), total_, 6, "");
  put(b);
}

void Meter::dPair(int i) {
  const char *name = ST51_DEMO_DUMP[i].name, *val = ST51_DEMO_DUMP[i].value;
  char v[32]; snprintf(v, sizeof v, "%s", val);
  // keep the Z-editable values consistent with the committed ones
  if (!strcmp(name, "Eng Units")) snprintf(v, sizeof v, "%s", unitName());
  else if (!strcmp(name, "Cmin Flow")) snprintf(v, sizeof v, "%.5f", cmin_);
  else if (!strcmp(name, "Cmax flow")) snprintf(v, sizeof v, "%.5f", cmax_);
  else if (!strcmp(name, "Line Size 0")) snprintf(v, sizeof v, "%.6f", line_);
  bool padded = !strcmp(name, "User Name") || !strncmp(name, "Shop Order", 10) || !strcmp(name, "Serial No.");
  char b[96];
  if (padded) {                                            // fixed-width text field, NUL padded, no leading space
    snprintf(b, sizeof b, "%s:  \r\n%s", name, v);
    put(b);
    for (size_t k = strlen(v); k < 14; k++) putc_('\0');
    putc_('>');
  } else {
    snprintf(b, sizeof b, "%s:  \r\n %s>", name, v);
    put(b);
  }
}

void Meter::feed(char c, uint32_t nowMs) {
  tNow_ = nowMs;
  if (state_ == S_STUCK) { if (c == '\r') put("\x1b" "04 @@@\r\n"); return; }   // nothing but a power cycle helps
  if (c == 0x1B) {                                            // ESC: back to the mode selection, whatever the mode
    inLen_ = 0; tStarted_ = false;
    state_ = S_MODE_MENU; in_[0] = 0;
    return;
  }
  if (state_ == S_SILENT) return;                              // HART / Modbus: not listening on RS-232
  if (state_ == S_L_TRIM && (c == 'U' || c == 'u' || c == 'P' || c == 'p')) {   // the trim acts on the key itself (getch), echo only
    if (c == 'U' || c == 'u') lDac_[lIdx_]++; else if (lDac_[lIdx_] > 0) lDac_[lIdx_]--;
    putc_(c); inLen_ = 0; return;
  }
  if (c == '\r' || c == '\n') {
    if (c == '\n' && inLen_ == 0 && state_ != S_T) return;     // ignore the LF of a CR LF pair
    in_[inLen_] = 0; inLen_ = 0;
    line(in_);
    return;
  }
  if (inLen_ < sizeof in_ - 1) {
    in_[inLen_++] = (c >= 'a' && c <= 'z') ? c - 32 : c;
    if (state_ != S_CLI_PASS && state_ != S_Z_PASS) putc_(in_[inLen_ - 1]);          // echo, except passcodes
  }
}

void Meter::zAsk() {
  char b[80];
  switch (zStage_) {
    case 0: snprintf(b, sizeof b, "\r\nCMinflow: %.7f\r\nChange? (Y/N)", cmin_); state_ = S_Z_ASK; break;
    case 1: put("\r\nMaximum flow: 101.57\r\nEnter to continue"); state_ = S_Z_CONT; return;
    case 2: snprintf(b, sizeof b, "\r\nCMaxflow: %.2f\r\nChange? (Y/N)", cmax_); state_ = S_Z_ASK; break;
    case 3: snprintf(b, sizeof b, "\r\nCMintemp (C): %.5f\r\nChange? (Y/N)", tmin_); state_ = S_Z_ASK; break;
    case 4: snprintf(b, sizeof b, "\r\nCMaxtemp (C): %.6f\r\nChange? (Y/N)", tmax_); state_ = S_Z_ASK; break;
    default: snprintf(b, sizeof b, "\r\nPercent of Range\r\nis: %s\r\nChange to %s?>", pct_ ? "ON" : "OFF", pct_ ? "OFF" : "ON"); state_ = S_Z_PCT; break;
  }
  put(b);
}
void Meter::zNext() { zStage_++; zAsk(); }

void Meter::line(const char *cmd) {
  switch (state_) {
    case S_MODE_MENU:
      if (!*cmd) { put(MODE_MENU); return; }
      if (!strcmp(cmd, "1")) { put("\r\nST51A/75A Pass Thru\r\n(ESC to exit)\r\n"); prompt(); state_ = S_LETTER; return; }
      if (!strcmp(cmd, "2") || !strcmp(cmd, "3")) { state_ = cfg_.silentOtherModes ? S_SILENT : S_MODE_MENU; return; }
      put("\r\n"); put(MODE_MENU); return;
    case S_LETTER:
      if (!*cmd) { put("\r\n"); prompt(); return; }
      if (!strcmp(cmd, "T")) { put("\r\n\x1bT\r\n"); state_ = S_T; tStarted_ = true; lastT_ = tNow_; tGroup(); return; }
      if (!strcmp(cmd, "D")) { put("\r\n\x1bTD Menu...\r\nUSER Area  \r\nChange it? >"); dIndex_ = -2; state_ = S_D;
        if (cfg_.dBannerTakesCr) { put("\r\nUSER Data\r\n"); dIndex_ = 0; dPair(dIndex_++); }
        return; }   // as recorded on the ST75: a banner first
      // (with dBannerTakesCr the CR of "D\r" has already answered the banner: the heading and first pair follow at once)
      if (!strcmp(cmd, "Y")) { put("\r\nEnter passcode:"); state_ = S_CLI_PASS; return; }
      if (!strcmp(cmd, "Z")) { put("\r\n\x1bTZ Menu...\r\nEnter Password \r\n#"); state_ = S_Z_PASS; return; }
      if (!strcmp(cmd, "L")) { put("\r\nEnter Password \r\n#"); state_ = S_L_PASS; return; }
      put("\r\n"); prompt(); return;
    case S_T:
      tStarted_ = false; put("\r\n"); prompt(); state_ = S_LETTER; return;
    case S_D:
      if (!strcmp(cmd, "Q")) { put("\r\n\x1bT\r\n"); state_ = S_T; tStarted_ = true; lastT_ = tNow_; tGroup(); return; }
      if (dIndex_ == -2) { put("\r\nUSER Data\r\n"); dIndex_ = 0; dPair(dIndex_++); return; }      // the heading, then the first pair
      if (dIndex_ < ST51_DEMO_DUMP_N) {
        dPair(dIndex_++);
        if (cfg_.dAheadAt == dIndex_ - 1 && dIndex_ < ST51_DEMO_DUMP_N) dPair(dIndex_++);          // test hook: the meter runs one row ahead
        return;
      }
      put("\r\n\x1bT\r\n"); state_ = S_T; tStarted_ = true;                              // after the last parameter: normal operation
      if (cfg_.tDelayMs) { tHold_ = tNow_ + cfg_.tDelayMs; lastT_ = 0; } else { tHold_ = 0; lastT_ = tNow_; tGroup(); }
      return;
    case S_CLI_PASS:
      if (!strcmp(cmd, "357")) { put("\r\nEnter Cmd:"); state_ = S_CLI; } else { put("\r\n"); prompt(); state_ = S_LETTER; }
      return;
    case S_CLI: {
      char b[48];
      if (!*cmd) { put("\r\n"); prompt(); state_ = S_LETTER; return; }
      if (!strcmp(cmd, "RSN")) snprintf(b, sizeof b, "\r\nSN 000000-A\r\nEnter Cmd:");
      else if (!strcmp(cmd, "REU")) snprintf(b, sizeof b, "\r\nEU %d\r\nEnter Cmd:", units_);
      else if (!strcmp(cmd, "RL0")) snprintf(b, sizeof b, "\r\nL0 %.6f\r\nEnter Cmd:", line_);
      else if (!strcmp(cmd, "RCM")) snprintf(b, sizeof b, "\r\nCM %.5f\r\nEnter Cmd:", cmin_);
      else if (!strcmp(cmd, "RCX")) snprintf(b, sizeof b, "\r\nCX %.5f\r\nEnter Cmd:", cmax_);
      else if (!strcmp(cmd, "RMN") || !strcmp(cmd, "RMX") || !strcmp(cmd, "RDN") || !strcmp(cmd, "RBK") || !strncmp(cmd, "RC", 2) || (cmd[0] == 'R' && (cmd[1] == '1' || cmd[1] == '2'))) {
        // Cal Flow Data reads: INVENTED values (the real meter's answers to these are not recorded yet), bare value like RSN
        static const struct { const char *c, *v; } CAL[] = { { "RMN", "13.884269" }, { "RMX", "333.22250" }, { "RDN", "0.0723999" }, { "RC11", "1.250000" }, { "RC12", "2.500000" },
          { "RC13", "3.750000" }, { "RC14", "5.000000" }, { "RC15", "6.250000" }, { "RBK", "60.950000" }, { "RC21", "0.125000" }, { "RC22", "0.250000" }, { "RC23", "0.375000" },
          { "RC24", "0.500000" }, { "RC25", "0.625000" } };
        const char *v = "?"; for (auto &e : CAL) if (!strcmp(cmd, e.c)) v = e.v;
        snprintf(b, sizeof b, "\r\n%s\r\nEnter Cmd:", v);
      }
      else snprintf(b, sizeof b, "\r\n?\r\nEnter Cmd:");
      put(b); return;
    }
    // ---- Z dialog as recorded on a real ST75 (password 639); the paths that change a value are partly invented
    case S_L_PASS:
      if (strcmp(cmd, "639")) { put("\r\n"); prompt(); state_ = S_LETTER; return; }
      lIdx_ = 0; put("\r\n***4-20mA***"); lAsk(); return;
    case S_L_ASK:
      if (!strcmp(cmd, "Y") || !strcmp(cmd, "y")) { put("\r\nHit 'U' to inc\r\nHit 'P' to dec>"); state_ = S_L_TRIM; return; }
      if (++lIdx_ >= 8) { put("\r\n"); prompt(); state_ = S_LETTER; return; }
      if (lIdx_ == 4) put("\r\n***0-10Volt***");
      lAsk(); return;
    case S_L_TRIM:
      // U / P are handled per keystroke in feed(); a line here is the CR (ENTER): keep the value, next DAC
      { char b[32]; snprintf(b, sizeof b, "\r\nChanged: %d", lDac_[lIdx_]); put(b); }
      if (++lIdx_ >= 8) { put("\r\n"); prompt(); state_ = S_LETTER; return; }
      if (lIdx_ == 4) put("\r\n***0-10Volt***");
      lAsk(); return;
    case S_Z_PASS:
      if (!strcmp(cmd, "639")) {
        put("\r\nChanging Units\r\nresets Totalizer\r\nand Rollover");
        snprintf(later_, sizeof later_, "\r\nE for English\r\nM for Metric >"); laterAt_ = tNow_ + 4000;   // the question comes about 4 s later
        state_ = S_Z_EM;
      } else { tStarted_ = true; lastT_ = tNow_; put("\x1bT"); state_ = S_T; }                                // wrong password: back to live flow
      return;
    case S_Z_EM:
      if (!strcmp(cmd, "E")) { put("\r\n0=SFPS, 1=SCFM\r\n2=SCFH, 3=LB/H\r\n4=GPM         #"); state_ = S_Z_UNITS; }
      else if (!strcmp(cmd, "M")) { put("\r\n5=SMPS, 6=NCMH\r\n7=NCMM, 8=KG/H\r\n9=LPM, 10=SCMH\r\n11=NMPS,12=SCMM #"); state_ = S_Z_UNITS; }
      else put("\r\nE for English\r\nM for Metric >");
      return;
    case S_Z_UNITS: {
      char *e; long k = strtol(cmd, &e, 10);
      if (e == cmd || *e || k < 0 || k > 12) { put("#"); return; }
      units_ = (int)k; cmax_ = 0; zWrites_++;                                 // the meter zeroed CMaxflow when the units were picked (seen 2026-10-21)
      zStage_ = 0; zAsk(); return;
    }
    case S_Z_ASK:
      if (!strcmp(cmd, "Y")) { put("\r\n#"); state_ = S_Z_VAL; return; }   // invented: a lone '#' asks for the number
      zNext(); return;                                                        // anything else (N, ENTER) leaves it
    case S_Z_CONT: zNext(); return;
    case S_Z_VAL: {
      char *e; float v = strtof(cmd, &e);
      if (e == cmd || *e) { put("#"); return; }
      switch (zStage_) { case 0: cmin_ = v; break; case 2: cmax_ = v; break; case 3: tmin_ = v; break; case 4: tmax_ = v; break; }
      zWrites_++; zNext(); return;
    }
    case S_Z_PCT:
      if (!strcmp(cmd, "Y")) { pct_ = !pct_; zWrites_++; }
      put("\r\n"); tStarted_ = true; lastT_ = tNow_; put("\x1bT\r\n"); state_ = S_T; tGroup();                     // the dialog ends in the live reading
      return;
    default: return;
  }
}

void Meter::lAsk() {
  static const char *const N[8] = { "SpanIDAC0", "ZeroIDAC0", "SpanIDAC1", "ZeroIDAC1", "TSpanIDAC0", "TZeroIDAC0", "TSpanIDAC1", "TZeroIDAC1" };   // 6.05 D-dump names
  char b[48]; snprintf(b, sizeof b, "\r\n%s: %d\r\nChange? (Y/N)>", N[lIdx_], lDac_[lIdx_]); put(b);
  state_ = S_L_ASK;
}

}  // namespace st51sim
