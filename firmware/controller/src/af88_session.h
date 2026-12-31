// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// AF88 / AF89 meter session (RS-232, 9600 8N1), READ ONLY. Plain C++ with an abstract serial Io, like st51_session.*.
//
// SOURCE: FCI manual 003182 Rev. A (AF88S / AF89S, 2001). NOTHING HERE HAS BEEN SEEN ON A REAL METER YET (2026-12-21).
//   - ENTER brings up "Input mode?"; commands are one upper-case letter + ENTER
//   - D: "Heat on wait!", "##.## Heat on", "#.######=Scale", then one value per ENTER, then "Input mode?"
//   - T: normal operation. The meter does not totalize while it sits at "Input mode?", so every operation ends with T.
// The only bytes this code can send are CR, "D" CR and "T" CR. It never sends K, L, M, N, O, V, W or Z, and never answers a question.
// "Input mode?" is not proof of an AF88: FCI's ST98 manual shows the same prompt.
#pragma once
#include "st51_session.h"        // Io and DumpEntry (the dump buffer is shared with the ST51 product: RAM is tight)

namespace af88 {

using st51::Io;
using st51::DumpEntry;
constexpr int ROWS_MAX = st51::DUMP_MAX;

bool hasInputMode(const char *text, size_t n);              // "Input mode?" anywhere, any case, any spacing
bool parseRow(const char *line, DumpEntry &out);            // one D line -> name + value; false: not a value line
const char *help(const char *name);                         // what a D value is, from the manual's glossary; nullptr if not described
constexpr int N_EXPECTED = 42;                              // the names the manual lists for D (with Heat on and Scale)
const char *expectedName(int i);

class Session {
 public:
  Session(const Io &io, DumpEntry *rows) : io_(io), rows_(rows) {}
  enum Op : uint8_t { OP_IDLE, OP_CONNECT, OP_DUMP, OP_MONITOR };
  enum Conn : uint8_t { C_UNKNOWN, C_READY, C_ST51, C_QUESTION, C_NO_REPLY, C_ODD };   // C_QUESTION: the meter waits for an answer: hands off
  enum Result : uint8_t { R_NONE, R_OK, R_FAILED };

  void service();
  void connect();                // ENTER, look for the prompt, put the meter back in T
  void startDump();              // ENTER, D, ENTER per value, T
  void cancelDump();             // step to the end of the list without keeping it (the manual gives no way out of D)
  void startMonitor();           // listen to the T stream; sends nothing
  void stopMonitor() { op_ = OP_IDLE; }

  Op op() const { return op_; }
  Conn conn() const { return conn_; }
  Result result() const { return result_; }
  int rowCount() const { return n_; }
  const DumpEntry &row(int i) const { return rows_[i]; }
  bool complete() const { return complete_; }               // the meter came back to "Input mode?" by itself
  bool cancelled() const { return cancel_; }
  const char *note() const { return note_; }
  int missing() const;                                      // names from the manual this meter did not report
  bool reported(const char *name) const;
  const char *flowLine() const { return flow_; }            // T: the meter's own text, not reinterpreted
  const char *infoLine() const { return info_; }            // T: temperature or total, whichever came last
  uint32_t lines() const { return lines_; }
  uint32_t lastLineMs() const { return lineMs_; }

 private:
  void tx(const char *s);
  void begin(Op o);
  void finish(Result r, const char *note);
  void onQuiet(uint32_t now, bool prompt);
  bool takeRows(bool &question);
  void feedLine(uint32_t now);

  Io io_; DumpEntry *rows_;
  Op op_ = OP_IDLE; Conn conn_ = C_UNKNOWN; Result result_ = R_NONE;
  uint8_t step_ = 0, tries_ = 0;
  bool complete_ = false, cancel_ = false, listStarted_ = false;
  const char *note_ = "";
  int n_ = 0;
  uint32_t sentAt_ = 0, lastRx_ = 0, lines_ = 0, lineMs_ = 0;
  char rx_[200]; uint8_t rxLen_ = 0;
  char flow_[24] = "", info_[24] = "", ln_[24]; uint8_t lnLen_ = 0, esc_ = 0;
};

}  // namespace af88
