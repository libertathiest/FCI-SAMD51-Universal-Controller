// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#include "af88_session.h"
#include <ctype.h>
#include <string.h>
#include <strings.h>

namespace af88 {

static const uint16_t QUIET_MS = 300;        // silence that ends a reply (no closing character is documented)
static const uint16_t PROMPT_MS = 40;        // "Input mode?" seen: only let its last characters arrive
static const uint16_t REPLY_MS = 3000;       // no answer: ENTER again
static const uint32_t HEAT_MS = 30000;       // "Heat on wait!": how long the self test may take
static const uint16_t LIST_MS = 1500;        // Scale is printed but no c1 yet: the meter may want an ENTER

static void cpy(char *d, size_t cap, const char *s, size_t n) { if (n >= cap) n = cap - 1; memcpy(d, s, n); d[n] = 0; }
static void cpy(char *d, size_t cap, const char *s) { cpy(d, cap, s, strlen(s)); }

// ---------------------------------------------------------------- the names D prints (manual p. 5-3) and what they are (Appendix B)
struct Known { const char *name, *text; };
static const Known KNOWN[N_EXPECTED] = {
  { "Heat on", nullptr }, { "Scale", "Maximum flow divided by the full scale." },
  { "c1", "Calibration coefficient" }, { "c2", "Calibration coefficient" }, { "c3", "Calibration coefficient" }, { "c4", "Calibration coefficient" },
  { "c5", "Calibration coefficient" }, { "c6", "Calibration coefficient" }, { "c7", "Calibration coefficient" }, { "c8", "Calibration coefficient" },
  { "c9", "Calibration coefficient" }, { "c10", "Calibration coefficient" }, { "c11", "Calibration coefficient" }, { "c12", "Calibration coefficient" },
  { "c13", "Calibration coefficient" }, { "c14", "Calibration coefficient" }, { "c15", "Calibration coefficient" }, { "c16", "Calibration coefficient" },
  { "caltemp", "Temperature at calibration." }, { "caltemp1", nullptr },
  { "balance", "Matches the two RTDs with the heater off." },
  { "outz", "Output number for 4 mA, set at calibration." }, { "outf", "Output number for 20 mA, set at calibration." },
  { "heater_i", "Heater current number, set at calibration." }, { "toff", "Temperature offset, set at the factory." },
  { "factor", "Converts SFPS to the customer's units." },
  { "eu", "Units: F=SFPS C=SCFM L=lb/h M=SMPS N=NCMH K=kg/h" },
  { "Tot", "Totalizer setting, 0 to 2." }, { "tflow", "Totalized flow; changes as it runs." },
  { "mins", "Minutes of metering since the last reset." }, { "outmode", "Output: 0=4-20 mA 1=0-5 V 2=0-10 V" },
  { "maxflow", "Maximum calibrated flow, SFPS." }, { "max_atod", "High A/D cut-off." },
  { "zero", "Flow at minimum output (4 mA or 0 V)." }, { "sensor", nullptr },
  { "tslp", "Slope of the temperature equation." }, { "tcslp", nullptr }, { "tcslp1", nullptr },
  { "Ref_a", nullptr }, { "Ref_b", nullptr }, { "Delt_a", nullptr }, { "Delt_b", nullptr } };
const char *expectedName(int i) { return KNOWN[i].name; }
const char *help(const char *name) { for (const Known &k : KNOWN) if (!strcmp(k.name, name)) return k.text; return nullptr; }

bool hasInputMode(const char *t, size_t n) {
  static const char want[] = "inputmode?"; size_t k = 0;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)t[i];
    if (c <= ' ' || c > 0x7E) continue;
    c = (unsigned char)tolower(c);
    if (c == (unsigned char)want[k]) { if (!want[++k]) return true; }
    else k = c == 'i' ? 1 : 0;
  }
  return false;
}

static bool numStart(const char *p) { if (*p == '-' || *p == '+') p++; if (*p == '.') p++; return isdigit((unsigned char)*p) != 0; }

