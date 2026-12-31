// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#include "hart_profile.h"
#include "hart_cmd.h"
#include <stdio.h>

namespace hart {
namespace profile {

namespace {

// ---------------------------------------------------------------------------
// Built-in profiles. DETECTION NEEDS NO DDL: manufacturer, device type and
// device revision all come from command 0. The DDL is only needed for the
// *unit names* and the device-specific commands.
//
// ST80, bench run 2026-11-09. Command 0 reply (HART 7, universal rev 7):
//   FE A6 7F 05 07 02 00 00 00 0A 0F 2A 05 07 00 01 00 00 A6 00 A6 01
//   expanded device type 0xA67F -> manufacturer byte 0xA6 (FCI), type 0x7F
//   device rev 2, software rev 0, device ID 0A0F2A, wants 5 preambles,
//   manufacturer ID (bytes 17-18) 0x00A6, private label 0x00A6.
//
// The ST100 DDL on file is A67F0101.ddl -- SAME device type 0xA67F, but device
// revision 01. So 0xA67F is FCI's thermal-dispersion family, not one model.
// This entry is pinned to device rev 2 because that is the only revision we
// have actually seen say "ST80"; if an ST100 also reports rev 2 it will be
// mislabelled, and the range needs splitting on something else (cmd 0 alone
// cannot tell them apart if FCI reused the revision).
//
// No unit names yet. DO NOT reuse the Modbus unit codes from the ST80 work
// (flow 70 = SFPS, temperature 71 = degF): HART has its own unit code space.
// The meter reported PV unit 20 on command 3 -- name it from the DDL, not by
// guessing.
// ---------------------------------------------------------------------------
constexpr Profile BUILT_IN[] = {
  { 0xA6, 0x7F, 2, 2, "ST80", "FCI", nullptr, 0 },
};
constexpr uint8_t BUILT_IN_COUNT = sizeof(BUILT_IN) / sizeof(BUILT_IN[0]);

const Profile *table = BUILT_IN;
uint8_t tableCount = BUILT_IN_COUNT;

}  // namespace

void install(const Profile *t, uint8_t n) {
  if (t == nullptr) { table = BUILT_IN; tableCount = BUILT_IN_COUNT; return; }
  table = t;
  tableCount = n;
}

uint8_t count() { return tableCount; }

const Profile *match(const frame::Identity &id) {
  if (!id.valid) return nullptr;
  for (uint8_t i = 0; i < tableCount; ++i) {
    const Profile &p = table[i];
    if (p.manufacturer != id.manufacturer) continue;
    if (p.deviceType != id.deviceType) continue;
    if (id.deviceRev < p.minRev || id.deviceRev > p.maxRev) continue;   // revision matters: the DD is keyed by it
    return &p;
  }
  return nullptr;
}

const char *unitName(const Profile *p, uint8_t code) {
  if (p && p->units) {
    for (uint8_t i = 0; i < p->unitCount; ++i)
      if (p->units[i].code == code) return p->units[i].name;
  }
  return cmd::unitName(code);           // the handful we can name without a DDL
}

void unitLabel(const Profile *p, uint8_t code, char *out, uint8_t outSize) {
  if (!out || outSize == 0) return;
  const char *n = unitName(p, code);
  if (n) { snprintf(out, outSize, "%s", n); return; }
  snprintf(out, outSize, "unit %u", (unsigned)code);
}

}  // namespace profile
}  // namespace hart
