// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// ST51 / ST75 meter session: a non-blocking state machine that talks to the meter over RS-232 (9600 8N1).
// Plain C++ with an abstract serial Io, so the same code runs against the simulated meter in host tests,
// against a simulated meter on a PC, and on the real board.
//
// Rules learned on real meters (see the ST51 browser page): commands are upper case ended with CR; a reply is
// complete when it ends with a prompt (">" or "Enter Cmd:") or after 300 ms of silence; a second "T" while T
// streams EXITS T; one ENTER leaves T; ESC then ENTER brings up the mode menu.
#pragma once
#include "st51_parse.h"

namespace st51 {

struct Io {
  void *ctx;
  size_t (*read)(void *ctx, char *buf, size_t max);       // bytes received (non-blocking)
  void (*write)(void *ctx, const char *buf, size_t n);
  uint32_t (*now)(void *ctx);                             // milliseconds
};

struct Identity {
  char serial[16]; int unitsCode; float lineSize, cmin, cmax;
  bool haveSerial, haveUnits, haveLine, haveCmin, haveCmax;
};
const char *unitsName(int code);                           // 0 SFPS 1 SCFM 2 SCFH 3 LB/H 4 GPM 5 SMPS 6 NCMH 7 NCMM 8 KG/H 9 LPM 10 SCMH 11 NMPS 12 SCMM

struct Monitor {
  float flow, temp, total; char unit[12]; char tunit[12];   // tunit: the temperature unit the meter prints
  bool hasTotal;                                           // the stream carried a third (total) line
  uint32_t groups;                                         // complete T groups seen
  uint32_t lastMs;                                         // time of the last complete group
};

struct Delta {                                             // B: the Delta R balance the meter streams (Delta_r, Ref_r)
  float delta, ref; uint32_t rows; uint32_t lastMs;
};

struct DumpEntry { char name[20]; char value[24]; };
constexpr int DUMP_MAX = 128;

class Session {
 public:
  explicit Session(const Io &p) : io_(p) {}
  void service();                                          // call as often as possible

  enum Op : uint8_t { OP_IDLE, OP_CONNECT, OP_RS232, OP_IDENTITY, OP_MONITOR, OP_DELTA, OP_LEAVE_MONITOR, OP_DUMP, OP_DIALOG, OP_CAL, OP_CLI };
  enum Conn : uint8_t { C_UNKNOWN, C_READY, C_MODE_MENU, C_NO_REPLY, C_ODD, C_STUCK, C_INPUT_MODE };   // C_INPUT_MODE: an older FCI meter (AF88 family) answered "Input mode?"; it was put back in T.  C_STUCK: the meter answers "ESC 04 @@@"; any operation ends R_FAILED with it
  enum Result : uint8_t { R_NONE, R_OK, R_FAILED };

  // ---- operations (each starts work; poll op()/result())
  void connect();                  // ENTER; if no "menu: >", ESC then ENTER to look for the mode menu
  void chooseRs232();              // only from C_MODE_MENU: sends "1" and waits for the letter menu
  void readIdentity();             // Y, 357, RSN REU RL0 RCM RCX, back to the menu
  void cliCommand(const char *cmd);   // Y, 357, ONE command-line command (read or write), its reply in cliText(), then back to the letter menu
  const char *cliText() const { return cliOut_; }
  void cliWriteWithPassword(const char *cmd, const char *pass);   // cliCommand; if the meter asks for a password, send pass once
  bool cliPasswordRefused() const { return pwdRefused_; }        // the meter asked again after pass: it was refused
  void readCal();                  // Y, 357, then the read-only reads of the Cal Flow Data fields (MinFlow ... C2[5]); no write is ever sent
  void startMonitor();             // T
  void startDelta();               // B: the meter streams Delta_r, Ref_r rows until ENTER
  const Delta &delta() const { return delta_; }
  void stopDelta() { stopMonitor(); }   // one ENTER, expect "menu: >"
  void stopMonitor();              // one ENTER, expect "menu: >"
  void startDump();                // D, then ENTER for each parameter
  void cancelDump();
  void abort();                    // give up the current operation at once (the meter may still be inside a command: reconnect afterwards)
  void send(const char *text);     // dialog: text + CR; the classified reply lands in reply() (waits 4 s for it)
  void sendEsc();
  void sendKey(char c);            // one raw keystroke, no CR, no reply awaited (L trim: the meter acts on U / P at once; a CR would keep the value and move on)
  void sendEnter() { send(""); }