// "c1=12.345678", "outf 210", "eu67 (C)", and value first: "1.000000=Scale", "82.31 Heat on", "082-Heat on"
bool parseRow(const char *line, DumpEntry &out) {
  char b[48]; while (*line == ' ') line++;
  cpy(b, sizeof b, line);
  size_t l = strlen(b); while (l && strchr(" ,<>", b[l - 1])) b[--l] = 0;
  if (!l) return false;
  if (numStart(b)) {                                                        // the value comes first
    size_t i = strspn(b, "+-.0123456789");
    size_t v = i; while (v && b[v - 1] == '-') v--;                         // "082-Heat on": the dash is a separator
    const char *name = b + i; while (*name == ' ' || *name == '=' || *name == '-') name++;
    if (!*name) return false;
    cpy(out.value, sizeof out.value, b, v); cpy(out.name, sizeof out.name, name);
    for (const Known &k : KNOWN) if (!strcasecmp(k.name, out.name)) cpy(out.name, sizeof out.name, k.name);
    return true;
  }
  const Known *best = nullptr; size_t bl = 0;                                 // the longest documented name the line starts with
  for (const Known &k : KNOWN) { size_t kl = strlen(k.name); if (kl > bl && !strncasecmp(b, k.name, kl)) { best = &k; bl = kl; } }
  if (best) {
    const char *p = b + bl; bool glued = numStart(p) && *p != '-';
    if (!glued || !strcmp(best->name, "eu")) {                               // only "eu67" is documented without a separator
      while (*p == ' ' || *p == '=' || *p == ':') p++;
      if (numStart(p)) { cpy(out.name, sizeof out.name, best->name); cpy(out.value, sizeof out.value, p); return true; }
    }
  }
  char *sep = strpbrk(b, "=:"); if (!sep) sep = strchr(b, ' ');               // a name the manual does not list: keep it as it came
  if (!sep) return false;
  const char *p = sep; while (*p == ' ' || *p == '=' || *p == ':') p++;
  if (!numStart(p)) return false;
  cpy(out.name, sizeof out.name, b, (size_t)(sep - b)); cpy(out.value, sizeof out.value, p);
  size_t nl = strlen(out.name); while (nl && out.name[nl - 1] == ' ') out.name[--nl] = 0;
  return nl > 0;
}

bool Session::reported(const char *name) const { for (int i = 0; i < n_; i++) if (!strcmp(rows_[i].name, name)) return true; return false; }
int Session::missing() const { int m = 0; for (const Known &k : KNOWN) if (!reported(k.name)) m++; return m; }

// ---------------------------------------------------------------- operations
void Session::tx(const char *s) { io_.write(io_.ctx, s, strlen(s)); rxLen_ = 0; sentAt_ = lastRx_ = io_.now(io_.ctx); }
void Session::begin(Op o) { op_ = o; result_ = R_NONE; step_ = tries_ = 0; rxLen_ = 0; note_ = ""; }
void Session::finish(Result r, const char *note) { op_ = OP_IDLE; result_ = r; note_ = note; }

void Session::connect() { begin(OP_CONNECT); conn_ = C_UNKNOWN; tx("\r"); }
void Session::startDump() { begin(OP_DUMP); n_ = 0; complete_ = cancel_ = listStarted_ = false; tx("\r"); }
void Session::cancelDump() { if (op_ == OP_DUMP) cancel_ = true; }
void Session::startMonitor() { begin(OP_MONITOR); flow_[0] = info_[0] = 0; lnLen_ = esc_ = 0; lines_ = 0; lineMs_ = lastRx_ = io_.now(io_.ctx); }

// ---------------------------------------------------------------- live text
static bool has(const char *h, const char *w) { size_t n = strlen(w); for (; *h; h++) if (!strncasecmp(h, w, n)) return true; return false; }
void Session::feedLine(uint32_t now) {
  ln_[lnLen_] = 0; while (lnLen_ && ln_[lnLen_ - 1] == ' ') ln_[--lnLen_] = 0;
  const char *p = ln_; while (*p == ' ') p++;
  lnLen_ = 0;
  if (strlen(p) < 2) return;                                                   // empty, or the echoed T
  static const char *const RATE[] = { "SFPS", "SCFM", "LBS/H", "LB/H", "SMPS", "NCMH", "KG/H" };
  bool rate = false; for (const char *u : RATE) if (has(p, u)) rate = true;
  cpy(rate ? flow_ : info_, sizeof flow_, p); lines_++; lineMs_ = now;
}

