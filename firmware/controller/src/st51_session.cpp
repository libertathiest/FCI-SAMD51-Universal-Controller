// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#include "st51_session.h"
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <stdio.h>
#include <strings.h>

namespace st51 {

static const uint16_t REPLY_MS = 1500;      // wait for a reply
static const uint16_t MODE_MS = 900;        // wait when probing for the letter menu / mode menu
static const uint16_t ESC_GAP_MS = 150;     // between ESC and the ENTER that follows it
static const uint16_t QUIET_MS = 300;       // silence that ends a reply without a prompt
// A dialog reply that ends without a prompt may be a warning the meter follows with its first question after a pause
// (F: "Changing KFactor ..." then "KFactor1 ... Change? (Y/N)>"). Finishing it early shows a Continue that sends ENTER,
// and the meter reads that ENTER as No to the question, so the question is skipped. Wait longer before finishing.
static const uint16_t DIALOG_QUIET_MS = 1500;

const char *unitsName(int code) {
  static const char *const n[13] = { "SFPS", "SCFM", "SCFH", "LB/H", "GPM", "SMPS", "NCMH", "NCMM", "KG/H", "LPM", "SCMH", "NMPS", "SCMM" };   // 0..12: the ST75's own Z menu (2026-10-21); 11 = NMPS also seen in REU
  if (code >= 0 && code < 13) return n[code];
  static char other[12]; snprintf(other, sizeof other, "unit %d", code);   // a code we have not seen named yet
  return other;
}

static void cpy(char *dst, size_t cap, const char *src) { size_t n = strlen(src); if (n >= cap) n = cap - 1; memcpy(dst, src, n); dst[n] = 0; }

// The ST51A mode menu lists the serial modes. Any other short numbered menu (the Z "E for English / M for Metric" question)
// is a dialog the meter was left in, not a request to switch modes.
static bool hasText(const char *hay, const char *needle) {
  size_t n = strlen(needle);
  for (; *hay; hay++) if (!strncasecmp(hay, needle, n)) return true;
  return false;
}
static bool isModeMenu(const Info &r) {
  for (int i = 0; i < r.nOptions; i++) {
    const char *l = r.options[i].label;
    if (hasText(l, "232") || hasText(l, "modbus") || hasText(l, "hart")) return true;
  }
  return false;
}


void Session::tx(const char *s, size_t n) { if (n == 1 && (s[0] == '\r' || s[0] == 0x1B)) sent_[0] = 0; io_.write(io_.ctx, s, n); }
void Session::txLine(const char *s) { io_.write(io_.ctx, s, strlen(s)); io_.write(io_.ctx, "\r", 1); cpy(sent_, sizeof sent_, s); }

void Session::begin(Op o, uint16_t timeoutMs) {
  op_ = o; result_ = R_NONE; step_ = 0; tries_ = 0; rxLen_ = 0; replyFresh_ = false; lateUntil_ = 0;
  started_ = io_.now(io_.ctx); deadline_ = started_ + timeoutMs; waitingEsc_ = false;
}
static const uint16_t LATE_MS = 8000;       // a dialog reply may continue after a pause
void Session::finish(Result r) { lateUntil_ = op_ == OP_DIALOG ? io_.now(io_.ctx) + LATE_MS : 0; result_ = r; op_ = OP_IDLE; deadline_ = 0; waitingEsc_ = false; }

bool Session::monitorStale(uint32_t ms) {
  uint32_t now = io_.now(io_.ctx);
  return now - (mon_.groups ? mon_.lastMs : started_) > ms;
}

// ---------------------------------------------------------------- operations
void Session::connect() {
  begin(OP_CONNECT, MODE_MS); conn_ = C_UNKNOWN;
  tx("\r", 1);
}

void Session::chooseRs232() {
  begin(OP_RS232, REPLY_MS);
  txLine("1");
}

void Session::readIdentity() {
  begin(OP_IDENTITY, REPLY_MS);
  id_ = Identity();
  txLine("Y");
}

// The Cal Flow Data block of the cal lab's Delta R Data Sheet, read through the command line (read = "R" + the field's mnemonic).
// Mnemonics (2026-11-19) from FCI's ST50/75 cal procedure 19EN000050, Appendix 6: coefficients are "C1 [1-5]" and
// "C2 [1-5]", read as RC11 .. RC15 and RC21 .. RC25 (its example: "RC11<CR> (Read Coefficient C1.1)"). The ST51 page
// had RC1, R12 .. R15, RC2, R22 .. R25, never confirmed on a meter. Still to confirm on a 6.05 meter.
static const struct { const char *label, *cmd; } CAL_FIELDS[Session::CAL_N] = {
  { "MinFlow", "RMN" }, { "MaxFlow", "RMX" }, { "Std. Dens.", "RDN" },
  { "C1[1]", "RC11" }, { "C1[2]", "RC12" }, { "C1[3]", "RC13" }, { "C1[4]", "RC14" }, { "C1[5]", "RC15" },
  { "Breakpt", "RBK" },
  { "C2[1]", "RC21" }, { "C2[2]", "RC22" }, { "C2[3]", "RC23" }, { "C2[4]", "RC24" }, { "C2[5]", "RC25" } };
const char *Session::calLabel(int i) const { return CAL_FIELDS[i].label; }
const char *Session::calCommand(int i) const { return CAL_FIELDS[i].cmd; }

void Session::cliCommand(const char *cmd) {
  begin(OP_CLI, REPLY_MS);
  cpy(cliCmd_, sizeof cliCmd_, cmd); cliOut_[0] = 0;
  txLine("Y");
}

void Session::cliWriteWithPassword(const char *cmd, const char *pass) {
  cpy(cliPass_, sizeof cliPass_, pass); pwdSent_ = false; pwdRefused_ = false;
  cliCommand(cmd);
}

void Session::readCal() {
  begin(OP_CAL, REPLY_MS);
  for (int i = 0; i < CAL_N; i++) cal_[i][0] = 0;
  calDone_ = false;
  txLine("Y");
}

void Session::startMonitor() {
  begin(OP_MONITOR, 0);
  deadline_ = 0; gActive_ = false; gLen_ = 0; gIdx_ = 0; escPend_ = false; gHave_ = 0;
  mon_.groups = 0; mon_.lastMs = 0; mon_.hasTotal = false; mon_.tunit[0] = 0;
  txLine("T");
}

void Session::startDelta() {
  begin(OP_DELTA, 0);
  deadline_ = 0; dLen_ = 0; delta_ = Delta();
  txLine("B");
}

void Session::stopMonitor() {
  begin(OP_LEAVE_MONITOR, REPLY_MS);
  tx("\r", 1);
}

void Session::startDump() {
  begin(OP_DUMP, 2000);
  nDump_ = 0; dumpDone_ = false; dumpNote_[0] = 0;
  txLine("D");
}

void Session::cancelDump() {
  if (op_ != OP_DUMP) return;
  begin(OP_LEAVE_MONITOR, REPLY_MS);       // Q lands in T on the real meter; ENTER then returns to the menu
  dumpDone_ = true; cpy(dumpNote_, sizeof dumpNote_, "cancelled");
  txLine("Q");
}

void Session::abort() { op_ = OP_IDLE; result_ = R_FAILED; deadline_ = 0; waitingEsc_ = false; rxLen_ = 0; lateUntil_ = 0; }

void Session::send(const char *text) {
  begin(OP_DIALOG, 4000);                 // the meter can pause for a moment before it starts its live stream
  txLine(text);
}

void Session::sendKey(char c) { io_.write(io_.ctx, &c, 1); }

void Session::sendEsc() {
  begin(OP_DIALOG, 600);
  tx("\x1b", 1);
}

// ---------------------------------------------------------------- Delta R stream (B)
// Rows are "216.56, 1123.09" (Delta_r, Ref_r), one per line, after the heading "B: Delta_r, Ref_r". Anything else is ignored.
void Session::feedDelta(const char *b, size_t n) {
  uint32_t now = io_.now(io_.ctx);
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)b[i];
    if (c == '\r' || c == '\n') {
      if (!dLen_) continue;
      dLine_[dLen_] = 0; dLen_ = 0;
      char *e; const char *p = dLine_;
      while (*p == ' ') p++;
      float d = strtof(p, &e);
      if (e == p) continue;                                   // the heading or an echo
      const char *q = e; while (*q == ' ' || *q == ',') q++;
      if (q == e) continue;
      char *f; float r = strtof(q, &f);
      if (f == q) continue;
      delta_.delta = d; delta_.ref = r; delta_.rows++; delta_.lastMs = now;
      continue;
    }
    if (c >= 0x20 && c < 0x7F && dLen_ < sizeof dLine_ - 1) dLine_[dLen_++] = (char)c;   // ESC and control bytes are dropped
  }
}

