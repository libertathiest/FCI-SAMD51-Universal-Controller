// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// ST51 / ST75 meter reply classifier (pure C++, no Arduino calls, so it can be unit-tested on a PC).
//
// The meter is the authority on its own menus. This code never assumes a menu tree: it reads what the
// meter printed, decides what KIND of prompt it is, and the UI shows the matching control. The user
// supplies every answer, so a misread costs a wrong widget, never a wrong value in the meter.
// Rules ported from the ST51 browser page (st51_builder), which learned them on real meters.
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace st51 {

enum Kind : uint8_t {
  K_EMPTY,       // nothing printable
  K_PROMPT,      // idle at the letter menu:  "menu: >"
  K_PASSCODE,    // asks for a password / code
  K_YESNO,       // "... Y/N"
  K_MENU,        // two or more numbered choices:  "1=RS-232   2=Modbus"
  K_CONTINUE,    // "press ENTER" / "ENTER to continue"
  K_VALUE,       // asks for a number or text:  "Enter ..."
  K_READING,     // live flow lines:  "0.000   SCFM"
  K_PAIR,        // D-menu shape:  "Label:" newline "value>"
  K_UNKNOWN,     // show the text, offer ENTER / ESC / type
};

constexpr uint8_t MAX_LINES = 6, LINE_LEN = 28, MAX_OPTIONS = 12, OPT_LABEL = 22;

struct Option { char key[3]; char label[OPT_LABEL]; };
struct Reading { float value; char unit[12]; };

struct Info {
  Kind kind = K_EMPTY;
  uint8_t nLines = 0;
  char lines[MAX_LINES][LINE_LEN];     // cleaned text, one entry per line
  uint8_t nOptions = 0;
  Option options[MAX_OPTIONS];
  uint8_t nReadings = 0;
  Reading readings[MAX_LINES];
  char name[LINE_LEN];                 // K_PAIR: label without the colon
  char value[LINE_LEN];                // K_PAIR: value without the '>' prompt
  char prompt[LINE_LEN * 2];           // K_PASSCODE / K_YESNO / K_VALUE / K_CONTINUE: the question
  bool enterIsNo = false;              // K_YESNO without "Y/N": the meter takes Y for yes and a bare ENTER for no
};

// Remove control codes the LCD terminal sends: ESC + next byte, NUL, bell, etc. Keeps CR/LF/TAB.
// Returns the new length; `out` may equal `in`.
size_t clean(const char *in, size_t n, char *out);

// Classify one reply (everything the meter sent since the last command).
// `echo` is the text just sent to the meter (or nullptr): the meter echoes typed characters, so a first line equal
// to it is dropped before classifying (short leading lines of up to 3 characters are dropped regardless).
void classify(const char *text, size_t n, Info &info, const char *echo = nullptr);

bool endsWithPrompt(const char *text, size_t n);   // "...>" or "Enter Cmd:" at the end: the reply is complete
bool meterStuck(const char *text, size_t n);       // the meter's error reply to every ENTER ("ESC 04 @@@"): only a power cycle clears it
const char *kindName(Kind k);

}  // namespace st51
