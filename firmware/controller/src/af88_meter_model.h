// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// A simulated AF88, for host tests only. Texts follow FCI manual 003182 Rev. A pages 3-1, 3-7 and 5-3; line ends, echo,
// timing and the T layout are ASSUMED. Values are INVENTED. Replace with a recording from a real meter when there is one.
#pragma once
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <stdint.h>

namespace af88sim {
struct Config {
  bool echo = true, startAtQuestion = false, spacedPrompt = false, vt52 = false, dieInList = false;
  uint32_t heatMs = 4000; int loseEnter = -1; uint32_t tEveryMs = 700;
};
static const char *const LIST[] = { "c1=12.345678", "c2=-3.456789", "c3=0.123456", "c4=0.000000", "c5=0.000000", "c6=0.000000", "c7=0.000000", "c8=0.000000",
  "c9=0.000000", "c10=0.000000", "c11=0.000000", "c12=0.000000", "c13=0.000000", "c14=0.000000", "c15=0.000000", "c16=0.000000",
  "caltemp 72", "caltemp1 73", "balance 128", "outz 41\r\noutf 210", "heater_i 175", "toff -357", "factor 23.561945", "eu67 (C)", "Tot 0", "tflow 0.000000",
  "mins 123.500000", "outmode 0", "maxflow 150.000", "max_atod 6500", "zero 0.000000", "sensor 1", "tslp 0.237560", "tcslp 0.171400", "tcslp1 0.000000",
  "Ref_a 1980", "Ref_b 1981", "Delt_a 1204", "Delt_b 1205" };
static const int N_LIST = sizeof LIST / sizeof LIST[0];     // 39 stops, 40 values (outz and outf come together, as page 5-3 shows)

class Meter {
 public:
  explicit Meter(const Config &c) : c_(c) { st_ = c.startAtQuestion ? ASK : FLOW; }
  std::string sent;                                          // every byte the controller sent
  bool metering() const { return st_ == FLOW; }
  void feed(char ch, uint32_t now) {
    sent += ch; now_ = now;
    if (st_ == DEAD) return;
    if (ch != '\r') { in_ += ch; if (c_.echo) out_ += ch; return; }
    std::string cmd = in_; in_.clear(); out_ += "\r\n";
    if (st_ == HEAT) { early_++; return; }
    if (st_ == FLOW) { st_ = PROMPT; prompt(); return; }
    if (st_ == ASK) { out_ += "Set Defaults?"; return; }
    if (st_ == PROMPT) {
      if (cmd == "T") { st_ = FLOW; lastT_ = now; }
      else if (cmd == "D") { st_ = HEAT; heatEnd_ = now + c_.heatMs; out_ += "Heat on wait!\r\n"; }
      else prompt();
      return;
    }
    if (enters_++ == c_.loseEnter) return;                    // a lost keystroke
    next();
  }
  size_t take(char *b, size_t max, uint32_t now) {
    now_ = now;
    if (st_ == HEAT && now >= heatEnd_) { out_ += "82.31 Heat on,\r\n1.000000=Scale,\r\n"; st_ = LISTING; i_ = 0; next(); while (early_ > 0) { early_--; next(); } }
    if (st_ == FLOW && now - lastT_ >= c_.tEveryMs) { lastT_ = now; flip_ = !flip_; out_ += c_.vt52 ? "\x1bY  45.2 SCFM" : "45.2 SCFM\r\n"; out_ += c_.vt52 ? "\x1bY! " : ""; out_ += flip_ ? "71.8 Degrees F" : "1234.5 SCF"; if (!c_.vt52) out_ += "\r\n"; }
    size_t n = 0; while (n < max && !out_.empty()) { b[n++] = out_[0]; out_.erase(0, 1); }
    return n;
  }
 private:
  enum St { FLOW, PROMPT, HEAT, LISTING, ASK, DEAD };
  void prompt() { out_ += c_.spacedPrompt ? "Input mode ?<" : "Input Mode?"; }
  void next() { if (st_ != LISTING) return; if (c_.dieInList && i_ == 10) { st_ = DEAD; return; } if (i_ < N_LIST) out_ += LIST[i_++]; else { st_ = PROMPT; prompt(); } }
  Config c_; St st_; std::string in_, out_; int i_ = 0, enters_ = 0, early_ = 0; uint32_t now_ = 0, heatEnd_ = 0, lastT_ = 0; bool flip_ = false;
};
}  // namespace af88sim
