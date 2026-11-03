// Generator: one tuning-fork tone at a time on the audio output J2, sine wave.
//
// Panel button: latched output ON/OFF; never opens the product menu.
// Knob short press: toggle frequency/volume; long press: toggle continuous tuning/fixed presets. Neither changes output state.
// Generator owns all controls, including the product-select button chord.
// The fork presets are listed in gen_titles.h.  The last fork is remembered; the volume is NOT: every start
// begins at the existing quiet physical level, now displayed as 12% of the speaker range.
// The engine (gen_engine.*) can also do square and triangle waves and any frequency 0.1..5000 Hz; the screen does not offer them yet.
#include "app.h"
#include "ui.h"
#include "gen_engine.h"
#include "gen_titles.h"
#include "gen_volume.h"
#include <Wire.h>
#include <math.h>
#include <string.h>

namespace {

enum Stage : uint8_t { ST_FORK, ST_VOLUME, ST_TUNE };

Stage stage = ST_FORK;
constexpr uint8_t START_LEVEL = genvolume::START_LEVEL;
uint8_t fork = 4, level = START_LEVEL; // limited to the current speaker profile
bool lastRunning = false, customFrequency = false;
float frequencyHz = 528.0f;


void applyLevel() {                                 // TPL0401 at 0x2E
  level = genvolume::clamp(level);
  Wire.beginTransmission(0x2E); Wire.write(0x00); Wire.write(level);
  Wire.endTransmission();
}

void applyFork() {
  customFrequency = false; frequencyHz = gen::TITLES[fork].hz; gen::setFreq(frequencyHz);
}

void save() {
  board::Settings &s = board::settings();
  s.genWave = gen::SINE; s.genTitle = customFrequency ? 255 : fork;             // (the volume is deliberately not saved)
  s.genFreq = frequencyHz;
  board::saveSettings();
}

constexpr uint16_t rgb(unsigned r, unsigned g, unsigned b) {
  return ((r & 248) << 8) | ((g & 252) << 3) | (b >> 3);
}
constexpr uint16_t INK = rgb(12, 16, 32), CARD = rgb(24, 31, 52), GOLD = rgb(255, 211, 100);
constexpr uint16_t FORK_COLORS[] = {
  rgb(255,169,111), rgb(255,202,105), rgb(255,127,143), rgb(255,168,91),
  rgb(104,235,183), rgb(98,215,224), rgb(126,182,255), rgb(186,158,255),
  rgb(239,171,244), rgb(139,225,225)
};

void draw() {
  lastRunning = gen::running();
  board::led(lastRunning ? board::col::GREEN : board::col::RED);
  const uint16_t accent = customFrequency || stage == ST_TUNE ? rgb(155,190,255) : FORK_COLORS[fork];
  ui::tft.fillRect(0, 0, ui::W, ui::STATUS_Y, INK);
  ui::put(ui::FNT_BOLD, 10, 0, 200, 27, "Generator", ui::FG, ui::AL_LEFT, INK);
  const uint16_t stateColor = lastRunning ? rgb(104,235,183) : rgb(172,184,204);
  ui::tft.fillRoundRect(226, 3, 85, 21, 6, lastRunning ? rgb(20,65,53) : CARD);
  ui::put(ui::FNT_TEXTB, 227, 3, 83, 21, lastRunning ? "Playing" : "Off", stateColor, ui::AL_CENTER);

  // Preset color identifies the tone; gold identifies the control being edited.
  ui::tft.fillRoundRect(6, 31, 308, 94, 10, CARD);
  ui::tft.drawRoundRect(6, 31, 308, 94, 10, stage == ST_VOLUME ? CARD : GOLD);
  ui::tft.fillRoundRect(12, 44, 4, 64, 2, accent);
  char b[64];
  snprintf(b, sizeof b, customFrequency || stage == ST_TUNE ? "%.1f Hertz" : "%.0f Hertz", frequencyHz);
  ui::put(ui::FNT_BIG, 22, 34, 278, 43, b, ui::FG, ui::AL_CENTER);
  ui::put(ui::FNT_TEXTB, 20, 77, 280, 23,
    stage == ST_TUNE ? "Continuous tuning" : customFrequency ? "Custom frequency" : gen::TITLES[fork].name,
    accent, ui::AL_CENTER);
  if (stage == ST_TUNE) snprintf(b, sizeof b, "Slow: fine  Fast: coarse");
  else if (customFrequency) snprintf(b, sizeof b, "Custom sine wave");
  else snprintf(b, sizeof b, "Tuning fork %u of %u", fork + 1, (unsigned)gen::N_TITLES);
  ui::put(ui::FNT_TEXT, 20, 100, 280, 23, b, rgb(195,204,222), ui::AL_CENTER);

  const int n = gen::N_TITLES, gap = 26, x0 = ui::W / 2 - (n - 1) * gap / 2;
  for (int i = 0; i < n; ++i) {
    ui::tft.fillCircle(x0 + i * gap, 137, i == fork && !customFrequency ? 5 : 3, FORK_COLORS[i]);
    if (i == fork && !customFrequency) ui::tft.drawCircle(x0 + i * gap, 137, 8, ui::FG);
  }

  ui::tft.fillRoundRect(6, 151, 308, 49, 8, CARD);
  if (stage == ST_VOLUME) ui::tft.drawRoundRect(6, 151, 308, 49, 8, GOLD);
  ui::put(ui::FNT_TEXTB, 18, 153, 175, 24, "Volume", stage == ST_VOLUME ? GOLD : ui::FG);
  snprintf(b, sizeof b, "%d %%", genvolume::percent(level));
  ui::put(ui::FNT_TEXTB, 218, 153, 82, 24, b, stage == ST_VOLUME ? GOLD : ui::FG, ui::AL_RIGHT);
  ui::tft.fillRoundRect(18, 182, 284, 8, 3, INK);
  const int width = 284 * level / genvolume::MAX_LEVEL;
  if (width) ui::tft.fillRect(18, 182, width, 8, stage == ST_VOLUME ? GOLD : accent);
  ui::status(stage == ST_VOLUME ? "Knob: volume  Panel: on/off" : stage == ST_TUNE ? "Knob: frequency  Panel: on/off" : "Knob: presets  Panel: on/off", rgb(195,204,222));
}

void enter() {
  board::Settings &s = board::settings();
  fork = s.genTitle < gen::N_TITLES ? s.genTitle : 4;
  level = START_LEVEL;                               // quiet, whatever the last session ended on
  stage = ST_FORK;
  gen::begin();
  gen::setWave(gen::SINE);
  if (s.genTitle == 255 && isfinite(s.genFreq) && s.genFreq >= gen::MIN_HZ && s.genFreq <= gen::MAX_HZ) {
    customFrequency = true; frequencyHz = s.genFreq; gen::setFreq(frequencyHz);
  } else applyFork();
  applyLevel();
  draw();
}

void leave() {
  board::led(board::col::OFF);
  gen::shutdown();
  save();
}

void run() {
  if (gen::running() != lastRunning) draw();
}

void input(board::Event e) {
  if (e.type == board::EV_PANEL) {
    if (gen::running()) { gen::stop(); save(); }
    else { level = START_LEVEL; applyLevel(); gen::start(); }
    draw();
    return;
  }
  if (e.type == board::EV_PRESS || e.type == board::EV_LONG) {
    if (e.type == board::EV_LONG)
      stage = (stage == ST_TUNE || (stage == ST_VOLUME && customFrequency)) ? ST_FORK : ST_TUNE;
    else stage = stage == ST_VOLUME ? ST_FORK : ST_VOLUME;
    if (stage == ST_FORK) applyFork();
    draw();
    return;
  }
  if (stage == ST_TUNE) {
    if (e.type == board::EV_FINE && e.delta) {
      // Board delta already includes its 1/2/4/8 speed multiplier.
      float unit = e.rate > 20 ? 10.0f : e.rate > 10 ? 1.0f : 0.1f;
      frequencyHz = constrain(roundf((frequencyHz + e.delta * unit) * 10.0f) / 10.0f, gen::MIN_HZ, gen::MAX_HZ);
      customFrequency = true;
      gen::setFreq(frequencyHz); draw();
    }
    return;
  }
  if (stage == ST_VOLUME) {
    if (e.type == board::EV_FINE) {                 // every click counts
      int l = genvolume::clamp((int)level + e.delta);
      if (l != level) { level = (uint8_t)l; applyLevel(); draw(); }
    }
    return;
  }
  if (e.type == board::EV_TURN) {                   // Choose the fork without changing output state
    int n = (int)gen::N_TITLES;
    fork = (uint8_t)(((fork + (e.clicks > 0 ? 1 : -1)) % n + n) % n);
    applyFork();
    board::beep(2400, 3);
    draw();
  }
}

}  // namespace

const App appGenerator = { "Generator", enter, leave, run, input, []() { return false; } };   // panel belongs to the generator