// ---------------------------------------------------------------- monitor stream (T)
void Session::commitGroup(uint32_t now) {
  mon_.flow = gv_[0]; mon_.temp = gv_[1];
  mon_.hasTotal = (gHave_ & 4) != 0; mon_.total = mon_.hasTotal ? gv_[2] : 0;
  cpy(mon_.unit, sizeof mon_.unit, gunit_); cpy(mon_.tunit, sizeof mon_.tunit, tunit_);
  mon_.groups++; mon_.lastMs = now; gHave_ = 0; gActive_ = false; gIdx_ = 0;
}

void Session::feedMonitor(const char *b, size_t n) {
  uint32_t now = io_.now(io_.ctx);
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)b[i];
    if (escPend_) {
      escPend_ = false;
      if (c == 'L') {                                                         // ESC L starts a group: flow, temp, total (total optional)
        if ((gHave_ & 3) == 3) commitGroup(now);                              // the previous group had only flow and temp
        gActive_ = true; gIdx_ = 0; gLen_ = 0; gHave_ = 0;
      }
      continue;
    }
    if (c == 0x1B) { escPend_ = true; continue; }
    if (c == '\r' || c == '\n') {
      if (!gLen_) continue;
      gLine_[gLen_] = 0; gLen_ = 0;
      char *e; const char *p = gLine_;
      while (*p == ' ') p++;
      float v = strtof(p, &e);
      if (e == p) continue;                                   // not a number line (the echoed T)
      while (*e == ' ') e++;
      char unit[12]; cpy(unit, sizeof unit, e);
      size_t ul = strlen(unit); while (ul && unit[ul - 1] == ' ') unit[--ul] = 0;
      uint8_t slot;
      if (gActive_) slot = gIdx_++;                           // by position within the group
      else if (!strncmp(unit, "Deg", 3)) slot = 1;           // no ESC markers seen: go by the unit text
      else slot = (gHave_ & 1) ? 2 : 0;
      if (slot > 2) continue;
      gv_[slot] = v; gHave_ |= 1 << slot;
      if (slot == 0) cpy(gunit_, sizeof gunit_, unit);
      if (slot == 1) cpy(tunit_, sizeof tunit_, unit);
      if (gHave_ == 7) commitGroup(now);
      continue;
    }
    if (c >= 0x20 && c < 0x7F && gLen_ < sizeof gLine_ - 1) gLine_[gLen_++] = (char)c;
  }
}

