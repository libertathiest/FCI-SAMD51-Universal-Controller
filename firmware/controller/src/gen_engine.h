// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Waveform engine: a phase accumulator (DDS) at 48 kHz.  A timer paces a DMA channel that feeds the DAC (PA02 -> buffer -> TPL0401 -> rev A: J2,
// rev B: TPA3118 module);
// the processor only mixes one 3 ms block at a time, about 330 short interrupts a second while open.
// The frequency is exact (32-bit phase, 48 kHz / 2^32 resolution) and independent of the main loop and the display.
// Start and stop ramp the amplitude over about 50 ms so there is no click.  The DAC idles at mid-scale while the engine is open, at 0 V otherwise
// (rev B: always at mid-scale, with the amplifier muted).  Rev A: set the volume before begin(), while J2 is at 0 V.  A change is heard within 6 ms.
#pragma once
#include <stdint.h>

namespace gen {

enum Wave : uint8_t { SINE, SQUARE, TRIANGLE, N_WAVES };
constexpr float MIN_HZ = 0.1f, MAX_HZ = 5000.0f;     // 48 kHz sample rate: 9.6 samples per cycle at the top

void begin();                      // timer and DAC set-up (call once, when the app opens)
void shutdown();                   // ramp out, stop the timer (when the app closes)
void setWave(Wave w);
void setFreq(float hz);            // clamped to MIN_HZ..MAX_HZ
void glide(float hz, uint32_t ms); // move smoothly from the present frequency, by equal musical steps; setFreq() ends it
float freqNow();                   // what is playing this moment
void start();                      // ramp the amplitude up
void stop();                       // ramp it down (the timer keeps running, the DAC sits at mid-scale)
bool running();
// The volume chip divides the DAC's resting voltage too, so a volume change makes a click unless the DAC is at 0 V.
void rest();                       // tone out, then the DAC glides from mid-scale to 0 V: the volume can now jump silently
void wake();                       // and glides back up, ready to play
const char *waveName(Wave w);

}  // namespace gen
