// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#include "robust.h"

namespace robust {
namespace {

constexpr uint32_t MAGIC = 0xFA017EC5u;
Fault *const rec = (Fault *)BKUPRAM_ADDR;                     // 8 KB backup RAM, survives reset

uint32_t sum(const Fault &f) {
  const uint32_t *w = (const uint32_t *)&f;
  uint32_t s = 0x5A5A5A5Au;
  for (unsigned i = 0; i < offsetof(Fault, check) / 4; i++) s = (s << 5 | s >> 27) ^ w[i];
  return s;
}

bool debugger() { return CoreDebug->DHCSR & CoreDebug_DHCSR_C_DEBUGEN_Msk; }

void wdtOff() {
  WDT->CTRLA.reg = 0;
  while (WDT->SYNCBUSY.reg) {}
}

}  // namespace

void begin() {
  MCLK->AHBMASK.reg |= MCLK_AHBMASK_BKUPRAM;
  MCLK->APBAMASK.reg |= MCLK_APBAMASK_WDT;
  if (debugger()) { wdtOff(); return; }                        // bench debugging: no surprise resets
  wdtOff();
  WDT->CONFIG.reg = WDT_CONFIG_PER_CYC4096;                    // 4096 / 1.024 kHz = 4 s
  WDT->EWCTRL.reg = 0;
  WDT->CTRLA.reg = WDT_CTRLA_ENABLE;
  while (WDT->SYNCBUSY.reg) {}
}

void kick() {
  if (!WDT->CTRLA.bit.ENABLE) return;
  if (debugger()) { wdtOff(); return; }                        // J-Link attached later: stop the dog
  if (!WDT->SYNCBUSY.bit.CLEAR) WDT->CLEAR.reg = WDT_CLEAR_CLEAR_KEY;
}

const Fault *lastFault() {
  MCLK->AHBMASK.reg |= MCLK_AHBMASK_BKUPRAM;
  return (rec->magic == MAGIC && rec->check == sum(*rec)) ? rec : nullptr;
}

void clearFault() { rec->magic = 0; rec->count = 0; rec->check = 0; }

}  // namespace robust

// ---------------------------------------------------------------- HardFault
// MemManage, BusFault and UsageFault are not enabled separately, so they all arrive here.
extern "C" __attribute__((used, noreturn)) void robust_fault(uint32_t *sp) {
  using namespace robust;
  MCLK->AHBMASK.reg |= MCLK_AHBMASK_BKUPRAM;
  uint32_t n = lastFault() ? rec->count : 0;
  bool spOk = (uint32_t)sp >= HSRAM_ADDR && (uint32_t)sp <= HSRAM_ADDR + HSRAM_SIZE - 32;
  rec->magic = MAGIC;
  rec->count = n + 1;
  rec->pc = spOk ? sp[6] : 0xFFFFFFFFu;                        // stacked PC: the faulting instruction
  rec->lr = spOk ? sp[5] : 0xFFFFFFFFu;                        // stacked LR: who called it
  rec->cfsr = SCB->CFSR; rec->hfsr = SCB->HFSR;
  rec->bfar = SCB->BFAR; rec->mmfar = SCB->MMFAR;
  rec->check = sum(*rec);
  if (CoreDebug->DHCSR & CoreDebug_DHCSR_C_DEBUGEN_Msk) __BKPT(0);   // under Ozone: stop here, context intact
  NVIC_SystemReset();
  while (true) {}
}

extern "C" __attribute__((naked, used)) void HardFault_Handler() {
  __asm volatile(
      " tst lr, #4      \n"
      " ite eq          \n"
      " mrseq r0, msp   \n"
      " mrsne r0, psp   \n"
      " b robust_fault  \n");
}