// ---------------------------------------------------------------- reply handling
void Session::service() {
  uint32_t now = io_.now(io_.ctx);
  if (waitingEsc_ && now >= escAt_) { tx("\r", 1); waitingEsc_ = false; deadline_ = now + MODE_MS; }
  char b[64]; size_t n = io_.read(io_.ctx, b, sizeof b);
  if (op_ == OP_MONITOR) { if (n) feedMonitor(b, n); return; }
  if (op_ == OP_DELTA) { if (n) feedDelta(b, n); return; }
  if (n) {
    if (rxLen_ + n > sizeof rx_) {                             // keep the newest bytes
      size_t drop = rxLen_ + n - sizeof rx_;
      if (drop >= rxLen_) { rxLen_ = 0; } else { memmove(rx_, rx_ + drop, rxLen_ - drop); rxLen_ -= drop; }
    }
    memcpy(rx_ + rxLen_, b, n); rxLen_ += n; lastRx_ = now;
  }
  if (op_ == OP_IDLE) {
    if (lateUntil_ && now < lateUntil_ && rxLen_ && (now - lastRx_ >= 300 || (now - lastRx_ >= 5 && endsWithPrompt(rx_, rxLen_)))) {   // the meter went on talking
      classify(rx_, rxLen_, reply_, sent_); replyFresh_ = true; lateUntil_ = now + LATE_MS;
      if (meterStuck(rx_, rxLen_)) conn_ = C_STUCK; else if (reply_.kind == K_PROMPT) conn_ = C_READY;
      rxLen_ = 0; result_ = R_OK;
    } else if (!lateUntil_ || now >= lateUntil_) rxLen_ = 0;
    return;
  }
  if (waitingEsc_) return;
  uint32_t settle = op_ == OP_DUMP ? 0 : 5;                    // dump rows always end in '>': answer at once, the fastest the 9600 baud link allows
  bool complete = rxLen_ && ((now - lastRx_ >= settle && endsWithPrompt(rx_, rxLen_)) || now - lastRx_ >= QUIET_MS);
  if (complete && op_ == OP_DIALOG && !endsWithPrompt(rx_, rxLen_) && now - lastRx_ < DIALOG_QUIET_MS) {
    Info probe; classify(rx_, rxLen_, probe, sent_);                  // plain text (a warning) waits for the meter's next question; readings do not
    complete = probe.kind != K_UNKNOWN;
  }
  if (complete) {
    if (op_ == OP_DUMP && !dumpDone_) splitDumpReply();         // the meter can run a row ahead: two rows in one reply
    classify(rx_, rxLen_, reply_, sent_); replyFresh_ = true;
    escT_ = false; for (size_t i = 0; i + 1 < rxLen_; i++) if (rx_[i] == 0x1B && rx_[i + 1] == 'T') { escT_ = true; break; }
    if (meterStuck(rx_, rxLen_)) { rxLen_ = 0; conn_ = C_STUCK; finish(R_FAILED); return; }   // retrying only repeats the error
    onReply();
  }
  else if (!rxLen_ && deadline_ && now > deadline_) {
    // timeout: nothing arrived
    reply_ = Info(); reply_.kind = K_EMPTY; replyFresh_ = true;
    onReply();
  }
}