void Session::service() {
  uint32_t now = io_.now(io_.ctx);
  char b[64]; size_t n = io_.read(io_.ctx, b, sizeof b);
  if (op_ == OP_IDLE) return;                                                  // in T the meter keeps talking: dropped
  if (op_ == OP_MONITOR) {
    for (size_t i = 0; i < n; i++) {
      unsigned char c = (unsigned char)b[i];
      if (esc_) { esc_ = (esc_ == 1 && c == 'Y') ? 2 : (uint8_t)(esc_ - 1); continue; }   // ESC + 1 byte; VT52 ESC Y + 2 more
      if (c == 0x1B || c == '\r' || c == '\n') { feedLine(now); if (c == 0x1B) esc_ = 1; continue; }
      if (c >= 0x20 && c < 0x7F && lnLen_ < sizeof ln_ - 1) ln_[lnLen_++] = (char)c;
    }
    if (n) lastRx_ = now; else if (lnLen_ && now - lastRx_ >= QUIET_MS) feedLine(now);
    return;
  }
  if (n) {
    if (rxLen_ + n > sizeof rx_) { size_t drop = rxLen_ + n - sizeof rx_; memmove(rx_, rx_ + drop, rxLen_ - drop); rxLen_ -= drop; }
    memcpy(rx_ + rxLen_, b, n); rxLen_ += n; lastRx_ = now;
  }
  bool prompt = hasInputMode(rx_, rxLen_);
  uint32_t quiet = now - lastRx_;
  if (rxLen_ ? quiet >= (prompt ? PROMPT_MS : QUIET_MS) : now - sentAt_ >= REPLY_MS) onQuiet(now, prompt);
  else if (rxLen_ && !prompt && step_ == 0 && now - sentAt_ >= REPLY_MS) onQuiet(now, false);   // a stream with no gap in it
}

// Every line in rx_ that holds a value becomes a row. question: the meter asked something (never answered from here).
bool Session::takeRows(bool &question) {
  bool any = false; question = false;
  char line[48]; size_t l = 0; uint8_t esc = 0;
  for (size_t i = 0; i <= rxLen_; i++) {
    unsigned char c = i < rxLen_ ? (unsigned char)rx_[i] : '\r';
    if (esc) { esc = (esc == 1 && c == 'Y') ? 2 : (uint8_t)(esc - 1); if (i < rxLen_) continue; }
    if (c == 0x1B || c == '\r' || c == '\n') {
      line[l] = 0;
      if (l) {
        DumpEntry e;
        if (hasInputMode(line, l)) {}
        else if (strchr(line, '?')) question = true;
        else if (parseRow(line, e)) {
          any = true;
          if (strcmp(e.name, "Heat on") && strcmp(e.name, "Scale")) listStarted_ = true;
          if (n_ && !strcmp(rows_[n_ - 1].name, e.name)) rows_[n_ - 1] = e;     // printed again after a repeated ENTER
          else if (n_ < ROWS_MAX) rows_[n_++] = e;
        }
      }
      l = 0; if (c == 0x1B) esc = 1;
      continue;
    }
    if (c >= 0x20 && c < 0x7F && l < sizeof line - 1) line[l++] = (char)c;
  }
  return any;
}

void Session::onQuiet(uint32_t now, bool prompt) {
  if (step_ == 0) {                                                            // both operations start with ENTER -> "Input mode?"
    if (prompt) {
      conn_ = C_READY; tries_ = 0;
      if (op_ == OP_CONNECT) { tx("T\r"); finish(R_OK, ""); return; }
      if (cancel_) { tx("T\r"); finish(R_FAILED, "cancelled"); return; }
      step_ = 1; tx("D\r"); return;
    }
    char t[sizeof rx_ + 1]; memcpy(t, rx_, rxLen_); t[rxLen_] = 0;
    for (size_t i = 0; i < rxLen_; i++) if (!t[i]) t[i] = ' ';
    if (has(t, "menu:")) { conn_ = C_ST51; finish(R_FAILED, "ST51 type meter"); return; }
    if (strchr(t, '?')) { conn_ = C_QUESTION; finish(R_FAILED, "the meter is waiting for an answer"); return; }
    if (++tries_ < 3) { tx("\r"); return; }
    conn_ = rxLen_ ? C_ODD : C_NO_REPLY; finish(R_FAILED, rxLen_ ? "unexpected reply" : "no answer"); return;
  }
  // ---- D
  bool question; bool any = takeRows(question);
  if (prompt) {
    complete_ = listStarted_ && !cancel_;
    tx("T\r");
    finish(complete_ ? R_OK : R_FAILED, cancel_ ? "cancelled" : listStarted_ ? "" : "the meter listed no values");
    return;
  }
  if (question) { finish(R_FAILED, "the meter asked a question"); return; }
  if (n_ >= ROWS_MAX) { finish(R_FAILED, "too many values"); return; }
  if (!listStarted_) {                                                         // the heater self test: wait, do not push it
    rxLen_ = 0;
    if (reported("Scale") && now - lastRx_ >= LIST_MS) { listStarted_ = true; tx("\r"); return; }
    if (now - sentAt_ >= HEAT_MS) finish(R_FAILED, "the self test did not finish");
    return;
  }
  if (any) { tries_ = 0; tx("\r"); return; }
  if (rxLen_) { if (++tries_ < 5) { tx("\r"); return; } finish(R_FAILED, "unexpected reply"); return; }
  if (++tries_ < 3) { tx("\r"); return; }
  finish(R_FAILED, "the meter stopped answering");
}

}  // namespace af88
