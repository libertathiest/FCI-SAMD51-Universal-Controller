// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#pragma once
#include <Arduino.h>

// FS10 06EN003394, Tables 8/9. BANK_ID is a user-editable string, NOT an
// active-bank-number register. Verify the publicly documented banked settings;
// this is not a verification of private factory calibration coefficients.
namespace fs10banks {
static const int ITEMS[] = {81,107,108,112,113,114,115,116,117,118,119,120,121,122,123,124,125,126,127};
constexpr unsigned COUNT = sizeof ITEMS / sizeof ITEMS[0];
struct Value { char text[24]; };

class Session {
 public:
  enum State { IDLE, CURRENT_ID, TARGET_ID, READY, BACKUP, SOURCE, PASSWORD,
               APPLY, VERIFY, EXIT_SAVE, VERIFY_SAVED, RESTORE, VERIFY_RESTORE,
               EXIT_RESTORE, EXIT_FAILED_SAVE, RESULT };
  State state = IDLE;
  int target = 1;
  bool saving = false, success = false, changed = false;
  bool currentKnown = false, targetKnown = false;
  char currentId[24] = {}, targetId[24] = {};
  const char *message = "";
  unsigned index = 0;

  void browse(int bank) {
    target = constrain(bank, 0, 9);
    currentKnown = targetKnown = false;
    currentId[0] = targetId[0] = 0;
    changed = true; message = "Reading bank IDs ...";
    next(CURRENT_ID);
  }
  bool busy() const { return state >= BACKUP && state < RESULT; }
  void start(bool save) {
    if (state != READY || !currentKnown || !targetKnown) return;
    saving = save; success = false; mutated = false;
    message = save ? "Reading active settings ..." : "Reading saved settings ...";
    next(save ? SOURCE : BACKUP);
  }
  void interrupted() {
    finish(false, mutated ? "Interrupted: check FS10 settings" : "Disconnected: no change sent");
  }

  // Called only for a complete non-echo reply. Match the exact requested bank
  // AND item, so a stored-bank reply cannot masquerade as active readback.
  void line(const char *s) {
    if (!waiting || *s == '*') return;
    while (*s == ' ') ++s;
    if (!isdigit((unsigned char)*s)) return;
    char *end;
    int item = strtol(s, &end, 10), bank = -1;
    if (*end == ':') {
      bank = item; s = end + 1;
      if (!isdigit((unsigned char)*s)) return;
      item = strtol(s, &end, 10);
    }
    if (bank != wantedBank || item != wantedItem || (*end != '=' && *end != '>')) return;
    const char *v = end + 1;
    while (*v == ' ') ++v;
    size_t len = strlen(v);
    while (len && v[len-1] == ' ') --len;
    if (len >= sizeof reply.text) return;
    memcpy(reply.text, v, len); reply.text[len] = 0;
    if (item != 81) {
      float f = strtof(reply.text, &end);
      if (end == reply.text || !isfinite(f)) return;
      while (*end == ' ') ++end;
      if (*end && strcmp(end, "]") != 0) return;
    }
    got = true;
  }

  void tick(bool quiet, void (*send)(const char *)) {
    if (state == IDLE || state == READY || state == RESULT) return;
    uint32_t now = millis();
    if (now - phaseStart > 60000) { fail(); return; }
    if (waiting) {
      if (got) { waiting = false; accept(); return; }
      if (now - sent < 1500) return;
      waiting = false;
      if (++tries >= 3) { fail(); return; }
    }
    if (!quiet || now - sent < 300) return;
    char cmd[32];
    switch (state) {
      case PASSWORD: send("*PASSWD 19113"); sent = now; next(APPLY); return;
      case APPLY:
        snprintf(cmd, sizeof cmd, saving ? "*SAVE %d" : "*RCL %d", target);
        send(cmd); sent = now; mutated = true; next(VERIFY); return;
      case EXIT_SAVE: send("*EXIT"); sent = now; next(VERIFY_SAVED); return;
      case RESTORE: send("*RCL 0"); sent = now; next(VERIFY_RESTORE); return;
      case EXIT_RESTORE:
        send("*EXIT"); sent = now;
        finish(false, "Recall failed; bank 0 restored"); return;
      case EXIT_FAILED_SAVE:
        send("*EXIT"); sent = now;
        finish(false, "Save unconfirmed; check target bank"); return;
      default: break;
    }
    wantedItem = (state == CURRENT_ID || state == TARGET_ID) ? 81 : ITEMS[index];
    wantedBank = state == TARGET_ID ? target : state == BACKUP ? 0 :
                 state == SOURCE ? (saving ? -1 : target) :
                 state == VERIFY ? (saving ? target : -1) :
                 state == VERIFY_SAVED ? 0 : -1;
    if (wantedBank < 0) snprintf(cmd, sizeof cmd, "*%03d", wantedItem);
    else snprintf(cmd, sizeof cmd, "*%d:%03d", wantedBank, wantedItem);
    got = false; waiting = true; sent = now; send(cmd);
  }

 private:
  Value source[COUNT] = {}, backup[COUNT] = {}, reply = {};
  bool waiting = false, got = false, mutated = false;
  unsigned tries = 0;
  int wantedBank = -1, wantedItem = 0;
  uint32_t sent = 0, phaseStart = 0;
  void next(State s) {
    state = s; index = tries = 0; waiting = got = false;
    phaseStart = millis(); changed = true;
  }
  void finish(bool ok, const char *msg) {
    success = ok; message = msg; next(RESULT);
  }
  bool equal(const Value &a, const Value &b) {
    if (ITEMS[index] == 81) return strcmp(a.text, b.text) == 0;
    float x = strtof(a.text, nullptr), y = strtof(b.text, nullptr);
    return fabsf(x-y) <= fmaxf(1e-6f, fabsf(y)*1e-5f);
  }
  void fail() {
    if (state == CURRENT_ID) { next(TARGET_ID); return; }
    if (state == TARGET_ID) { message = "Bank ID unavailable; retry"; next(READY); return; }
    if (!mutated) { finish(false, "Read failed: no change sent"); return; }
    if (state == VERIFY && !saving) { message = "Restoring saved settings ..."; next(RESTORE); return; }
    if (state == VERIFY && saving) { next(EXIT_FAILED_SAVE); return; }
    finish(false, "Not confirmed: check FS10 settings");
  }
  void accept() {
    tries = 0;
    if (state == CURRENT_ID) {
      strcpy(currentId, reply.text); currentKnown = true; next(TARGET_ID); return;
    }
    if (state == TARGET_ID) {
      strcpy(targetId, reply.text); targetKnown = true;
      message = currentKnown ? "" : "Active bank ID unavailable"; next(READY); return;
    }
    if (state == BACKUP) backup[index] = reply;
    else if (state == SOURCE) source[index] = reply;
    else if (!equal(reply, state == VERIFY_RESTORE ? backup[index] : source[index])) { fail(); return; }
    ++index; changed = true;
    if (index < COUNT) return;
    if (state == BACKUP) next(SOURCE);
    else if (state == SOURCE) { message = saving ? "Saving selected bank ..." : "Recalling selected bank ..."; next(PASSWORD); }
    else if (state == VERIFY) next(EXIT_SAVE);
    else if (state == VERIFY_RESTORE) next(EXIT_RESTORE);
    else if (state == VERIFY_SAVED) finish(true, saving ? "Bank saved; settings checked" : "Bank recalled; settings checked");
  }
};
} // namespace fs10banks
