// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Road-show safety net: hardware watchdog and a crash record that survives the reset.
//   Watchdog: about 4 s. board::service() feeds it every loop; flash writes feed it too.
//     A hang anywhere (I2C bus stuck, a wait that never ends) becomes a reboot, not a dead box.
//     It switches itself off while a debugger (J-Link) is attached, so halting in Ozone is safe.
//   Crash record: the HardFault handler stores PC, LR and the fault registers in backup RAM
//     (BKUPRAM, kept through every reset except power-on) and reboots.  System page shows it.
#pragma once
#include <Arduino.h>

namespace robust {

struct Fault {
  uint32_t magic, count;           // count: faults since the record was last cleared
  uint32_t pc, lr, cfsr, hfsr, bfar, mmfar;
  uint32_t check;                  // guards against random BKUPRAM content after power-on
};

void begin();                      // enable the watchdog (skipped while a debugger is attached)
void kick();                       // feed the watchdog; call from anywhere that may run long
const Fault *lastFault();          // nullptr if no valid record
void clearFault();

}  // namespace robust
