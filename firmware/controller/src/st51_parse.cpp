// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#include "st51_parse.h"
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

namespace st51 {

size_t clean(const char *in, size_t n, char *out) {
  size_t o = 0;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)in[i];
    if (c == 0x1B) {                                          // ESC + one code byte (the meter's LCD codes: ESC T, ESC L)
      if (i + 1 < n && in[i + 1] == '[') {                    // or an ANSI sequence: ESC [ params final-letter
        i += 2;
        while (i < n && !((unsigned char)in[i] >= 0x40 && (unsigned char)in[i] <= 0x7E)) i++;
      } else i++;
      continue;
    }
    if (c == '\r' || c == '\n' || c == '\t') { out[o++] = (char)c; continue; }
    if (c < 0x20 || c > 0x7E) continue;                       // NUL padding, bell, binary
    out[o++] = (char)c;
  }
  return o;
}

static void cpy(char *dst, size_t cap, const char *src) { size_t n = strlen(src); if (n >= cap) n = cap - 1; memcpy(dst, src, n); dst[n] = 0; }

static bool ieq(const char *a, const char *b, size_t n) {     // case-insensitive compare of n chars
  for (size_t i = 0; i < n; i++) if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
  return true;
}
static const char *ifind(const char *h, const char *needle) {
  size_t nl = strlen(needle), hl = strlen(h);
  for (size_t i = 0; i + nl <= hl; i++) if (ieq(h + i, needle, nl)) return h + i;
  return nullptr;
}
static void rtrim(char *s) { size_t l = strlen(s); while (l && (s[l - 1] == ' ' || s[l - 1] == '\t')) s[--l] = 0; }
static char *ltrim(char *s) { while (*s == ' ' || *s == '\t') s++; return s; }

// strip a trailing ">" prompt (and spaces before it)
static void stripPrompt(char *s) {
  rtrim(s);
  size_t l = strlen(s);
  if (l && s[l - 1] == '>') { s[--l] = 0; rtrim(s); }
}
static bool hasPromptTail(const char *s) {
  size_t l = strlen(s);
  while (l && (s[l - 1] == ' ' || s[l - 1] == '\t')) l--;
  return l && s[l - 1] == '>';
}

static bool isNumberStart(const char *s) {                    // ^[A-Za-z]?-?\d+(\.\d+)?\s+\S
  if (isalpha((unsigned char)*s)) s++;                        // a stray leading letter from an ESC code
  if (*s == '-') s++;
  if (!isdigit((unsigned char)*s)) return false;
  while (isdigit((unsigned char)*s)) s++;
  if (*s == '.') { s++; while (isdigit((unsigned char)*s)) s++; }
  if (*s != ' ' && *s != '\t') return false;
  while (*s == ' ' || *s == '\t') s++;
  return *s != 0;
}

// "1=RS-232   2=Modbus" or "1) Linear  2) Square": a digit(s), '=' or ')', a label up to the next such token.
static void parseOptions(const char *line, Info &info) {
  const char *p = line;
  while (*p && info.nOptions < MAX_OPTIONS) {
    bool boundary = (p == line) || p[-1] == ' ' || p[-1] == '\t' || p[-1] == ',';
    if (boundary && isdigit((unsigned char)*p)) {
      const char *q = p; uint8_t d = 0;
      while (isdigit((unsigned char)*q) && d < 2) { q++; d++; }
      while (*q == ' ') q++;
      if ((*q == '=' || *q == ')') && d <= 2) {
        const char *ks = p; uint8_t kl = 0;
        Option &o = info.options[info.nOptions];
        while (isdigit((unsigned char)*ks) && kl < 2) o.key[kl++] = *ks++;
        o.key[kl] = 0;
        q++; while (*q == ' ') q++;
        const char *ls = q;                                   // label runs to two spaces + next token, or end
        const char *e = ls;
        while (*e) {
          if ((e[0] == ' ' && e[1] == ' ') || e[0] == ',') {      // next option after two spaces or a comma ("0=SFPS, 1=SCFM")
            const char *t = e; while (*t == ' ' || *t == ',') t++;
            const char *u = t; while (isdigit((unsigned char)*u)) u++;
            if (u > t && u - t <= 2 && (*u == '=' || *u == ')')) break;
          }
          e++;
        }
        size_t ll = e - ls; if (ll >= OPT_LABEL) ll = OPT_LABEL - 1;
        memcpy(o.label, ls, ll); o.label[ll] = 0;
        stripPrompt(o.label); rtrim(o.label);
        { size_t ll2 = strlen(o.label); if (ll2 && o.label[ll2 - 1] == '#') { o.label[--ll2] = 0; rtrim(o.label); } }   // the meter's '#' entry prompt
        if (o.label[0]) info.nOptions++;
        p = e; continue;
      }
    }
    p++;
  }
}

