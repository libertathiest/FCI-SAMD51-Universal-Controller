// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#include "usb_drive.h"
#include <Adafruit_TinyUSB.h>
#include "app.h"
#include "drive_fat.h"
#include "dump_store.h"

namespace usb_drive {
namespace {

Adafruit_USBD_MSC msc;
volatile uint32_t g_backAt = 0;            // non-zero: the drive is "out" until this time, then comes back rebuilt

void rebuild() {
  dump_store::Entry *e = dump_store::sharedList();      // shared with the fetch command and the Saved dumps screen
  int n = dump_store::list(e, dump_store::MAX_FILES);
  drive_fat::build(e, n, FW_NUMBER " " __DATE__);
}

int32_t readCb(uint32_t lba, void *buffer, uint32_t bufsize) {
  uint8_t *p = (uint8_t *)buffer;
  for (uint32_t done = 0; done + drive_fat::SECTOR <= bufsize; done += drive_fat::SECTOR) drive_fat::readSector(lba++, p + done);
  return (int32_t)bufsize;
}
int32_t writeCb(uint32_t, uint8_t *, uint32_t) { return -1; }      // read-only
void flushCb() {}
bool writableCb() { return false; }

// While a new dump is being added the drive reports "no medium"; the PC drops its cached view and reads the drive again
// when it comes back.  (The same thing a card reader does when a card is swapped.)
bool readyCb() {
  if (!g_backAt) return true;
  if ((int32_t)(millis() - g_backAt) < 0) return false;
  rebuild(); g_backAt = 0;
  return true;
}

}  // namespace

void begin() {
  rebuild();
  msc.setID("FCI", "Saved dumps", FW_NUMBER);
  msc.setCapacity(drive_fat::TOTAL_SECTORS, drive_fat::SECTOR);
  msc.setReadWriteCallback(readCb, writeCb, flushCb);
  msc.setWritableCallback(writableCb);
  msc.setReadyCallback(readyCb);
  msc.setUnitReady(true);
  msc.begin();
  if (TinyUSBDevice.mounted()) { TinyUSBDevice.detach(); delay(10); TinyUSBDevice.attach(); }   // enumerate again, now with the drive
}

void noteNewDump() {
  uint32_t t = millis() + 1500; if (!t) t = 1;
  g_backAt = t;
}

}  // namespace usb_drive