  Op op() const { return op_; }
  Result result() const { return result_; }
  Conn conn() const { return conn_; }
  const Info &reply() const { return reply_; }             // last complete reply, classified
  bool replyFresh() const { return replyFresh_; }
  void clearReplyFlag() { replyFresh_ = false; }
  const Identity &identity() const { return id_; }
  static constexpr int CAL_N = 14;
  const char *calLabel(int i) const;
  const char *calCommand(int i) const;
  const char *calValue(int i) const { return cal_[i]; }       // the meter's reply, "" = not read yet, "?" = the meter did not know it
  bool calDone() const { return calDone_; }
  const Monitor &monitor() const { return mon_; }
  bool monitorStale(uint32_t ms = 3000);
  int dumpCount() const { return nDump_; }
  const DumpEntry &dumpEntry(int i) const { return dump_[i]; }
  bool dumpDone() const { return dumpDone_; }
  const char *dumpNote() const { return dumpNote_; }
  DumpEntry *dumpBuffer() { return dump_; }                // lent to the AF88 product, which never runs at the same time

 private:
  void tx(const char *s, size_t n);
  void txLine(const char *s);
  void begin(Op o, uint16_t timeoutMs);
  void finish(Result r);
  bool collect();                                          // gather bytes; true when a reply is complete
  void feedMonitor(const char *b, size_t n);
  void commitGroup(uint32_t now);
  void onReply();
  void identityStep();
  void calStep();
  void cliStep();
  void cliSendNext();
  void dumpStep();
  void splitDumpReply();                                  // a reply holding several D rows: keep all but the last, leave the last in rx_
  void addDumpRow(const Info &seg);
  void recoverStep();
  bool cliValue(const char *mnemonic, char *out, size_t cap);

  Io io_;
  Op op_ = OP_IDLE; Result result_ = R_NONE; Conn conn_ = C_UNKNOWN;
  uint8_t step_ = 0, tries_ = 0;
  uint32_t deadline_ = 0, lastRx_ = 0, started_ = 0, escAt_ = 0;
  char rx_[220]; size_t rxLen_ = 0;
  Info reply_; bool replyFresh_ = false;
  Identity id_ = {};
  Monitor mon_ = {};
  Delta delta_ = {}; char dLine_[32]; uint8_t dLen_ = 0;
  void feedDelta(const char *b, size_t n);
  uint8_t gIdx_ = 0; bool gActive_ = false; char gLine_[32]; uint8_t gLen_ = 0; float gv_[3]; char gunit_[12]; char tunit_[12];
  DumpEntry dump_[DUMP_MAX]; int nDump_ = 0; bool dumpDone_ = false; char dumpNote_[40];
  char sent_[24] = "";                                    // the last text sent: the meter echoes it
  bool waitingEsc_ = false, escPend_ = false;
  uint8_t gHave_ = 0;
  char cal_[CAL_N][20] = {}; bool calDone_ = false;
  char cliCmd_[48] = "", cliOut_[200] = ""; uint8_t cliPos_ = 0;
  char cliPass_[8] = ""; bool pwdSent_ = false, pwdRefused_ = false;
  bool escT_ = false;                                      // the reply being handled contained ESC T (the meter switched to its live display)
  uint32_t lateUntil_ = 0;                                 // after a dialog reply: the meter may still add to it (the Z units warning, then its question)
};

DumpEntry *sharedDumpBuffer();                             // the ST51 product's dump buffer (app_st51.cpp): RAM is tight

}  // namespace st51
