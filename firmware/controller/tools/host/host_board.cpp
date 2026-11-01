#include "Arduino.h"
int g_pinLevel[64];
// board:: functions the UI and the apps call, as no-ops for the PC preview.
#include "board.h"
namespace board {
void led(bool, bool, bool) {}
void flash(bool, bool, bool, uint16_t) {}
void flash(Rgb, uint16_t) {}
void beep(uint16_t, uint16_t) {}
void beep2(uint16_t, uint16_t, uint16_t, uint16_t) {}
bool usbPresent() { return false; }
bool supply24() { return true; }
float vin() { return 24.1f; }
float loopmA() { return 12.34f; }
float loopVoltsNow() { return 1.85f; }
Time now() { Time t = { 10, 42, 7, 11, 10, 2026, true }; return t; }
}
