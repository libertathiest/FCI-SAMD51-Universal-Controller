#include "gen_engine.h"
#include "board.h"
#include <Arduino.h>
#include <math.h>

namespace gen {
namespace {

constexpr uint32_t FS = 48000;                       // sample rate
constexpr int32_t DAC_MID = 2048, DAC_AMP = 1900;    // +/- 1900 counts around mid-scale (about 93 % of full scale)
constexpr int32_t RAMP_STEP = 65536 / (FS / 20);     // gain 0 -> 1 in 50 ms

int16_t sineTab[1025];                               // one cycle plus a wrap point, +/- 32767

volatile uint32_t phase = 0, step = 0;
volatile uint8_t wave = SINE;
volatile int32_t gain = 0, gainTarget = 0;           // 16.16, 0 = silent
bool ready = false;

inline void dacWrite(int32_t v) {
  if (!DAC->SYNCBUSY.bit.DATA0) DAC->DATA[0].reg = (uint16_t)v;     // skip a sample rather than wait
}

}  // namespace

extern "C" void TC2_Handler() {
  if (!TC2->COUNT16.INTFLAG.bit.MC0) return;
  TC2->COUNT16.INTFLAG.reg = TC_INTFLAG_MC0;

  uint32_t p = phase;
  phase = p + step;
  int32_t s;
  switch (wave) {
    case SQUARE:   s = (p & 0x80000000u) ? -32767 : 32767; break;
    case TRIANGLE: { int32_t q = (int32_t)(p >> 16); s = q < 32768 ? q * 2 - 32768 : 32767 - (q - 32768) * 2; break; }
    default: {                                       // sine: 1024-entry table, linear interpolation
      uint32_t i = p >> 22, f = (p >> 6) & 0xFFFF;
      int32_t a = sineTab[i], b = sineTab[i + 1];
      s = a + (((b - a) * (int32_t)f) >> 16);
    }
  }
  if (gain != gainTarget) {                          // soft start / stop
    gain += gain < gainTarget ? RAMP_STEP : -RAMP_STEP;
    if (gain < 0) gain = 0;
    if (gain > 65536) gain = 65536;
    if ((gainTarget == 0 && gain < RAMP_STEP) || (gainTarget == 65536 && gain > 65536 - RAMP_STEP)) gain = gainTarget;
  }
  int32_t out = ((s * DAC_AMP) >> 15);              // +/- DAC_AMP
  out = (out * (gain >> 4)) >> 12;                   // times gain (16.16 -> 12-bit fraction)
  dacWrite(DAC_MID + out);
}

void begin() {
  if (!ready) {
    for (int i = 0; i <= 1024; i++) sineTab[i] = (int16_t)lroundf(32767.0f * sinf(2.0f * (float)M_PI * i / 1024.0f));
    ready = true;
  }
  analogWrite(PIN_AUDIO_DAC, DAC_MID);               // the core sets the DAC up on first use
  gain = gainTarget = 0; phase = 0;

  GCLK->PCHCTRL[TC2_GCLK_ID].reg = GCLK_PCHCTRL_GEN_GCLK0_Val | (1 << GCLK_PCHCTRL_CHEN_Pos);   // 120 MHz
  TC2->COUNT16.CTRLA.reg &= ~TC_CTRLA_ENABLE;
  while (TC2->COUNT16.SYNCBUSY.bit.ENABLE) {}
  TC2->COUNT16.CTRLA.reg = TC_CTRLA_SWRST;
  while (TC2->COUNT16.SYNCBUSY.bit.SWRST) {}
  TC2->COUNT16.CTRLA.reg = TC_CTRLA_MODE_COUNT16 | TC_CTRLA_PRESCALER_DIV1;
  TC2->COUNT16.WAVE.reg = TC_WAVE_WAVEGEN_MFRQ;      // count to CC0, then restart
  TC2->COUNT16.CC[0].reg = (uint16_t)(F_CPU / FS - 1);
  while (TC2->COUNT16.SYNCBUSY.bit.CC0) {}
  TC2->COUNT16.INTENSET.reg = TC_INTENSET_MC0;
  NVIC_SetPriority(TC2_IRQn, 3);
  NVIC_ClearPendingIRQ(TC2_IRQn);
  NVIC_EnableIRQ(TC2_IRQn);
  TC2->COUNT16.CTRLA.reg |= TC_CTRLA_ENABLE;
  while (TC2->COUNT16.SYNCBUSY.bit.ENABLE) {}
}

void shutdown() {
  gainTarget = 0;
  uint32_t t0 = millis();
  while (gain != 0 && millis() - t0 < 100) {}        // wait for the ramp-out
  NVIC_DisableIRQ(TC2_IRQn);
  TC2->COUNT16.CTRLA.reg &= ~TC_CTRLA_ENABLE;
  while (TC2->COUNT16.SYNCBUSY.bit.ENABLE) {}
  analogWrite(PIN_AUDIO_DAC, DAC_MID);
}

void setWave(Wave w) { wave = w < N_WAVES ? w : SINE; }

void setFreq(float hz) {
  if (hz < MIN_HZ) hz = MIN_HZ;
  if (hz > MAX_HZ) hz = MAX_HZ;
  step = (uint32_t)((double)hz * 4294967296.0 / (double)FS + 0.5);
}

void start() { gainTarget = 65536; }
void stop()  { gainTarget = 0; }
bool running() { return gainTarget != 0; }

const char *waveName(Wave w) {
  static const char *const N[] = { "SINE", "SQUARE", "TRIANGLE" };
  return w < N_WAVES ? N[w] : "?";
}

}  // namespace gen
