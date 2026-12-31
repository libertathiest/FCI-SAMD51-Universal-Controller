// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#include "hart_cmd.h"
#include "hart_log.h"
#include <Arduino.h>
#include <string.h>
#include <stdio.h>

namespace hart {
namespace cmd {

namespace {

enum Phase : uint8_t { P_IDLE, P_COMMAND, P_CONNECT };

Phase phase = P_IDLE;
Status state = IDLE;
Conn conn = OFFLINE;
frame::Result lastError = frame::PENDING;

frame::Address address;               // what we address right now
frame::Identity ident;
frame::Reply lastReply;               // kept whole so callers can decode at leisure
frame::Reply lastCommErrorReply;
bool haveCommError = false;
frame::Reply lastUnexpectedReply;
bool haveUnexpectedReply = false;

uint8_t scanAddr = 0, scanTo = 0;
bool scanOn = false;

uint8_t curCmd = 0;
uint8_t curData[32];
uint8_t curLen = 0;
uint8_t tries = 0;

// Universal and common-practice READ commands. Anything absent is refused --
// see the note in hart_cmd.h.
constexpr uint8_t ALLOWED[] = {
  0,   // read unique identifier
  1,   // read primary variable
  2,   // read loop current and percent of range
  3,   // read dynamic variables and loop current
  11,  // read unique identifier associated with tag
  12,  // read message
  13,  // read tag, descriptor, date
  14,  // read primary variable sensor information
  15,  // read primary variable output information
  20,  // read long tag
  48,  // read additional device status
};

bool retryable(frame::Result r) {
  return r == frame::TIMEOUT || r == frame::BAD_CHECKSUM || r == frame::UART_ERROR ||
         r == frame::REMOTE_COMM_ERROR || r == frame::UNEXPECTED_REPLY;
}

bool fire() {
  return frame::request(address, curCmd, curLen ? curData : nullptr, curLen);
}

}  // namespace

// ---------------------------------------------------------------- data types

float beFloat(const uint8_t *p) {
  uint32_t u = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
               ((uint32_t)p[2] << 8) | (uint32_t)p[3];
  float f;
  memcpy(&f, &u, sizeof f);
  return f;
}

void unpackAscii(const uint8_t *src, uint8_t packedLen, char *out, uint8_t outSize) {
  if (!out || outSize == 0) return;
  uint8_t n = 0;
  for (uint8_t i = 0; i + 2 < packedLen; i += 3) {
    uint32_t block = ((uint32_t)src[i] << 16) | ((uint32_t)src[i + 1] << 8) | src[i + 2];
    for (int8_t s = 18; s >= 0; s -= 6) {
      if (n + 1 >= outSize) break;
      uint8_t c = (block >> s) & 0x3F;
      out[n++] = (char)(c < 0x20 ? c + 0x40 : c);   // 6-bit set folds back to ASCII
    }
  }
  // Fields are space padded; a field that was never written comes back as all zeros, which the 6-bit
  // set decodes as '@' (2026-11-09, first ST80 read: tag "@@@@@@@@").  Trim both, so a blank field is
  // empty and the screens show "--" / plain "HART" instead of a row of @.
  while (n && (out[n - 1] == ' ' || out[n - 1] == '@')) --n;
  out[n] = '\0';
}

void copyText(const uint8_t *src, uint8_t len, char *out, uint8_t outSize) {
  if (!out || outSize == 0) return;
  uint8_t n = 0;
  while (n < len && n + 1 < outSize) { out[n] = (char)src[n]; ++n; }
  while (n && (out[n - 1] == ' ' || out[n - 1] == '\0')) --n;
  out[n] = '\0';
}

// Engineering units.
//
// Only codes we can stand behind are listed.  The HART common table is large
// and the flow codes an FCI meter uses (SCFM, SCFH, NCMM, NCMH, SFPS, SMPS...)
// must come from the ST100's own DDL, which we are still waiting on -- the
// copies of that table we could find were too mangled to transcribe safely.
// Until then an unknown code is shown as its number, which is honest, rather
// than as a wrong unit, which is worse than no unit on a flow meter.
const char *unitName(uint8_t code) {
  switch (code) {
    case 32: return "degC";
    case 33: return "degF";
    case 34: return "degR";
    case 35: return "K";
    case 39: return "mA";
    case 57: return "%";
    default: return nullptr;
  }
}

void unitLabel(uint8_t code, char *out, uint8_t outSize) {
  if (!out || outSize == 0) return;
  const char *n = unitName(code);
  if (n) { snprintf(out, outSize, "%s", n); return; }
  snprintf(out, outSize, "unit %u", (unsigned)code);
}

// ---------------------------------------------------------------- lifecycle

void begin(uint8_t masterBit) {
  frame::begin(masterBit);
  phase = P_IDLE; state = IDLE; conn = OFFLINE;
  lastError = frame::PENDING;
  ident = frame::Identity{};
  address = frame::pollingAddress(0);
  tries = 0;
}

void end() {
  frame::end();
  phase = P_IDLE; state = IDLE; conn = OFFLINE;
}

void connect(uint8_t pollAddress) {
  if (!frame::running()) return;
  haveCommError = false;
  haveUnexpectedReply = false;
  scanOn = false; scanAddr = pollAddress & 0x3F; scanTo = scanAddr;
  frame::setPreamble(frame::PREAMBLE_MIN);     // a stranger gets the safe default
  address = frame::pollingAddress(pollAddress);
  ident = frame::Identity{};
  curCmd = 0; curLen = 0; tries = 1;
  if (!fire()) { conn = SEARCH_FAILED; state = FAILED; return; }
  conn = SEARCHING;
  phase = P_CONNECT;
  state = BUSY;
}

void connectScan(uint8_t first, uint8_t last) {
  if (!frame::running()) return;
  haveCommError = false;
  haveUnexpectedReply = false;
  if (last < first) last = first;
  scanOn = (last > first);
  scanAddr = first & 0x3F;
  scanTo = last & 0x3F;
  frame::setPreamble(frame::PREAMBLE_MIN);
  address = frame::pollingAddress(scanAddr);
  ident = frame::Identity{};
  curCmd = 0; curLen = 0; tries = 1;
  hart_log::note2("scan  from, to", scanAddr, scanTo);
  if (!fire()) { conn = SEARCH_FAILED; state = FAILED; return; }
  conn = SEARCHING;
  phase = P_CONNECT;
  state = BUSY;
}

uint8_t pollAddress() { return scanAddr; }
bool scanning() { return scanOn; }

void disconnect() {
  frame::cancel();
  conn = OFFLINE;
  phase = P_IDLE;
  state = IDLE;
  ident = frame::Identity{};
  address = frame::pollingAddress(0);
  frame::setPreamble(frame::PREAMBLE_MIN);
}

Conn connection() { return conn; }
const frame::Identity &identity() { return ident; }

bool start(uint8_t command, const uint8_t *data, uint8_t len) {
  if (!frame::running() || state == BUSY) return false;
  if (!isAllowedCommand(command)) return false;      // read only, by decision
  if (len > sizeof curData) return false;
  curCmd = command;
  haveCommError = false;
  haveUnexpectedReply = false;
  curLen = len;
  for (uint8_t i = 0; i < len; ++i) curData[i] = data[i];
  tries = 1;
  if (!fire()) return false;
  phase = P_COMMAND;
  state = BUSY;
  return true;
}

void service() {
  if (phase == P_IDLE || state != BUSY) return;

  frame::Result r = frame::poll(lastReply);
  if (r == frame::PENDING) return;

  if (r != frame::OK) {
    if (r == frame::REMOTE_COMM_ERROR) {
      lastCommErrorReply = lastReply;
      haveCommError = true;
    } else if (r == frame::UNEXPECTED_REPLY) {
      lastUnexpectedReply = lastReply;
      haveUnexpectedReply = true;
    }
    // While sweeping, a silent address is information, not a failure: move on
    // rather than spend three attempts on an address with nothing on it.
    if (phase == P_CONNECT && scanOn && scanAddr < scanTo) {
      ++scanAddr;
      haveCommError = false; // do not associate an error with another address
      haveUnexpectedReply = false;
      address = frame::pollingAddress(scanAddr);
      tries = 1;
      hart_log::note2("scan  trying address", scanAddr, scanTo);
      if (fire()) return;
    }
    if (retryable(r) && tries < MAX_ATTEMPTS) {
      ++tries;
      hart_log::note2("retry  attempt of", tries, MAX_ATTEMPTS);
      if (fire()) return;               // same command, same address
    }
    // If subsequent retries were silent, retain the meaningful error ACK.
    if (r == frame::TIMEOUT && haveCommError) {
      r = frame::REMOTE_COMM_ERROR;
      lastReply = lastCommErrorReply;
    } else if (r == frame::TIMEOUT && haveUnexpectedReply) {
      r = frame::UNEXPECTED_REPLY;
      lastReply = lastUnexpectedReply;
    }
    lastError = r;
    state = FAILED;
    if (phase == P_CONNECT) conn = SEARCH_FAILED;
    phase = P_IDLE;
    return;
  }

  if (phase == P_CONNECT) {
    if (!frame::parseIdentity(lastReply, ident)) {
      lastError = frame::BAD_FRAME;
      state = FAILED;
      conn = SEARCH_FAILED;
      phase = P_IDLE;
      return;
    }
    frame::setPreamble(ident.preambleCount > frame::PREAMBLE_SEND ? ident.preambleCount : frame::PREAMBLE_SEND);
    address = frame::uniqueAddress(ident);     // everything after this is unique-addressed
    conn = ONLINE;
    scanOn = false;
    hart_log::note2("ONLINE at polling address", scanAddr, ident.manufacturer);
  }

  lastError = frame::OK;
  state = DONE;
  phase = P_IDLE;
}

bool isAllowedCommand(uint8_t command) {
  for (uint8_t c : ALLOWED) if (c == command) return true;
  return false;
}

Status status() { return state; }
uint8_t attempt() { return tries; }
frame::Result error() { return lastError; }
const frame::Reply &reply() { return lastReply; }

// ---------------------------------------------------------------- decoders

bool readPrimary(PrimaryVar &out) {
  if (lastReply.cmd != 1 || lastReply.len < 5) return false;
  out.unit = lastReply.data[0];
  out.value = beFloat(&lastReply.data[1]);
  return true;
}

bool readLoop(LoopCurrent &out) {
  if (lastReply.cmd != 2 || lastReply.len < 8) return false;
  out.mA = beFloat(&lastReply.data[0]);
  out.percent = beFloat(&lastReply.data[4]);
  return true;
}

bool readDynamic(Dynamic &out) {
  if (lastReply.cmd != 3 || lastReply.len < 4) return false;
  out.mA = beFloat(&lastReply.data[0]);
  out.count = 0;
  // Each variable is a unit byte plus a float.  A device with fewer than four
  // simply sends a shorter reply.
  for (uint8_t i = 0; i < 4; ++i) {
    uint8_t off = 4 + i * 5;
    if (lastReply.len < off + 5) break;
    out.unit[i] = lastReply.data[off];
    out.value[i] = beFloat(&lastReply.data[off + 1]);
    out.count = (uint8_t)(i + 1);
  }
  return true;
}

bool readTagInfo(TagInfo &out) {
  if (lastReply.cmd != 13 || lastReply.len < 21) return false;
  unpackAscii(&lastReply.data[0], 6, out.tag, sizeof out.tag);
  unpackAscii(&lastReply.data[6], 12, out.descriptor, sizeof out.descriptor);
  out.day = lastReply.data[18];
  out.month = lastReply.data[19];
  out.year = (uint16_t)(1900 + lastReply.data[20]);
  return true;
}

bool readMessage(char *out, uint8_t outSize) {
  if (lastReply.cmd != 12 || lastReply.len < 24) return false;
  unpackAscii(&lastReply.data[0], 24, out, outSize);
  return true;
}

bool readLongTag(char *out, uint8_t outSize) {
  if (lastReply.cmd != 20 || lastReply.len < 32) return false;
  copyText(&lastReply.data[0], 32, out, outSize);
  return true;
}

}  // namespace cmd
}  // namespace hart
