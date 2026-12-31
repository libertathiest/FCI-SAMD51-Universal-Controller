// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Device profiles, matched from what the meter reports — never chosen by hand.
//
// HART hands us the answer for free: command 0 returns manufacturer, device
// type and device revision, which identify a model exactly. So the box detects
// what it is talking to; there is no model picker and there should not be one.
// (Modbus is the opposite case and needs the user to say, because nothing on
// that wire identifies the device. That is why the Modbus tester has a
// connection setup page and no model list.)
//
// An UNMATCHED device still works. Everything the universal commands give —
// tag, PV, loop current, status, diagnostics — is most of a bench check, so an
// unknown meter degrades to "universal commands only" rather than being
// refused. That also means the box is useful against another vendor's
// transmitter.
//
// THE TABLE IS EMPTY until the ST100 DDL arrives. FCI's manufacturer code, the
// ST100's device type and its unit codes all live in A67F0101.ddl, and none of
// them are worth guessing — see hart_cmd.cpp on why a wrong unit is worse than
// no unit. Adding a model is then a data edit, not new engineering.
#pragma once
#include <stdint.h>
#include "hart_frame.h"

namespace hart {
namespace profile {

struct UnitName { uint8_t code; const char *name; };

struct Profile {
  uint8_t manufacturer;                 // command 0 byte 1
  uint8_t deviceType;                   // command 0 byte 2
  uint8_t minRev, maxRev;               // device revision range, inclusive; 0..255 = any
  const char *model;
  const char *maker;
  const UnitName *units;                // device-specific unit names, may be nullptr
  uint8_t unitCount;
};

// The profile for this identity, or nullptr when nothing matches.
const Profile *match(const frame::Identity &id);

// Unit name from the profile first, then the codes hart_cmd can name on its
// own. nullptr when neither knows it — the caller must then show the number.
const char *unitName(const Profile *p, uint8_t code);
// Always writes something: the name, or "unit 123".
void unitLabel(const Profile *p, uint8_t code, char *out, uint8_t outSize);

uint8_t count();                        // how many profiles are loaded

// Replace the table. Used by the tests, and the seam a DDL-driven loader would
// use later. Pass nullptr to go back to the built-in table.
void install(const Profile *table, uint8_t n);

}  // namespace profile
}  // namespace hart