// "E for English" / "M for Metric >": one letter, " for ", a label (the Z units prompt). The letter is the key to send.
static void parseLetterOption(const char *line, Info &info) {
  if (info.nOptions >= MAX_OPTIONS || !isalpha((unsigned char)line[0]) || strncmp(line + 1, " for ", 5)) return;
  Option &o = info.options[info.nOptions];
  o.key[0] = (char)toupper((unsigned char)line[0]); o.key[1] = 0;
  cpy(o.label, sizeof o.label, line + 6);
  stripPrompt(o.label); rtrim(o.label);
  if (o.label[0]) info.nOptions++;
}

// "R round duct or" / "S rectangular>" (the ST75 Z duct question, shown for volume units): two letter-led choices joined by " or ".
static void parseOrOptions(const char *joined, Info &info) {
  char buf[160]; cpy(buf, sizeof buf, joined); stripPrompt(buf);
  char *p = strstr(buf, " or ");
  if (!p) return;
  *p = 0; const char *a = buf, *b = p + 4;
  if (!(isupper((unsigned char)a[0]) && a[1] == ' ' && a[2]) || !(isupper((unsigned char)b[0]) && b[1] == ' ' && b[2])) return;
  Option &o0 = info.options[0], &o1 = info.options[1];
  o0.key[0] = a[0]; o0.key[1] = 0; cpy(o0.label, sizeof o0.label, a + 2); rtrim(o0.label);
  o1.key[0] = b[0]; o1.key[1] = 0; cpy(o1.label, sizeof o1.label, b + 2); rtrim(o1.label);
  info.nOptions = 2;
}

bool endsWithPrompt(const char *text, size_t n) {
  size_t i = n;
  while (i && (text[i - 1] == ' ' || text[i - 1] == '\r' || text[i - 1] == '\n' || text[i - 1] == '\t' || text[i - 1] == 0)) i--;
  if (i && text[i - 1] == '>') return true;
  if (i >= 10 && ieq(text + i - 10, "Enter Cmd:", 10)) return true;
  return false;
}

bool meterStuck(const char *text, size_t n) {              // looked at raw: clean() would eat the byte after the ESC
  for (size_t i = 0; i + 3 <= n; i++) if (text[i] == '@' && text[i + 1] == '@' && text[i + 2] == '@') return true;
  return false;
}

const char *kindName(Kind k) {
  switch (k) {
    case K_EMPTY: return "empty";       case K_PROMPT: return "prompt";   case K_PASSCODE: return "passcode";
    case K_YESNO: return "yes/no";      case K_MENU: return "menu";       case K_CONTINUE: return "continue";
    case K_VALUE: return "value";       case K_READING: return "reading"; case K_PAIR: return "pair";
    default: return "unknown";
  }
}