// One complete (or empty, on timeout) reply is in reply_. Decide the next step for the current operation.
void Session::onReply() {
  rxLen_ = 0;
  uint32_t now = io_.now(io_.ctx);
  bool none = reply_.kind == K_EMPTY;
  deadline_ = now + REPLY_MS;
  switch (op_) {
    case OP_CONNECT:
      if (step_ == 0) {                                        // reply to the first ENTER
        // "Input mode?" is the prompt of the older FC88 meters (AF88; the ST98 manual shows it too). Send none of the ST51
        // commands: back to normal operation (T) and let the user choose.
        for (int i = 0; i < reply_.nLines; i++) if (hasText(reply_.lines[i], "input mode")) { txLine("T"); conn_ = C_INPUT_MODE; finish(R_OK); return; }
        if (reply_.kind == K_PROMPT) { conn_ = C_READY; finish(R_OK); return; }
        if (reply_.kind == K_MENU) { conn_ = isModeMenu(reply_) ? C_MODE_MENU : C_ODD; finish(R_OK); return; }
        if (reply_.kind == K_PAIR && tries_ < 2) { tries_++; txLine("Q"); return; }   // inside D: Q lands in T, ENTER then gives the menu
        if (!none && tries_ < 4) { tries_++; tx("\r", 1); return; }                  // T streaming or another reply: ENTER
        step_ = 1; tx("\x1b", 1); escAt_ = now + ESC_GAP_MS; waitingEsc_ = true; deadline_ = 0; return;   // ESC, then ENTER
      }
      if (reply_.kind == K_PROMPT) { conn_ = C_READY; finish(R_OK); }
      else if (reply_.kind == K_MENU) { conn_ = isModeMenu(reply_) ? C_MODE_MENU : C_ODD; finish(R_OK); }
      else if (none) { conn_ = C_NO_REPLY; finish(R_FAILED); }
      else { conn_ = C_ODD; finish(R_OK); }
      return;

    case OP_RS232:
      if (reply_.kind == K_PROMPT) { conn_ = C_READY; finish(R_OK); return; }
      if (tries_++ < 3) { tx("\r", 1); return; }               // the banner may arrive before the prompt: ENTER for it
      conn_ = C_ODD; finish(R_FAILED); return;

    case OP_IDENTITY: identityStep(); return;
    case OP_CAL: calStep(); return;
    case OP_CLI: cliStep(); return;
    case OP_DUMP: dumpStep(); return;
    case OP_LEAVE_MONITOR: recoverStep(); return;

    case OP_DIALOG:
      if (reply_.kind == K_PROMPT) conn_ = C_READY;
      finish(none ? R_FAILED : R_OK);
      return;
    default: finish(R_FAILED); return;
  }
}

