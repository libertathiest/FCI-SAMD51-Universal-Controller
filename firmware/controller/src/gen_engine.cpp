// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#include "gen_engine.h"
#include "sine_table.h"
#include <Arduino.h>
#include <Adafruit_ZeroDMA.h>
#include <math.h>

// TC2 overflow -> DMA -> DAC0, one 16-bit sample at a time, from two 3 ms buffers in turn.
//  - Each buffer is its own one-shot DMA job.  No linked or looping descriptors: the SAMD51 errata say a linked channel can fetch
//    a wrong descriptor when another channel is enabled, and the display enables its own all the time.
//  - The DMA callback runs with every interrupt off (Adafruit_ZeroDMA), so it only starts the other buffer.  The mixing is done
//    in TC2_Handler, a software-triggered interrupt at the lowest priority: serial ports, knob and USB go first.
//  - The DAC keeps its beat while the processor is busy or has interrupts off (the status LED takes 30 us at a time).
namespace gen {
namespace {

constexpr uint32_t FS = 48000;                       // sample rate
constexpr uint32_t CHUNK = FS / 1000;                // 1 ms: pitch and loudness slope are fixed within a chunk
constexpr uint32_t CHUNKS = 3;                       // per buffer
constexpr int32_t DAC_MID = 2048, DAC_AMP = 1900;    // +/- 1900 counts around mid-scale (about 93 % of full scale)
constexpr int32_t FULL = DAC_AMP << 17;              // gain 1: wave (+/- 32767) * gain, upper 32 bits = DAC counts
constexpr int32_t FADE = FULL / 50;                  // per chunk: gain 0 -> 1 in 50 ms
constexpr int SLIDE = 100;                           // chunks (ms) for the resting voltage to glide between 0 V and mid-scale
constexpr uint32_t STUCK_MS = 50;
#ifdef PIN_SPEAKER_DAC
constexpr bool CLOSED_AT_MID = true;                 // rev B: board::begin() puts the DAC at mid-scale, and the muted amplifier hides it
#else
constexpr bool CLOSED_AT_MID = false;                // rev A: J2 goes straight out, so it is held at 0 V
#endif

struct Voice {                                       // the mixer's own state
  uint32_t phase, step, glideLeft, glideRatio;       // glide: 1 ms steps still to go, factor per step (2^30 = 1)
  int32_t gain;                                      // 0 to FULL
  int slide;                                         // 0 = DAC at 0 V ... SLIDE = at mid-scale
} v = { 0, 0, 0, 0, 0, CLOSED_AT_MID ? SLIDE : 0 };
volatile uint8_t wave = SINE;
volatile bool on = false, up = CLOSED_AT_MID;                // wanted: tone, mid-scale

uint16_t buf[2][CHUNK * CHUNKS];
volatile uint8_t now = 0;                            // the buffer the DMA is playing
volatile bool open = false, active = false;          // open: keep going at the end of each buffer.  active: the DMA is running
volatile uint32_t beatMs = 0, mixed = 0;             // last buffer change; buffers mixed so far
Adafruit_ZeroDMA dma;
DmacDescriptor *desc = nullptr;

void timer(bool run) { TC2->COUNT16.CTRLA.bit.ENABLE = run; }

int32_t restAt(int i) {                              // S-shaped glide between 0 V and mid-scale, in 1/65536 count
  const int32_t c = SINE_TABLE[(256 + i * 512 / SLIDE) & 1023];       // cos, 32767 ... -32767
  return i <= 0 ? 0 : i >= SLIDE ? DAC_MID << 16 : (32767 - c) * DAC_MID;
}

// One chunk each, in functions of their own so the inner loops stay in registers.  g: gain, b: resting voltage; dg, db: per sample.
__attribute__((noinline)) void sine(uint16_t *q, uint32_t ph, uint32_t st, int32_t g, int32_t dg, int32_t b, int32_t db) {
  const int16_t *const table = SINE_TABLE;
  for (uint16_t *const end = q + CHUNK; q != end; ph += st) {
    const int16_t *const t = table + (ph >> 22);     // 1024 steps, linear interpolation between them
    const int32_t s = t[0] + (((t[1] - t[0]) * (int32_t)((ph >> 6) & 0xFFFF)) >> 16);
    g += dg; b += db;
    *q++ = (uint16_t)((b >> 16) + (int32_t)(((int64_t)s * g) >> 32));
  }
}
__attribute__((noinline)) void other(uint16_t *q, uint32_t ph, uint32_t st, int32_t g, int32_t dg, int32_t b, int32_t db, bool square) {
  for (uint16_t *const end = q + CHUNK; q != end; ph += st) {
    const int32_t h = (int32_t)(ph >> 16);
    const int32_t s = square ? (h & 0x8000 ? -32767 : 32767) : h < 32768 ? h * 2 - 32768 : 32767 - (h - 32768) * 2;
    g += dg; b += db;
    *q++ = (uint16_t)((b >> 16) + (int32_t)(((int64_t)s * g) >> 32));
  }
}

void mix(uint8_t n) {
  uint16_t *p = buf[n];
  for (uint32_t c = 0; c < CHUNKS; c++, p += CHUNK) {
    const int32_t b = restAt(v.slide);
    if (up ? v.slide < SLIDE : (v.slide > 0 && !v.gain)) v.slide += up ? 1 : -1;
    const int32_t db = (restAt(v.slide) - b) / (int32_t)CHUNK;
    int32_t dg = (on && v.slide == SLIDE ? FULL : 0) - v.gain;
    dg = dg > FADE ? FADE : dg < -FADE ? -FADE : dg;
    if (!v.gain && !dg && !db) {                     // silent
      const uint16_t r = (uint16_t)(b >> 16);
      for (uint32_t i = 0; i < CHUNK; i++) p[i] = r;
    } else if (wave == SINE) sine(p, v.phase, v.step, v.gain, dg / (int32_t)CHUNK, b, db);
    else other(p, v.phase, v.step, v.gain, dg / (int32_t)CHUNK, b, db, wave == SQUARE);
    v.gain += dg;
    v.phase += v.step * CHUNK;
    if (v.glideLeft) { v.step = (uint32_t)(((uint64_t)v.step * v.glideRatio) >> 30); v.glideLeft--; }
  }
  mixed++;
}

bool play(uint8_t n) {
  now = n;
  desc->SRCADDR.reg = (uint32_t)(uintptr_t)(buf[n] + CHUNK * CHUNKS);    // the DMAC counts back from the end
  return dma.startJob() == DMA_STATUS_OK;
}

void done(Adafruit_ZeroDMA *) {                      // interrupts are off here: keep it short
  if (!open || !play(now ^ 1)) { active = false; timer(false); return; }
  beatMs = millis();
  NVIC_SetPendingIRQ(TC2_IRQn);                      // refill the one that just ended
}

void run() {
  mix(0); mix(1);
  beatMs = millis(); active = true; open = true;
  timer(true);
  if (!play(0)) { active = open = false; timer(false); }
}

void unstick() {                                     // the DMA end was lost: start again
  const uint32_t beat = beatMs;                      // read first: a buffer may end between the two reads
  if (!open || (active && (int32_t)(millis() - beat) < (int32_t)STUCK_MS)) return;
  dma.abort(); timer(false); run();
}

// Wait until the mixer has got there and the two buffers it filled on the way have been played.
template <class F> void until(F there) {
  const uint32_t t0 = millis();
  while (!there() && active && millis() - t0 < 300) delay(1);
  const uint32_t m = mixed;
  while (mixed - m < 3 && active && millis() - t0 < 400) delay(1);
}

}  // namespace

extern "C" void TC2_Handler() { mix(now ^ 1); }      // set pending by done(), never by the timer

void begin() {
  if (open) return;
  noInterrupts(); v.gain = 0; v.phase = 0; v.glideLeft = 0; interrupts();
  on = false;
  if (!desc) {
    GCLK->PCHCTRL[TC2_GCLK_ID].reg = GCLK_PCHCTRL_GEN_GCLK0_Val | (1 << GCLK_PCHCTRL_CHEN_Pos);   // 120 MHz
    TC2->COUNT16.CTRLA.bit.ENABLE = 0;
    while (TC2->COUNT16.SYNCBUSY.bit.ENABLE) {}
    TC2->COUNT16.CTRLA.reg = TC_CTRLA_SWRST;
    while (TC2->COUNT16.SYNCBUSY.bit.SWRST) {}
    TC2->COUNT16.CTRLA.reg = TC_CTRLA_MODE_COUNT16 | TC_CTRLA_PRESCALER_DIV1;
    TC2->COUNT16.WAVE.reg = TC_WAVE_WAVEGEN_MFRQ;    // count to CC0, then restart
    TC2->COUNT16.CC[0].reg = (uint16_t)(F_CPU / FS - 1);
    while (TC2->COUNT16.SYNCBUSY.bit.CC0) {}
    NVIC_SetPriority(TC2_IRQn, (1 << __NVIC_PRIO_BITS) - 1);   // TC2's own interrupts stay off: this is the mixer's
    NVIC_ClearPendingIRQ(TC2_IRQn);
    NVIC_EnableIRQ(TC2_IRQn);
    if (dma.allocate() != DMA_STATUS_OK) return;
    dma.setTrigger(TC2_DMAC_ID_OVF);
    dma.setAction(DMA_TRIGGER_ACTON_BEAT);
    dma.setPriority(DMA_PRIORITY_2);                 // ahead of the display's long transfers: even sample timing
    dma.setCallback(done);
    desc = dma.addDescriptor(buf[0], (void *)&DAC->DATA[0].reg, CHUNK * CHUNKS, DMA_BEAT_SIZE_HWORD, true, false);
    if (!desc) return;
  }
  run();
  wake();
}

void shutdown() {
  if (CLOSED_AT_MID) { on = false; until([] { return v.gain == 0; }); }
  else rest();                                       // ramps the tone out, leaves J2 at 0 V
  open = false;                                      // the DMA stops at the end of this buffer
  const uint32_t t0 = millis();
  while (active && millis() - t0 < 20) {}
  if (active) { dma.abort(); timer(false); active = false; }
}

void setWave(Wave w) { wave = w < N_WAVES ? w : SINE; }

void setFreq(float hz) {
  if (hz < MIN_HZ) hz = MIN_HZ;
  if (hz > MAX_HZ) hz = MAX_HZ;
  const uint32_t s = (uint32_t)((double)hz * 4294967296.0 / (double)FS + 0.5);
  noInterrupts(); v.glideLeft = 0; v.step = s; interrupts();
}

void glide(float hz, uint32_t ms) {
  if (hz < MIN_HZ) hz = MIN_HZ;
  if (hz > MAX_HZ) hz = MAX_HZ;
  if (!ms || !v.step) { setFreq(hz); return; }
  const uint32_t r = (uint32_t)(1073741824.0 * pow((double)hz / freqNow(), 1.0 / ms) + 0.5);
  noInterrupts(); v.glideRatio = r; v.glideLeft = ms; interrupts();
}

float freqNow() { noInterrupts(); const uint32_t s = v.step; interrupts(); return (float)(s * ((double)FS / 4294967296.0)); }

void rest() { on = false; up = false; until([] { return v.gain == 0 && v.slide == 0; }); }
void wake() { up = true; until([] { return v.slide == SLIDE; }); }

void start() { unstick(); on = true; }
void stop()  { on = false; }
bool running() { return on; }

const char *waveName(Wave w) {
  static const char *const N[] = { "SINE", "SQUARE", "TRIANGLE" };
  return w < N_WAVES ? N[w] : "?";
}

}  // namespace gen
