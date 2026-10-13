// Waveform engine: a phase accumulator (DDS) in a 48 kHz timer interrupt writes the DAC (PA02 -> buffer -> TPL0401 -> J2).
// The frequency is exact (32-bit phase, 48 kHz / 2^32 resolution) and independent of the main loop and the display.
// Start and stop ramp the amplitude over about 50 ms so there is no click, and the DAC idles at mid-scale.
#pragma once
#include <stdint.h>

namespace gen {

enum Wave : uint8_t { SINE, SQUARE, TRIANGLE, N_WAVES };
constexpr float MIN_HZ = 0.1f, MAX_HZ = 5000.0f;     // 48 kHz sample rate: 9.6 samples per cycle at the top

void begin();                      // timer and DAC set-up (call once, when the app opens)
void shutdown();                   // ramp out, stop the timer (when the app closes)
void setWave(Wave w);
void setFreq(float hz);            // clamped to MIN_HZ..MAX_HZ
void start();                      // ramp the amplitude up
void stop();                       // ramp it down (the timer keeps running, the DAC sits at mid-scale)
bool running();
const char *waveName(Wave w);

}  // namespace gen