void Session::recoverStep() {                                  // ENTER until the meter shows "menu: >"
  if (reply_.kind == K_PROMPT) { conn_ = C_READY; finish(R_OK); return; }
  if (tries_++ < 4) { tx("\r", 1); return; }
  conn_ = C_ODD; finish(R_FAILED);
}

// ---------------------------------------------------------------- identity through the command line
bool Session::cliValue(const char *mn, char *out, size_t cap) {
  // lines of the last reply, cleaned
  static const char *const known[] = { "SN", "EU", "L0", "CM", "CX" };
  char echo[6]; snprintf(echo, sizeof echo, "R%s", mn);
  const char *cand = nullptr; char candBuf[32]; candBuf[0] = 0;
  const Info &i = reply_;
  for (int k = i.nLines - 1; k >= 0; k--) {
    const char *ln = i.lines[k];
    if (!*ln) continue;
    if (!strncasecmp(ln, "Enter", 5) || !strncasecmp(ln, "menu", 4) || !strcmp(ln, ">")) continue;
    if (!strcasecmp(ln, echo)) continue;
    size_t ml = strlen(mn);
    if (!strncasecmp(ln, mn, ml) && !isalnum((unsigned char)ln[ml])) {       // own mnemonic: "SN 123" / "SN=123" / "SN: 123"
      const char *v = ln + ml;
      while (*v == ' ' || *v == '=' || *v == ':') v++;
      cpy(out, cap, v); return out[0] != 0;
    }
    if (!cand) { cand = ln; cpy(candBuf, sizeof candBuf, ln); }
  }
  if (!cand) return false;
  for (const char *o : known) {                                // a reply that announces a different request: out of step
    if (!strcmp(o, mn)) continue;
    size_t ol = strlen(o);
    if (!strncasecmp(candBuf, o, ol) && !isalnum((unsigned char)candBuf[ol])) return false;
    if (candBuf[0] == 'R' && !strncasecmp(candBuf + 1, o, ol)) return false;
  }
  cpy(out, cap, candBuf); return true;                          // a bare value
}

void Session::identityStep() {
  // steps: 0 reply to "Y"; 1 reply to "357"; 2..6 reads; 7,8 ENTER ENTER
  static const char *const cmd[5] = { "RSN", "REU", "RL0", "RCM", "RCX" };
  static const char *const mn[5] = { "SN", "EU", "L0", "CM", "CX" };
  if (step_ == 0) {
    if (reply_.kind == K_EMPTY) { finish(R_FAILED); return; }
    step_ = 1; txLine("357"); return;
  }
  if (step_ == 1) {
    if (reply_.kind == K_EMPTY || reply_.kind == K_PROMPT) { finish(R_FAILED); return; }   // no command line
    step_ = 2; txLine(cmd[0]); return;
  }
  if (step_ >= 2 && step_ <= 6) {
    int k = step_ - 2; char v[32];
    bool ok = cliValue(mn[k], v, sizeof v);
    char *e;
    switch (k) {
      case 0: if (ok && v[0]) { cpy(id_.serial, sizeof id_.serial, v); id_.haveSerial = true; } break;
      case 1: { long u = strtol(v, &e, 10); if (ok && e != v && *e == 0 && u >= 0 && u <= 99) { id_.unitsCode = (int)u; id_.haveUnits = true; } break; }
      case 2: { float f = strtof(v, &e); if (ok && e != v) { id_.lineSize = f; id_.haveLine = true; } break; }
      case 3: { float f = strtof(v, &e); if (ok && e != v) { id_.cmin = f; id_.haveCmin = true; } break; }
      case 4: { float f = strtof(v, &e); if (ok && e != v) { id_.cmax = f; id_.haveCmax = true; } break; }
    }
    step_++;
    if (step_ <= 6) txLine(cmd[step_ - 2]); else tx("\r", 1);
    return;
  }
  if (step_ == 7) { step_ = 8; tx("\r", 1); return; }
  // step 8: back at the letter menu?
  if (reply_.kind == K_PROMPT) conn_ = C_READY;
  finish(R_OK);
}

