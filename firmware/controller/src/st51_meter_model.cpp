#include "st51_meter_model.h"
#include "st51_demo_dump.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

namespace st51sim {

static const char *const UNIT_NAMES[10] = { "SFPS", "SCFM", "SCFH", "LB/H", "GPM", "SMPS", "NCMH", "NCMM", "KG/H", "LPM" };
static const char *MODE_MENU = "Mode?\r\n1=RS-232   2=Modbus\r\n3=HART     4=Config\r\n5=Update Firmware >";

Meter::Meter(const Config &cfg) : cfg_(cfg), state_(cfg.startAtLetterMenu ? S_LETTER : S_SILENT) { in_[0] = 0; }

const char *Meter::unitName() const { return UNIT_NAMES[units_ >= 0 && units_ < 10 ? units_ : 1]; }

void Meter::putc_(char c) { uint16_t n = (head_ + 1) % sizeof outq_; if (n != tail_) { outq_[head_] = c; head_ = n; } }
void Meter::put(const char *s) { while (*s) putc_(*s++); }
void Meter::prompt() { put("menu: >"); }

size_t Meter::take(char *out, size_t max, uint32_t nowMs) {
  tNow_ = nowMs;
  if (state_ == S_T && tStarted_ && nowMs - lastT_ >= 500) { lastT_ = nowMs; tGroup(); }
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
  if (c == 0x1B) {                                            // ESC: back to the mode selection, whatever the mode
    inLen_ = 0; tStarted_ = false;
    state_ = S_MODE_MENU; in_[0] = 0;
    return;
  }
  if (state_ == S_SILENT) return;                              // HART / Modbus: not listening on RS-232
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
      if (!strcmp(cmd, "D")) { put("\r\n\r\n"); dIndex_ = 0; dPair(dIndex_++); state_ = S_D; return; }
      if (!strcmp(cmd, "Y")) { put("\r\nEnter passcode:"); state_ = S_CLI_PASS; return; }
      if (!strcmp(cmd, "Z")) { put("\r\nEnter passcode:"); state_ = S_Z_PASS; return; }
      put("\r\n"); prompt(); return;
    case S_T:
      tStarted_ = false; put("\r\n"); prompt(); state_ = S_LETTER; return;
    case S_D:
      if (!strcmp(cmd, "Q")) { put("\r\n\x1bT\r\n"); state_ = S_T; tStarted_ = true; lastT_ = tNow_; tGroup(); return; }
      if (dIndex_ < ST51_DEMO_DUMP_N) { dPair(dIndex_++); return; }
      put("\r\n\x1bT\r\n"); state_ = S_T; tStarted_ = true; lastT_ = tNow_; tGroup();     // after the last parameter: normal operation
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
      else snprintf(b, sizeof b, "\r\n?\r\nEnter Cmd:");
      put(b); return;
    }
    // ---- INVENTED Z dialog: passcode, units menu, line size, Cmin, Cmax, confirm
    case S_Z_PASS:
      if (!strcmp(cmd, "357")) { put("\r\nFlow units?\r\n1=SFPS  2=SCFM  3=SCFH\r\n4=LB/H  5=GPM   6=SMPS\r\n7=NCMH  8=NCMM  9=KG/H\r\n0=LPM >"); state_ = S_Z_UNITS; }
      else { put("\r\n"); prompt(); state_ = S_LETTER; }
      return;
    case S_Z_UNITS: {
      int k = atoi(cmd);
      if (strlen(cmd) != 1 || !(cmd[0] >= '0' && cmd[0] <= '9')) { put("\r\nFlow units?\r\n1=SFPS  2=SCFM  3=SCFH\r\n4=LB/H  5=GPM   6=SMPS\r\n7=NCMH  8=NCMM  9=KG/H\r\n0=LPM >"); return; }
      zUnits_ = k == 0 ? 9 : k - 1;
      put("\r\nEnter line size:"); state_ = S_Z_LINE; return;
    }
    case S_Z_LINE: { char *e; float v = strtof(cmd, &e); if (e == cmd || *e) { put("\r\nEnter line size:"); return; } zLine_ = v; put("\r\nEnter Cmin flow:"); state_ = S_Z_CMIN; return; }
    case S_Z_CMIN: { char *e; float v = strtof(cmd, &e); if (e == cmd || *e) { put("\r\nEnter Cmin flow:"); return; } zCmin_ = v; put("\r\nEnter Cmax flow:"); state_ = S_Z_CMAX; return; }
    case S_Z_CMAX: { char *e; float v = strtof(cmd, &e); if (e == cmd || *e) { put("\r\nEnter Cmax flow:"); return; } zCmax_ = v; put("\r\nSave changes? Y/N >"); state_ = S_Z_CONFIRM; return; }
    case S_Z_CONFIRM:
      if (!strcmp(cmd, "Y")) { units_ = zUnits_; line_ = zLine_; cmin_ = zCmin_; cmax_ = zCmax_; zWrites_++; put("\r\nSaved\r\n"); prompt(); state_ = S_LETTER; }
      else if (!strcmp(cmd, "N")) { put("\r\n"); prompt(); state_ = S_LETTER; }
      else put("\r\nSave changes? Y/N >");
      return;
    default: return;
  }
}

}  // namespace st51sim