void classify(const char *text, size_t n, Info &info, const char *echo) {
  info = Info();
  info.kind = K_EMPTY;
  char buf[200];
  if (n > sizeof buf - 1) { text += n - (sizeof buf - 1); n = sizeof buf - 1; }   // keep the end of long text
  size_t m = clean(text, n, buf);
  buf[m] = 0;

  // split into trimmed, non-empty lines. A reply longer than MAX_LINES keeps its LAST lines: the question is at the end
  // (the F menu: the echo, a warning, then "KFactor1: / 0.0000 / Change? (Y/N)>" is seven lines).
  size_t total = 0, skip = 0;
  for (int pass = 0; pass < 2; pass++) {
    char *p = buf; size_t seen = 0;
    while (*p) {
      char *e = p; while (*e && *e != '\r' && *e != '\n') e++;
      char line[LINE_LEN]; size_t ll = (size_t)(e - p); if (ll >= sizeof line) ll = sizeof line - 1;
      memcpy(line, p, ll); line[ll] = 0;                               // a copy: the buffer keeps its text for the next pass
      char *t = ltrim(line); rtrim(t);
      if (*t) {
        if (pass == 0) total++;
        else if (seen++ >= skip && info.nLines < MAX_LINES) { cpy(info.lines[info.nLines], LINE_LEN, t); info.nLines++; }
      }
      if (!*e) break;
      p = e + 1;
    }
    if (pass == 0) skip = total > MAX_LINES ? total - MAX_LINES : 0;
  }
  if (!info.nLines) return;

  // The meter echoes what was typed: drop a first line equal to what we sent, then short leading echo lines.
  bool echoDropped = false;
  if (echo && *echo && info.nLines > 1) {
    char e[LINE_LEN]; cpy(e, sizeof e, echo); rtrim(e);
    if (strlen(e) == strlen(info.lines[0]) && ieq(e, info.lines[0], strlen(e))) {
      memmove(info.lines[0], info.lines[1], (size_t)(info.nLines - 1) * LINE_LEN);
      info.nLines--; echoDropped = true;
    }
  }
  // The meter echoes what was typed ("3", "D"): drop short leading echo lines when real text follows.
  // Not after an exact echo drop: then the next line is the answer itself (the meter's REU reply is "11").
  while (!echoDropped && info.nLines > 1 && strlen(info.lines[0]) <= 3 && !strpbrk(info.lines[0], "=):>")) {
    memmove(info.lines[0], info.lines[1], (size_t)(info.nLines - 1) * LINE_LEN);
    info.nLines--;
  }
  if (info.nLines < MAX_LINES) memset(info.lines[info.nLines], 0, LINE_LEN);   // a full six-line reply has no spare slot

  char joined[LINE_LEN * MAX_LINES + MAX_LINES]; joined[0] = 0;       // all lines, not cut to the prompt size: "Y/N" may sit on the last line of a long menu
  for (uint8_t i = 0; i < info.nLines; i++) {
    if (i) strncat(joined, " ", sizeof joined - strlen(joined) - 1);
    strncat(joined, info.lines[i], sizeof joined - strlen(joined) - 1);
  }
  char *last = info.lines[info.nLines - 1];
  char bare[LINE_LEN]; cpy(bare, sizeof bare, last); stripPrompt(bare);
  char question[sizeof info.prompt]; cpy(question, sizeof question, joined); stripPrompt(question);

  // passcode gates first: most specific
  if (ifind(joined, "password") || ifind(joined, "pass word") || ifind(joined, "passcode") || ifind(joined, "pass code") ||
      ifind(joined, "enter code") || ifind(joined, "security code")) {
    info.kind = K_PASSCODE; cpy(info.prompt, sizeof info.prompt, question); return;
  }
  if (ifind(joined, "Y/N") || ifind(joined, "Y / N")) { info.kind = K_YESNO; cpy(info.prompt, sizeof info.prompt, question); return; }
  if ((ifind(joined, "Change to ") || ifind(joined, ", turn ")) && hasPromptTail(last)) {   // also K: "RTD_SLP_385 is ON, turn OFF ?>" (ENTER = No, seen on the ST75)   // ST75 Z: "Percent of Range is: OFF  Change to ON?>": ENTER alone leaves it as it is
    info.kind = K_YESNO; info.enterIsNo = true; cpy(info.prompt, sizeof info.prompt, question); return;
  }

  for (uint8_t i = 0; i < info.nLines; i++) parseOptions(info.lines[i], info);
  bool letters = false;
  if (!info.nOptions) { for (uint8_t i = 0; i < info.nLines; i++) parseLetterOption(info.lines[i], info); letters = info.nOptions > 0; }
  if (!info.nOptions && hasPromptTail(last)) { parseOrOptions(joined, info); letters = info.nOptions > 0; }
  if (info.nOptions >= 2) {
    info.kind = K_MENU;
    Info probe; probe.nOptions = 0; parseOptions(info.lines[0], probe);     // heading = first line if it holds no options
    if (!probe.nOptions && !letters) { cpy(info.prompt, sizeof info.prompt, info.lines[0]); stripPrompt(info.prompt); }
    return;
  }
  info.nOptions = 0;

  if (ifind(joined, "ENTER to continue") || ifind(joined, "press ENTER")) { info.kind = K_CONTINUE; cpy(info.prompt, sizeof info.prompt, question); return; }
  if (ieq(info.lines[0], "enter", 5) || (ifind(joined, "enter ") && ifind(joined, " value"))) {
    info.kind = K_VALUE; cpy(info.prompt, sizeof info.prompt, question); return;
  }
  {                                                          // the meter's entry prompt ends in '#': it wants a typed value (a number)
    size_t ll = strlen(last);
    while (ll && (last[ll - 1] == ' ' || last[ll - 1] == '\t')) ll--;
    if (ll && last[ll - 1] == '#') {
      char head[sizeof info.prompt]; head[0] = 0;               // everything before the '#': "Enter 2 to make the selection"
      for (uint8_t i = 0; i < info.nLines; i++) {
        char ln[LINE_LEN]; cpy(ln, sizeof ln, info.lines[i]);
        if (i == info.nLines - 1) { size_t k = strlen(ln); while (k && (ln[k - 1] == ' ' || ln[k - 1] == '#')) ln[--k] = 0; }
        if (!ln[0]) continue;
        if (head[0]) strncat(head, " ", sizeof head - strlen(head) - 1);
        strncat(head, ln, sizeof head - strlen(head) - 1);
      }
      cpy(info.prompt, sizeof info.prompt, head[0] ? head : "Enter a value");
      info.kind = K_VALUE; return;
    }
  }
  if (!bare[0] || (ieq(bare, "menu", 4) && (bare[4] == 0 || bare[4] == ':'))) { info.kind = K_PROMPT; return; }

  // live readings: every line is "<number> <unit>" and nothing ends in a prompt
  if (!hasPromptTail(last)) {
    bool all = true;
    for (uint8_t i = 0; i < info.nLines; i++) if (!isNumberStart(info.lines[i])) { all = false; break; }
    if (all) {
      info.kind = K_READING;
      for (uint8_t i = 0; i < info.nLines; i++) {
        const char *s = info.lines[i];
        if (isalpha((unsigned char)*s)) s++;
        char *end; float v = strtof(s, &end);
        while (*end == ' ' || *end == '\t') end++;
        Reading &r = info.readings[info.nReadings++];
        r.value = v; cpy(r.unit, sizeof r.unit, end);
      }
      return;
    }
  }
  // label + value, the D-menu shape. A typed letter is often echoed ahead of it ("D"): ignore such short lines.
  {
    uint8_t first = 0;
    while (info.nLines - first > 2 && strlen(info.lines[first]) <= 2) first++;
    if (info.nLines - first == 2) {
      const char *l0s = info.lines[first], *l1s = info.lines[first + 1];
      size_t l0 = strlen(l0s);
      if ((l0 && l0s[l0 - 1] == ':') || hasPromptTail(l1s)) {
        info.kind = K_PAIR;
        cpy(info.name, sizeof info.name, l0s);
        size_t nl = strlen(info.name); if (nl && info.name[nl - 1] == ':') info.name[nl - 1] = 0; rtrim(info.name);
        cpy(info.value, sizeof info.value, l1s); stripPrompt(info.value);
        return;
      }
    }
  }
  info.kind = K_UNKNOWN; cpy(info.prompt, sizeof info.prompt, question);
}

}  // namespace st51
