// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// HART universal commands, with retries, device discovery and the data type
// decoders the replies need.  Sits on hart_frame.cpp.
//
// One command runs at a time.  start() queues it, service() is called every
// loop, status() goes DONE or FAILED.  A transaction that times out, checksums
// badly or hits a UART error is retried up to MAX_ATTEMPTS before failing --
// that is the usual master behaviour and it belongs here, not in the frame
// layer.
//
// connect() does the opening handshake every HART master performs: command 0 to
// a polling address, then switch to the device's unique long-frame address and
// adopt the preamble count it asked for.  Everything after that is addressed
// uniquely, so a second device on the loop cannot answer by mistake.
#pragma once
#include <stdint.h>
#include "hart_frame.h"

namespace hart {
namespace cmd {

constexpr uint8_t MAX_ATTEMPTS = 3;

// READ ONLY, BY DECISION (2026-11-05, confirmed with the user: "reads
// everything, writes nothing").
//
// HART can perfectly well write to a device -- command 44 sets the primary
// variable's units, and there are commands to re-range, trim the D/A and reset
// the totalizer. A TREX does all of it. We deliberately do not, because a unit
// change is not cosmetic: the meter rescales what it reports, the 4-20 mA
// mapping means something different to everything downstream, and the change is
// persistent on a commissioned instrument.
//
// So start() accepts only the commands below and refuses the rest. That makes
// the stance structural rather than a thing we merely never got round to. The
// Modbus tester takes the same line: FC03 only, no write function codes.
//
// If FCI ever wants this to commission rather than check, lift it here, on
// purpose, with the write commands added to a separate explicitly-named call.
bool isAllowedCommand(uint8_t command);

// ---------------------------------------------------------------- data types
// HART floats are IEEE 754 single precision, most significant byte first.
float beFloat(const uint8_t *p);
// Packed ASCII: four 6-bit characters in every three bytes.  Trailing spaces
// are trimmed.  outSize includes the terminator.
void unpackAscii(const uint8_t *src, uint8_t packedLen, char *out, uint8_t outSize);
// Latin-1 text field, space padded (command 20 long tag).
void copyText(const uint8_t *src, uint8_t len, char *out, uint8_t outSize);

// Engineering unit code -> name.  Returns nullptr when the code is not one we
// can name; the caller should then show the raw number rather than invent a
// unit.  See the note in hart_cmd.cpp -- the authoritative list for FCI meters
// is the device's own DDL, which we do not have yet.
const char *unitName(uint8_t code);
// Name if known, otherwise "unit 123".  Always writes something.
void unitLabel(uint8_t code, char *out, uint8_t outSize);

// ---------------------------------------------------------------- results
struct PrimaryVar { uint8_t unit; float value; };
struct LoopCurrent { float mA; float percent; };
struct Dynamic {
  float mA;
  uint8_t count;              // how many of the four variables the device sent
  uint8_t unit[4];
  float value[4];
};
struct TagInfo {
  char tag[9];
  char descriptor[17];
  uint8_t day, month;
  uint16_t year;
};

// ---------------------------------------------------------------- lifecycle
void begin(uint8_t masterBit = frame::MASTER_SECONDARY);
void end();
void service();                       // pump every loop

enum Status : uint8_t { IDLE, BUSY, DONE, FAILED };
enum Conn : uint8_t { OFFLINE, SEARCHING, ONLINE, SEARCH_FAILED };

// Find the device at one polling address and switch to its unique address.
void connect(uint8_t pollAddress = 0);

// Sweep polling addresses until one answers, then switch to its unique address.
// A HART device that is not at address 0 simply ignores us, with no reply and no
// error, so a tool that only ever asks address 0 cannot tell "nothing there"
// from "not at 0". One attempt per address rather than the usual three: a device
// that is present almost always answers first time, and the app re-sweeps
// anyway, so a whole 0-15 pass takes about six seconds instead of twenty.
//
// Safe here because the evaluator owns an isolated bench loop with one meter on
// it. Do NOT carry this over to a tool that might be plugged into a live plant
// segment without deciding that separately.
void connectScan(uint8_t first = 0, uint8_t last = 15);

uint8_t pollAddress();                // the address in use, or the one being tried
bool scanning();
void disconnect();
Conn connection();
const frame::Identity &identity();

// Run one command against whatever address we are using now.
bool start(uint8_t command, const uint8_t *data = nullptr, uint8_t len = 0);
Status status();
uint8_t attempt();                    // 1..MAX_ATTEMPTS, for a "retrying" hint
frame::Result error();                // why it FAILED
const frame::Reply &reply();

// ---------------------------------------------------------------- decoders
// Call these once status() is DONE and the reply is for the matching command.
bool readPrimary(PrimaryVar &out);    // command 1
bool readLoop(LoopCurrent &out);      // command 2
bool readDynamic(Dynamic &out);       // command 3
bool readTagInfo(TagInfo &out);       // command 13
bool readMessage(char *out, uint8_t outSize);   // command 12
bool readLongTag(char *out, uint8_t outSize);   // command 20

}  // namespace cmd
}  // namespace hart