// steps: 0 reply to "Y"; 1 reply to "357"; 2..15 the reads; 16, 17 ENTER ENTER back to the letter menu
void Session::calStep() {
  if (step_ == 0) { if (reply_.kind == K_EMPTY) { finish(R_FAILED); return; } step_ = 1; txLine("357"); return; }
  if (step_ == 1) {
    if (reply_.kind == K_EMPTY || reply_.kind == K_PROMPT) { finish(R_FAILED); return; }   // no command line
    step_ = 2; txLine(CAL_FIELDS[0].cmd); return;
  }
  if (step_ >= 2 && step_ < 2 + CAL_N) {
    int k = step_ - 2;
    const Info &i = reply_; char echo[8]; snprintf(echo, sizeof echo, "%s", CAL_FIELDS[k].cmd);
    cal_[k][0] = 0;
    for (int n = i.nLines - 1; n >= 0; n--) {                      // the value is the last line that is not the echo or a prompt
      const char *ln = i.lines[n];
      if (!*ln || !strncasecmp(ln, "Enter", 5) || !strncasecmp(ln, "menu", 4) || !strcmp(ln, ">") || !strcasecmp(ln, echo)) continue;
      cpy(cal_[k], sizeof cal_[k], ln); break;
    }
    step_++;
    if (step_ < 2 + CAL_N) txLine(CAL_FIELDS[step_ - 2].cmd); else tx("\r", 1);
    return;
  }
  if (step_ == 2 + CAL_N) { step_++; tx("\r", 1); return; }
  if (reply_.kind == K_PROMPT) conn_ = C_READY;
  calDone_ = true; finish(R_OK);
}

void Session::cliSendNext() {                                     // send the next ';'-separated piece of cliCmd_
  char piece[48]; size_t n = 0;
  while (cliCmd_[cliPos_] && cliCmd_[cliPos_] != ';' && n < sizeof piece - 1) piece[n++] = cliCmd_[cliPos_++];
  piece[n] = 0; if (cliCmd_[cliPos_] == ';') cliPos_++;
  txLine(piece);
}

// steps: 0 reply to "Y"; 1 reply to "357" (the command line must answer "Enter Cmd:"); 2 reply to the command; 3.. ENTER until the letter menu
void Session::cliStep() {
  if (step_ == 0) { if (reply_.kind == K_EMPTY) { finish(R_FAILED); return; } step_ = 1; txLine("357"); return; }
  if (step_ == 1) {
    if (reply_.kind == K_EMPTY || reply_.kind == K_PROMPT) { finish(R_FAILED); return; }
    step_ = 2; cliPos_ = 0; cliOut_[0] = 0; cliSendNext(); return;
  }
  if (step_ == 2 && reply_.kind == K_PASSCODE) {                  // a write may ask for a password: send the one given, once
    if (!pwdSent_ && cliPass_[0]) { pwdSent_ = true; txLine(cliPass_); return; }
    pwdRefused_ = true;                                          // asked again: the password was refused
  }
  if (step_ == 2) {                                              // keep what the meter said, every line, joined (the echo included: how it echoes matters)
    if (cliOut_[0]) strncat(cliOut_, " || ", sizeof cliOut_ - strlen(cliOut_) - 1);
    for (int i = 0; i < reply_.nLines; i++) { if (i) strncat(cliOut_, " | ", sizeof cliOut_ - strlen(cliOut_) - 1); strncat(cliOut_, reply_.lines[i], sizeof cliOut_ - strlen(cliOut_) - 1); }
    if (cliCmd_[cliPos_]) { cliSendNext(); return; }              // more pieces in the same command-line session (separated by ';')
    step_ = 3; tx("\r", 1); return;
  }
  if (reply_.kind == K_PROMPT) { conn_ = C_READY; finish(R_OK); return; }
  if (step_ < 6) { step_++; tx("\r", 1); return; }
  finish(R_OK);
}

