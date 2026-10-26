// Host test for src/st51_parse.cpp: real recorded meter replies must classify the way the page does.
//   c++ -std=c++11 -Wall -I../src tools/test_st51_parse.cpp src/st51_parse.cpp -o /tmp/test_st51 && /tmp/test_st51
#include "../src/st51_parse.h"
#include <stdio.h>
#include <string.h>
using namespace st51;

static int fails = 0;
static void expect(const char *what, const char *text, size_t n, Kind want, const char *name = nullptr, const char *value = nullptr) {
  Info i; classify(text, n, i);
  bool ok = i.kind == want;
  if (ok && name && strcmp(i.name, name)) ok = false;
  if (ok && value && strcmp(i.value, value)) ok = false;
  printf("%s %-34s -> %-9s", ok ? "ok  " : "FAIL", what, kindName(i.kind));
  if (i.kind == K_PAIR) printf(" [%s] = [%s]", i.name, i.value);
  if (i.kind == K_MENU) { printf(" heading [%s]:", i.prompt); for (int k = 0; k < i.nOptions; k++) printf(" %s=%s;", i.options[k].key, i.options[k].label); }
  if (i.kind == K_READING) for (int k = 0; k < i.nReadings; k++) printf(" %.3f|%s", i.readings[k].value, i.readings[k].unit);
  if (!ok) { fails++; printf("   (wanted %s)", kindName(want)); }
  printf("\n");
}
#define T(what, lit, kind, ...) expect(what, lit, sizeof(lit) - 1, kind, ##__VA_ARGS__)

int main() {
  // --- recorded 2026-09-08, live meter (650633), raw replies to ENTER in the D menu
  T("D echo + first pair",   "D\n\nRefr Slope:  \n 0.5681818>", K_PAIR, "Refr Slope", "0.5681818");
  T("pair",                  "Refr Offset:  \n -14.77272>", K_PAIR, "Refr Offset", "-14.77272");
  T("pair with text value",  "State0:  \n High to Low>", K_PAIR, "State0", "High to Low");
  T("pair, mA text",         "Outmode:  \n mA Flow | mA Temp>", K_PAIR, "Outmode", "mA Flow | mA Temp");
  T("pair with NUL padding", "User Name:  \nFCI\0\0\0\0\0\0\0\0\0\0\0\0\0>", K_PAIR, "User Name", "FCI");
  T("pair, serial",          "Serial#:  \n650633\0\0\0\0\0\0\0\0\0\0>", K_PAIR, "Serial#", "650633");
  T("pair, small integer",   "Model#:  \n 0>", K_PAIR, "Model#", "0");
  T("T stream (ESC codes)",  "\x1bT\n\x1bL0.000       SCFM \n86.3   Degrees F \n228.9        SCF", K_READING);
  T("T stream group only",   "0.000       SCFM \n86.2      Degrees F\n228.9               SCF", K_READING);
  T("prompt",                "menu: >", K_PROMPT);
  T("prompt with CR/LF",     "\r\nmenu: >", K_PROMPT);
  // --- shapes from the page's engine and the ST51A main menu
  T("ST51A mode menu",       "Mode?\n1=RS-232   2=Modbus\n3=HART     4=Config\n5=Update Firmware >", K_MENU);
  T("pass thru banner",      "ST51A/75A Pass Thru\n(ESC to exit)", K_UNKNOWN);
  T("passcode",              "Enter passcode:", K_PASSCODE);
  T("password",              "Password:", K_PASSCODE);
  T("yes/no",                "Reset totalizer? Y/N >", K_YESNO);
  T("continue",              "Press ENTER to continue", K_CONTINUE);
  T("value",                 "Enter line size:", K_VALUE);
  T("CLI prompt",            "Enter Cmd:", K_VALUE);   // 'Enter ...' reads as a value prompt: the UI treats CLI separately
  // --- recorded 2026-10-21, ST75 650634 (Z, password 639)
  T("Z warning text",        "639\r\nChanging Units\r\nresets Totalizer\r\nand Rollover", K_UNKNOWN);
  T("Z units E/M prompt",    "\r\nE for English\r\nM for Metric >", K_MENU);
  T("Z English units menu",  "E\n\r\n0=SFPS, 1=SCFM\r\n2=SCFH, 3=LB/H\r\n4=GPM         #", K_MENU);
  T("lone # entry prompt",   "\r\n#", K_VALUE);
  T("text then # prompt",    "Line size\r\n#", K_VALUE);
  T("Z unit list, comma no space", "10=SCMH\r\n11=NMPS,12=SCMM #", K_MENU);
  T("Z CMinflow question",   "CMinflow: 0.0000000\r\nChange? (Y/N)", K_YESNO);
  T("Z Maximum flow info",   "Maximum flow: 101.57\r\nEnter to continue", K_CONTINUE);
  T("Z percent of range",    "Percent of Range\r\nis: OFF\r\nChange to ON?>", K_YESNO);
  T("V menu, Y/N on the 5th line", "V Menu...\r\nOutput Mode Selectd\r\n4-20mA #1: Flow\r\n4-20mA #2: Temp\r\nChange? (Y/N)>", K_YESNO);
  T("Z duct question",       "R round duct or\r\nS rectangular>", K_MENU);
  T("V mode selection prompt", "4-20mA #1: Flow\r\n4-20mA #2: Flow\r\nEnter 2 to make\r\nthe selection#", K_VALUE);
  T("K RTD question",        "RTD_SLP_385 is\r\nON, turn OFF ?>", K_YESNO);
  T("empty",                 "\x1b[2J", K_EMPTY);
  T("reading is not a menu", "0.000 SCFM\n-12.5 SCFM", K_READING);
  T("F: 7 lines, the question is last", "639\r\nChanging KFactor\r\nresets Totalizer\r\nand Rollover\r\nKFactor1: \r\n 0.0000\r\nChange? (Y/N)>", K_YESNO);
  T("six-line reply (no spare slot)", "alpha one\r\nbravo two\r\ncharlie 3\r\ndelta 4\r\necho five\r\nfoxtrot six>", K_UNKNOWN);

  // endsWithPrompt: reply complete?
  const char *a = "Refr Offset:  \n -14.77272>"; printf("%s endsWithPrompt D-reply\n", endsWithPrompt(a, strlen(a)) ? "ok  " : "FAIL"); if (!endsWithPrompt(a, strlen(a))) fails++;
  const char *b = "0.000 SCFM\n86.3 Degrees F"; printf("%s T stream is not self-terminated\n", !endsWithPrompt(b, strlen(b)) ? "ok  " : "FAIL"); if (endsWithPrompt(b, strlen(b))) fails++;
  const char *c = "Enter Cmd:"; printf("%s CLI prompt ends a reply\n", endsWithPrompt(c, strlen(c)) ? "ok  " : "FAIL"); if (!endsWithPrompt(c, strlen(c))) fails++;
  printf("\n%d failure(s)\n", fails);
  return fails ? 1 : 0;
}
