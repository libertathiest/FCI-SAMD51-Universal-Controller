// Bench only (Grand Central, FCI_FS10_SIM): a simulated FS10 on Serial2 so the FS10 screens and the
// programmer's write sequence can be tested without a flow switch.
//   Wire D1 (Serial1 TX) -> D19 (Serial2 RX)  and  D18 (Serial2 TX) -> D0 (Serial1 RX),  GND common.
// It speaks the protocol the firmware uses (see app_fs10.cpp): "*NNN" read, "*meas", "*PASSWD 19113",
// "*NNN=value" (only after the password), "*EXIT" (saves), "*RCL 0" (restores the saved set).
// USB serial (115200) shows a log, and accepts test keys:
//   r = refuse the next writes (tests the failure + restore path)   f = stop answering   g = answer again
//   a / b = knob clockwise / counter-clockwise   p = knob push   x = panel button   l = knob hold
//   A / B = fast spin +8 / -8   C / D = +4 / -4   E = +2
#include <Arduino.h>
#include "board.h"          // (pulls in the bench pin map, which defines FCI_FS10_SIM)
#include "st51_meter_model.h"
#ifdef FCI_FS10_SIM

namespace fs10sim {

uint8_t target = 0;                                  // 0 = simulated FS10, 1 = simulated ST51 meter (set by the active app)
static st51sim::Meter st51meter;

struct Item { int id; float v; };
static Item active[] = { {107, 0.0f}, {108, 100.0f}, {112, 50.0f}, {113, 2.0f}, {114, 1}, {115, 1}, {116, 0},
                         {117, 0}, {119, 2}, {49, 1}, {32, 12345}, {227, 1.5f}, {238, 74.5f} };
static float bank0[sizeof active / sizeof active[0]];
constexpr int N = sizeof active / sizeof active[0];
static bool level2 = false, refuse = false, silent = false;
static char buf[48]; static uint8_t n = 0;

static int find(int id) { for (int i = 0; i < N; i++) if (active[i].id == id) return i; return -1; }

static void reply(const char *s) {
  if (silent) return;
  Serial2.print(s); Serial2.write('\r'); Serial2.write('\n');
}

static void handle(char *c) {
  for (char *p = c; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32;
  if (c[0] != '*') return;
  char out[40];
  if (!strncmp(c + 1, "MEAS", 4)) {
    snprintf(out, sizeof out, "227>%.6E", 1.5f); reply(out);
    float t = millis() / 1000.0f;
    snprintf(out, sizeof out, "232>%.6E", active[find(107)].v + (active[find(108)].v - active[find(107)].v) * (0.4f + 0.3f * sinf(t / 5)));
    reply(out);
    snprintf(out, sizeof out, "238>%.6E", 21.5f); reply(out);
  } else if (!strncmp(c + 1, "PASSWD", 6)) {
    level2 = strstr(c, "19113") != nullptr; Serial.println(level2 ? "SIM level 2" : "SIM wrong password");
  } else if (!strncmp(c + 1, "EXIT", 4)) {
    if (level2) { for (int i = 0; i < N; i++) bank0[i] = active[i].v; Serial.println("SIM EXIT: saved to bank 0"); }
    level2 = false;
  } else if (!strncmp(c + 1, "RCL", 3)) {
    for (int i = 0; i < N; i++) active[i].v = bank0[i];
    Serial.println("SIM RCL 0: restored from bank 0");
  } else if (isdigit((unsigned char)c[1])) {
    int id = atoi(c + 1); int i = find(id);
    char *eq = strchr(c, '=');
    if (eq) {                                          // write
      if (!level2) { Serial.println("SIM write refused: not at level 2"); return; }
      if (refuse) { Serial.println("SIM write refused (test mode)"); return; }
      if (i >= 0) { active[i].v = strtof(eq + 1, nullptr); Serial.print("SIM set #"); Serial.print(id); Serial.print(" = "); Serial.println(active[i].v, 4); }
    } else if (i >= 0) { snprintf(out, sizeof out, "%03d>%.6E", id, active[i].v); reply(out); }
  }
}

void begin() {
  Serial2.begin(9600, SERIAL_8N1);
  for (int i = 0; i < N; i++) bank0[i] = active[i].v;
  pinMode(PIN_RELAY_NO, OUTPUT); digitalWrite(PIN_RELAY_NO, LOW);     // fake contacts: NC high + NO low = HI
  Serial.println("SIM: FS10 simulator on Serial2 (D18 TX, D19 RX). Keys: r f g a b p x l");
}

void service() {
  if (target == 1) {                                   // simulated ST51 meter on Serial2
    while (Serial2.available()) st51meter.feed((char)Serial2.read(), millis());
    char b[48]; size_t n = st51meter.take(b, sizeof b, millis());
    if (n) Serial2.write((const uint8_t *)b, n);
  }
  while (target == 0 && Serial2.available()) {
    char ch = Serial2.read();
    if (ch == '\r' || ch == '\n') { if (n) { buf[n] = 0; handle(buf); n = 0; } }
    else if (n < sizeof buf - 1) buf[n++] = ch;
  }
  while (Serial.available()) {
    char k = Serial.read();
    switch (k) {
      case 'r': refuse = !refuse; Serial.print("SIM refuse writes: "); Serial.println(refuse); break;
      case 'f': silent = true; Serial.println("SIM silent"); break;
      case 'g': silent = false; Serial.println("SIM answering"); break;
      case 'a': board::inject(board::EV_TURN, 1); break;
      case 'b': board::inject(board::EV_TURN, -1); break;
      case 'p': board::inject(board::EV_PRESS, 0); break;
      case 'x': board::inject(board::EV_PANEL, 0); break;
      case 'A': board::inject(board::EV_TURN, 8); break;
      case 'B': board::inject(board::EV_TURN, -8); break;
      case 'C': board::inject(board::EV_TURN, 4); break;
      case 'D': board::inject(board::EV_TURN, -4); break;
      case 'E': board::inject(board::EV_TURN, 2); break;
      case 'l': board::inject(board::EV_LONG, 0); break;
      case 'h': st51meter.reset(false); Serial.println("SIM ST51 meter: HART/Modbus mode (silent until ESC, ENTER, 1)"); break;
      case 'z': Serial.print("SIM ST51 meter: state "); Serial.print((int)st51meter.state()); Serial.print(" units "); Serial.print(st51meter.unitName()); Serial.print(" line "); Serial.print(st51meter.lineSize(), 3); Serial.print(" range "); Serial.print(st51meter.cmin(), 3); Serial.print(" .. "); Serial.print(st51meter.cmax(), 3); Serial.print(" zWrites "); Serial.println(st51meter.zWrites()); break;
      case 'e': st51meter.reset(true); Serial.println("SIM ST51 meter: reset to the letter menu"); break;
      case 's': for (int i = 0; i < N; i++) { Serial.print("SIM #"); Serial.print(active[i].id); Serial.print("="); Serial.print(active[i].v, 3); Serial.print(" (bank0 "); Serial.print(bank0[i], 3); Serial.println(")"); } break;
    }
  }
}

}  // namespace fs10sim
#endif