// ---------------------------------------------------------------- D menu dump
// The meter sometimes sends its next D row without waiting for ENTER (seen on ST50 meters, 2026-11-18): the CR of "D\r"
// answers its "Change it?" banner, or a row follows the one before at once. When the main loop is busy (the dump screen
// redraws), both arrive in one reply. Every '>' that has more text after it ends a row of its own: keep those rows here and
// leave only the last part in rx_ for dumpStep(), which also decides when the dump is over. One ENTER still answers the reply:
// the meter waits at the last prompt only.
void Session::splitDumpReply() {
  size_t start = 0;
  for (size_t i = 0; i < rxLen_; i++) {
    if (rx_[i] == 0x1B) { i++; continue; }                                   // ESC + its code byte is never a prompt
    if (rx_[i] != '>') continue;
    bool more = false;
    for (size_t j = i + 1; j < rxLen_ && !more; j++) {
      unsigned char c = (unsigned char)rx_[j];
      if (c == 0x1B) { j++; continue; }
      more = c > 0x20 && c < 0x7F;
    }
    if (!more) break;                                                          // this prompt ends the reply
    Info seg; classify(rx_ + start, i + 1 - start, seg, start ? nullptr : sent_);
    addDumpRow(seg);
    start = i + 1;
  }
  if (start) { memmove(rx_, rx_ + start, rxLen_ - start); rxLen_ -= start; }
}

// One D row from a part of a reply: "Label: / value>", or the heading form "USER Data / S/W Version: / 6.04>".
// The "USER Area / Change it? >" banner is not a parameter. Anything else is kept as it came, so nothing is dropped silently.
void Session::addDumpRow(const Info &seg) {
  if (!seg.nLines || nDump_ >= DUMP_MAX) return;
  const char *last = seg.lines[seg.nLines - 1];
  if (!strncasecmp(last, "Change it?", 10)) return;
  DumpEntry &e = dump_[nDump_];
  if (seg.kind == K_PAIR) { cpy(e.name, sizeof e.name, seg.name); cpy(e.value, sizeof e.value, seg.value); nDump_++; return; }
  char v[sizeof e.value]; cpy(v, sizeof v, last);
  size_t vl = strlen(v); while (vl && (v[vl - 1] == '>' || v[vl - 1] == ' ')) v[--vl] = 0;
  if (seg.nLines >= 2) {
    const char *l = seg.lines[seg.nLines - 2]; size_t n = strlen(l);
    if (n && l[n - 1] == ':') { cpy(e.name, sizeof e.name, l); e.name[n - 1 < sizeof e.name ? n - 1 : sizeof e.name - 1] = 0; cpy(e.value, sizeof e.value, v); nDump_++; return; }
  }
  const char *colon = strchr(last, ':');                                      // "Label: value>" on one line
  if (seg.nLines == 1 && colon && colon != last) {
    size_t n = (size_t)(colon - last); if (n >= sizeof e.name) n = sizeof e.name - 1;
    memcpy(e.name, last, n); e.name[n] = 0;
    const char *p = colon + 1; while (*p == ' ') p++;
    cpy(e.value, sizeof e.value, p); vl = strlen(e.value); while (vl && (e.value[vl - 1] == '>' || e.value[vl - 1] == ' ')) e.value[--vl] = 0;
    nDump_++; return;
  }
  cpy(e.name, sizeof e.name, seg.lines[0]);                                    // unknown shape: keep it as it came
  e.value[0] = 0;
  for (uint8_t i = 1; i < seg.nLines; i++) { if (i > 1) strncat(e.value, " ", sizeof e.value - strlen(e.value) - 1); strncat(e.value, seg.lines[i], sizeof e.value - strlen(e.value) - 1); }
  nDump_++;
}

