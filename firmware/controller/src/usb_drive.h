// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// The controller shows up on a PC as a read-only USB drive (label FCI-UC) next to its USB serial port, with every saved ST51
// dump as a CSV file plus INFO.TXT (see drive_fat.h).  The serial port is unchanged: the fetch and DR-check web pages and the
// FS10 bridge keep working, and both can be used at the same time.
#pragma once

namespace usb_drive {

#if defined(FB_HOST) || defined(DUMP_STORE_HOST)
inline void begin() {}
inline void noteNewDump() {}          // PC preview and test builds: no USB
#else
void begin();                         // call in setup(), before Serial.begin()
void noteNewDump();                   // after a dump is saved: the drive disappears for a moment and comes back with the new file
#endif

}  // namespace usb_drive
