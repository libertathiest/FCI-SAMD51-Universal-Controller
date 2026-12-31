// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// A simulated ST51 / ST75 meter, for testing the controller's ST51 product without a meter.
// Pure C++ (no Arduino calls): the same model runs in host tests on a PC.
//
// Formats come from recordings of real meters (D-menu 2026-09-08, T stream 2026-09-10, mode menu from the ST51 page):
//   - letter menu prompt  "menu: >", every typed character echoed, lines end CR LF
//   - D: each ENTER prints "Label:  \r\n value>" (fixed-width text padded with NULs); after the last
//     parameter the meter drops into T; one more ENTER returns to "menu: >"
//   - T: a group "\x1bL<flow> <units>\n<temp> Degrees F\n<total> SCF" about every 500 ms until ENTER
//   - ESC then ENTER shows the mode menu "Mode? 1=RS-232 2=Modbus 3=HART 4=Config 5=Update Firmware >"
//   - Y then 357 opens the command line ("Enter Cmd:"): RSN REU RL0 RCM RCX read values
// The Z (flow unit set-up) dialog here is INVENTED to exercise menu / value / Y-N / passcode handling: the real
// meter's Z screens are not recorded yet.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace st51sim {

struct Config {
  bool startAtLetterMenu = true;   // false: starts in a non-RS-232 mode (silent) until ESC, ENTER, 1
  bool silentOtherModes = true;    // HART / Modbus: no answers to anything but ESC
  uint16_t tDelayMs = 0;           // the first T group after the last D parameter comes this long after ESC T (the real meter is sometimes slow)
  // Seen on ST50 meters 2026-11-18: the meter sometimes runs one row ahead of the controller's ENTERs.
  bool dBannerTakesCr = false;     // D acts on the keystroke and the CR after it answers "Change it?": banner, heading and first pair come in one go
  int dAheadAt = -1;               // after printing this D row the meter prints the next row too, without waiting for ENTER
};

class Meter {
 public:
  explicit Meter(const Config &cfg = Config());
  void feed(char c, uint32_t nowMs);                         // a byte from the controller
  size_t take(char *out, size_t max, uint32_t nowMs);        // bytes the meter sends (T group timing uses nowMs)

  enum State : uint8_t { S_SILENT, S_MODE_MENU, S_LETTER, S_D, S_T, S_CLI_PASS, S_CLI,
                         S_Z_PASS, S_Z_EM, S_Z_UNITS, S_Z_ASK, S_Z_CONT, S_Z_VAL, S_Z_PCT, S_L_PASS, S_L_ASK, S_L_TRIM,
                         S_STUCK };                          // answers every ENTER with "ESC 04 @@@" until reset() (a power cycle)
  void stick() { state_ = S_STUCK; tStarted_ = false; inLen_ = 0; }   // test hook: a dialog left half-finished
  State state() const { return state_; }
  const char *unitName() const;
  float cmin() const { return cmin_; }
  float cmax() const { return cmax_; }
  float lineSize() const { return line_; }
  int zWrites() const { return zWrites_; }                   // times a Z dialog saved changes (test hook)
  int unitsCode() const { return units_; }
  void reset(bool atLetterMenu) { head_ = tail_ = 0; inLen_ = 0; later_[0] = 0; tStarted_ = false; state_ = atLetterMenu ? S_LETTER : S_SILENT; }   // test hook

 private:
  void put(const char *s);
  void putc_(char c);
  void line(const char *cmd);                                // a completed input line
  void prompt();
  void dPair(int i);
  void tGroup();

  Config cfg_;
  State state_;
  char in_[24]; uint8_t inLen_ = 0;
  char outq_[900]; uint16_t head_ = 0, tail_ = 0;
  int dIndex_ = 0;
  uint32_t lastT_ = 0, tHold_ = 0; bool tStarted_ = false;      // tHold_: no T group before this time (a late first group)
  float total_ = 228.9f;
  // Z dialog (ST75 650634, recorded 2026-10-21 with password 639; the "Yes" paths are still invented: a lone '#' asks for the number)
  int units_ = 1; float cmin_ = 100.0f, cmax_ = 4300.0f, line_ = 16.0f;
  float tmin_ = -17.77777f, tmax_ = 65.555557f; bool pct_ = false;
  uint8_t zStage_ = 0;                                       // 0 CMinflow, 1 Maximum flow (info), 2 CMaxflow, 3 CMintemp, 4 CMaxtemp, 5 Percent of Range
  int zWrites_ = 0;
  char later_[64] = ""; uint32_t laterAt_ = 0;               // text the meter prints a few seconds after the rest (the E/M question)
  void zAsk();                                               // print the question for zStage_
  void zNext();                                              // next stage, or back to live flow after the last
  uint32_t tNow_ = 0;
  // L (output trim), from FCI cal procedure 19EN000050 App. 2 (firmware 3.x), NOT recorded on a 6.05 meter
  int lDac_[8] = { 3260, 623, 3850, 0, 3256, 651, 3851, 0 }; uint8_t lIdx_ = 0;
  void lAsk();
 public:
  int lDacValue(int i) const { return lDac_[i]; }             // test hook: the DAC being trimmed
  int lIndex() const { return lIdx_; }
};

}  // namespace st51sim