void Session::dumpStep() {
  if (dumpDone_) {                                              // leaving: ENTER until the prompt
    if (reply_.kind == K_PROMPT) { conn_ = C_READY; finish(R_OK); return; }
    if (tries_++ < 4) { tx("\r", 1); return; }
    finish(R_FAILED); return;
  }
  if (reply_.kind == K_PAIR) {
    if (nDump_ >= DUMP_MAX) { dumpDone_ = true; cpy(dumpNote_, sizeof dumpNote_, "too many parameters"); tries_ = 0; txLine("Q"); return; }
    cpy(dump_[nDump_].name, sizeof dump_[nDump_].name, reply_.name);
    cpy(dump_[nDump_].value, sizeof dump_[nDump_].value, reply_.value);
    nDump_++;
    tx("\r", 1);                                                // next parameter
    return;
  }
  if (reply_.kind == K_READING || reply_.kind == K_PROMPT || (reply_.kind == K_EMPTY && escT_ && nDump_ > 0)) {   // after the last parameter the meter drops into T (its first group can come late), then the menu
    dumpDone_ = true; dumpNote_[0] = 0; tries_ = 0;
    if (reply_.kind == K_PROMPT) { conn_ = C_READY; finish(R_OK); return; }
    tx("\r", 1); return;
  }
  if (reply_.nLines >= 2 && !strncasecmp(reply_.lines[reply_.nLines - 1], "Change it?", 10)) { tx("\r", 1); return; }   // the banner "USER Area / Change it? >" is not a parameter: step on
  if (reply_.nLines >= 3 && reply_.kind != K_PASSCODE) {                                      // a heading above the first pair: "USER Data / S/W Version: / 6.04>"
    const char *l1 = reply_.lines[1]; size_t n1 = strlen(l1);
    if (n1 && l1[n1 - 1] == ':' && nDump_ < DUMP_MAX) {
      cpy(dump_[nDump_].name, sizeof dump_[nDump_].name, l1); dump_[nDump_].name[n1 - 1] = 0;
      char v[sizeof dump_[0].value]; cpy(v, sizeof v, reply_.lines[reply_.nLines - 1]);
      size_t vl = strlen(v); while (vl && (v[vl - 1] == '>' || v[vl - 1] == ' ')) v[--vl] = 0;
      cpy(dump_[nDump_].value, sizeof dump_[nDump_].value, v);
      nDump_++; tx("\r", 1); return;
    }
  }
  if (reply_.kind != K_EMPTY && reply_.kind != K_PASSCODE && reply_.nLines) {
    // The real meter's first D step is "USER Area" / "Change it? >": not a Label:/value pair. Like the browser page, keep
    // whatever came back as a row and step on with ENTER (the default answer is "no"); only silence or a passcode ends the run.
    if (nDump_ >= DUMP_MAX) { dumpDone_ = true; cpy(dumpNote_, sizeof dumpNote_, "too many parameters"); tries_ = 0; txLine("Q"); return; }
    cpy(dump_[nDump_].name, sizeof dump_[nDump_].name, reply_.lines[0]);
    char v[sizeof dump_[0].value]; v[0] = 0;
    for (uint8_t i = 1; i < reply_.nLines; i++) {
      if (i > 1) strncat(v, " ", sizeof v - strlen(v) - 1);
      strncat(v, reply_.lines[i], sizeof v - strlen(v) - 1);
    }
    cpy(dump_[nDump_].value, sizeof dump_[nDump_].value, v);
    nDump_++;
    tx("\r", 1);
    return;
  }
  // timeout or something that is not a parameter
  dumpDone_ = true; tries_ = 0;
  cpy(dumpNote_, sizeof dumpNote_, reply_.kind == K_EMPTY ? "meter stopped answering" : "unexpected reply");
  txLine("Q");
}

}  // namespace st51
