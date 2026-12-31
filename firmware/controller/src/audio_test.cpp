// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Audio test.  The same file is used for rev A and rev B.
//   First     Turn: Probe / Onboard speaker    Push: open     (the panel button comes back here)
//   Then, hold the knob for the next test:
//   Sweeps     Turn: choose    Push: play
//   Tone       Turn: adjust    Push: frequency / level
//   Resonance  Turn: level     Push: start, then push each time it is loudest
// Resonance goes up, down, up, down.  A person always pushes late: that reads high going up and low going down, so the
// middle of the two directions is the answer.  Tone then opens on that frequency for fine tuning.
//
// Rev A: both choices play on J2 (the choice sets the frequencies), through whatever amplifier is connected there.
// Rev B: Probe = the TPA3118 module, Onboard speaker = U10.  Only the chosen one is ever switched on.
#include "audio_test.h"
#include "ui.h"
#include "gen_engine.h"
#include "gen_volume.h"
#ifdef PIN_SPEAKER_DAC                                 // rev B
#include "io_expander.h"
#include "speaker.h"
#endif
#include <Wire.h>
#include <math.h>

namespace audio_test {
namespace {

struct Sweep { const char *name; uint16_t from, to, ms; };
struct Output {
  const char *name, *tag, *where;
  uint16_t lo, hi, tone;                               // resonance and tone range, first tone
  Sweep sweep[6];
};
constexpr int N_SWEEPS = 6, N_OUTPUTS = 2;
#ifdef PIN_SPEAKER_DAC
#define WHERE_PROBE "Probe amplifier, J2"
#define WHERE_SPEAKER "U10 amplifier, J12"
#else
#define WHERE_PROBE "J2: TPA3118 amp and probe"
#define WHERE_SPEAKER "J2: PAM8302 amp and 1511"
#endif
constexpr Output OUTPUTS[N_OUTPUTS] = {
  { "Probe", "PROBE", WHERE_PROBE, 30, 600, 134,
    { { "Full range", 30, 600, 6000 }, { "Low", 30, 134, 4000 }, { "Around 134", 100, 180, 4000 },
      { "High", 134, 600, 4000 }, { "Down", 600, 30, 6000 }, { "Quick", 60, 300, 800 } } },
  { "Onboard speaker", "SPEAKER", WHERE_SPEAKER, 200, 5000, 1000,
    { { "Start-up", 500, 1500, 550 }, { "Good", 900, 1800, 260 }, { "Fail", 1100, 550, 300 },
      { "LO to HI", 560, 1120, 260 }, { "HI to LO", 1120, 560, 260 }, { "Full range", 200, 5000, 4000 } } },
};
enum Mode : uint8_t { CHOOSE, SWEEPS, TONE, RESONANCE };
const char *const MODE_NAMES[] = { "", "Sweeps", "Steady tone", "Find resonance" };
constexpr uint32_t PASS_MS = 12000, FADE_MS = 50;      // one direction; the fade-out
constexpr uint8_t PASSES = 4;

Mode mode;
uint8_t output, level, pick, pass;
bool editLevel, running;                               // running: a sweep or a resonance run is playing
float toneHz, mark[PASSES], found;                     // mark: the last push in each pass, 0 = none
uint32_t startMs, drawMs;

const Output &out() { return OUTPUTS[output]; }

// ---------------------------------------------------------------- the chosen output
#ifdef PIN_SPEAKER_DAC
bool onSpeaker() { return output == 1; }
#else
constexpr bool onSpeaker() { return false; }           // rev A has one audio output
#endif

void setLevel(int l) {
  level = genvolume::clamp(l);
#ifdef PIN_SPEAKER_DAC
  if (onSpeaker()) { speaker::setLevel(speaker::MAX_LEVEL * level / genvolume::MAX_LEVEL); return; }
#endif
  Wire.beginTransmission(0x2E); Wire.write(0x00); Wire.write(level);
  if (Wire.endTransmission()) ui::status("Volume chip not answering", ui::BAD);
}
void open() {
  setLevel(genvolume::START_LEVEL);                    // quiet, every time; before begin(), so the change itself is silent
  if (!onSpeaker()) { gen::begin(); gen::setWave(gen::SINE); }
#ifdef PIN_SPEAKER_DAC
  if (!onSpeaker()) io::probeMute(false);              // the DAC rests at mid-scale: no thump
#endif
}
void close() {
#ifdef PIN_SPEAKER_DAC
  if (onSpeaker()) { speaker::stop(); speaker::setLevel(speaker::LEVEL); return; }
#endif
  gen::shutdown();                                     // ramps out first
#ifdef PIN_SPEAKER_DAC
  io::probeMute(true);
#endif
}
void stop() {
#ifdef PIN_SPEAKER_DAC
  if (onSpeaker()) { speaker::stop(); return; }
#endif
  gen::stop();
}
void play(float hz) {
#ifdef PIN_SPEAKER_DAC
  if (onSpeaker()) { speaker::steady(hz); return; }
#endif
  gen::setFreq(hz); gen::start();
}
void glide(float hz, uint32_t ms) {
#ifdef PIN_SPEAKER_DAC
  if (onSpeaker()) { speaker::glide(hz, ms); return; }
#endif
  gen::glide(hz, ms);
}
float freqNow() {
#ifdef PIN_SPEAKER_DAC
  if (onSpeaker()) return speaker::freqNow();
#endif
  return gen::freqNow();
}

// ---------------------------------------------------------------- screen
void bigFreq(float hz, uint16_t colour) {
  char b[16]; snprintf(b, sizeof b, hz < 100 ? "%.1f Hz" : "%.0f Hz", hz);
  ui::put(ui::FNT_HUGE, 10, 64, 300, 52, b, colour, ui::AL_CENTER, ui::BG);
}
void line(int16_t y, const char *s, uint16_t colour) { ui::put(ui::FNT_TEXTB, 10, y, 300, 22, s, colour, ui::AL_CENTER, ui::BG); }

void levelBar() {
  const bool on = mode == TONE ? editLevel : mode == RESONANCE;
  char b[24]; snprintf(b, sizeof b, "Level %u of %u", level, genvolume::MAX_LEVEL);
  ui::put(ui::FNT_TEXTB, 10, 170, 130, 24, b, on ? ui::WARN : ui::FG, ui::AL_LEFT, ui::BG);
  ui::tft.fillRect(146, 178, 164, 8, ui::PANEL);
  if (level) ui::tft.fillRect(146, 178, 164 * level / genvolume::MAX_LEVEL, 8, on ? ui::WARN : ui::OK);
}

float middle(int first) {                              // geometric mean of the marks in one direction, 0 = none
  float logs = 0; int n = 0;
  for (int i = first; i < PASSES; i += 2) if (mark[i] > 0) { logs += logf(mark[i]); n++; }
  return n ? expf(logs / n) : 0;
}

void results() {
  char b[48];
  const float up = middle(0), down = middle(1);
  if (up > 0 && down > 0) snprintf(b, sizeof b, "Up %.0f   Down %.0f", up, down);
  else if (up > 0) snprintf(b, sizeof b, "Up %.0f   Down --", up);
  else if (down > 0) snprintf(b, sizeof b, "Up --   Down %.0f", down);
  else snprintf(b, sizeof b, running ? "Push when it is loudest" : "%u to %u Hz", out().lo, out().hi);
  line(142, b, ui::LIGHT_ORANGE);
}

void drawChoice() {
  ui::header("Audio", "", 0);
  for (int i = 0; i < N_OUTPUTS; i++) {
    const bool sel = i == output; const int16_t y = 42 + i * 76;
    ui::tft.fillRoundRect(10, y, 300, 66, 8, sel ? ui::ACCENT : ui::PANEL);
    ui::put(ui::FNT_BOLD, 20, y + 6, 280, 30, OUTPUTS[i].name, ui::FG, ui::AL_CENTER);
    ui::put(ui::FNT_TEXT, 20, y + 36, 280, 22, OUTPUTS[i].where, sel ? ui::FG : ui::STATUS_COL, ui::AL_CENTER);
  }
  ui::status("Turn: choose  Push: open");
}

void draw() {
  ui::clear();
  if (mode == CHOOSE) { drawChoice(); ui::flushAll(); return; }
  ui::header(MODE_NAMES[mode], out().tag, ui::OK);
  char b[48];
  if (mode == SWEEPS) {
    const Sweep &s = out().sweep[pick];
    line(36, s.name, ui::OK);
    bigFreq(s.from, ui::FG);
    snprintf(b, sizeof b, "%u to %u Hz in %u ms", s.from, s.to, s.ms); line(120, b, ui::LIGHT_ORANGE);
    ui::status("Turn: choose  Push: play  Hold: next");
  } else if (mode == TONE) {
    line(36, found > 0 && toneHz == found ? "Resonance found here" : out().where, ui::OK);
    bigFreq(toneHz, editLevel ? ui::FG : ui::WARN);
    ui::status(editLevel ? "Turn: level  Push: frequency  Hold: next" : "Turn: frequency  Push: level  Hold: next");
  } else {
    if (running) { snprintf(b, sizeof b, "Pass %u of %u, going %s", pass + 1, PASSES, pass & 1 ? "down" : "up"); line(36, b, ui::OK); }
    else line(36, found > 0 ? "Resonance" : out().where, ui::OK);
    bigFreq(running ? freqNow() : found > 0 ? found : out().lo, found > 0 && !running ? ui::OK : ui::FG);
    results();
    ui::status(running ? "Push: loudest now  Turn: level" : found > 0 ? "Push: again  Hold: next" : "Turn: level  Push: start  Hold: next");
  }
  levelBar();
  ui::flushAll();
}

// ---------------------------------------------------------------- tests
void startPass() {
  play(pass & 1 ? out().hi : out().lo);
  glide(pass & 1 ? out().lo : out().hi, PASS_MS);
  startMs = millis();
}

void setMode(Mode m) {
  stop(); running = false;
  mode = m;
  if (m == TONE) { editLevel = false; if (found > 0) toneHz = found; play(toneHz); }
  draw();
}

}  // namespace

void enter() { mode = CHOOSE; output = 0; running = false; draw(); }

void loop() {
  if (!running) return;
  const uint32_t now = millis(), t = now - startMs;
  if (mode == SWEEPS) {
    if (t + FADE_MS >= out().sweep[pick].ms) { stop(); running = false; bigFreq(out().sweep[pick].to, ui::FG); return; }
  } else if (t >= PASS_MS) {
    if (++pass < PASSES) { startPass(); draw(); return; }
    stop(); running = false;
    const float up = middle(0), down = middle(1);
    found = up > 0 && down > 0 ? roundf(sqrtf(up * down)) : 0;
    draw();
    if (!found) ui::status("Push once going up, once down", ui::WARN);
    return;
  }
  if (now - drawMs >= 60) { drawMs = now; bigFreq(freqNow(), ui::FG); }
}

void input(board::Event e) {
  const int dir = e.clicks > 0 ? 1 : -1;
  if (mode == CHOOSE) {
    if (e.type == board::EV_TURN) { output = (output + dir + N_OUTPUTS) % N_OUTPUTS; draw(); }
    if (e.type == board::EV_PRESS) {
      pick = 0; toneHz = out().tone; found = 0;
      for (float &m : mark) m = 0;
      open(); setMode(SWEEPS);
    }
    return;
  }
  if (e.type == board::EV_LONG) { setMode(mode == RESONANCE ? SWEEPS : (Mode)(mode + 1)); return; }
  if (mode == SWEEPS) {
    if (e.type == board::EV_TURN) { stop(); running = false; pick = (pick + dir + N_SWEEPS) % N_SWEEPS; draw(); }
    if (e.type == board::EV_PRESS) {
      const Sweep &s = out().sweep[pick];
      play(s.from); glide(s.to, s.ms);
      startMs = millis(); running = true;
    }
  } else if (mode == TONE) {
    if (e.type == board::EV_PRESS) { editLevel = !editLevel; draw(); }
    if (e.type == board::EV_TURN) {
      if (editLevel) { setLevel(level + e.clicks); levelBar(); }
      else {                                           // about 0.5 % a click, more when spun
        float hz = roundf(toneHz * powf(1.005f, e.delta));
        if (hz == toneHz) hz += dir;
        toneHz = constrain(hz, (float)out().lo, (float)out().hi);
        play(toneHz); bigFreq(toneHz, ui::WARN);
        line(36, out().where, ui::OK);
      }
    }
  } else {
    if (e.type == board::EV_PRESS) {
      if (running) { mark[pass] = freqNow(); results(); }
      else {
        for (float &m : mark) m = 0;
        found = 0; pass = 0; running = true;
        startPass(); draw();
      }
    }
    if (e.type == board::EV_TURN) { setLevel(level + e.clicks); levelBar(); }
  }
}

bool back() {
  if (mode == CHOOSE) return false;
  close(); running = false; mode = CHOOSE; draw();
  return true;
}

void leave() { if (mode != CHOOSE) close(); mode = CHOOSE; running = false; }

}  // namespace audio_test
