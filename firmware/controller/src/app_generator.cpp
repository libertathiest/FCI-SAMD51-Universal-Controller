// Generator: one tuning-fork tone at a time on the audio output J2, sine wave.
//
// The knob push steps through three stages (like the earlier FCI boxes):
//   1. FORK    turn: choose the tuning fork              push: output ON
//   2. ON      turn: change fork while it plays          push: volume
//   3. VOLUME  turn: volume (TPL0401, shown in %)         push: output OFF, back to FORK
// Panel button: back to the products (the output ramps out first).
// The forks are the nine Solfeggio frequencies in gen_titles.h.  The last fork is remembered; the volume is NOT: every start
// begins at START_PCT (2 %) so a unit can never come up loud.
// The engine (gen_engine.*) can also do square and triangle waves and any frequency 0.1..5000 Hz; the screen does not offer them yet.
#include "app.h"
#include "ui.h"
#include "gen_engine.h"
#include "gen_titles.h"
#include <Wire.h>
#include <math.h>
#include <string.h>

namespace {

enum Stage : uint8_t { ST_FORK, ST_ON, ST_VOLUME };

Stage stage = ST_FORK;
constexpr int START_PCT = 2;                        // volume at every start, in percent (quiet: the output is loud)
constexpr uint8_t START_LEVEL = (START_PCT * 127 + 50) / 100;   // 3 of 127 at 2 %
uint8_t fork = 4, level = START_LEVEL;              // fork index into TITLES, TPL0401 level 0..127
bool lastRunning = false;

constexpr int16_t BAR_X = 40, BAR_Y = 156, BAR_W = 240, BAR_H = 16;

void applyLevel() {                                 // TPL0401 at 0x2E
  Wire.beginTransmission(0x2E); Wire.write(0x00); Wire.write(level);
  Wire.endTransmission();
}

void applyFork() { gen::setFreq(gen::TITLES[fork].hz); }

void save() {
  board::Settings &s = board::settings();
  s.genWave = gen::SINE; s.genTitle = fork;             // (the volume is deliberately not saved)
  s.genFreq = gen::TITLES[fork].hz;
  board::saveSettings();
}

void draw() {
  lastRunning = gen::running();
  board::led(lastRunning ? board::col::GREEN : board::col::RED);   // audio out: green playing, red silent
  ui::header("Generator", lastRunning ? "ON" : "OFF", lastRunning ? ui::OK : ui::DIM);

  // the fork, large
  char b[24];
  uint16_t col = lastRunning ? ui::OK : ui::FG;
  snprintf(b, sizeof b, "%.0f Hz", gen::TITLES[fork].hz);
  ui::put(ui::FNT_HUGE, 0, 30, ui::W, 50, b, stage == ST_VOLUME ? ui::DIM : col, ui::AL_CENTER, ui::BG);
  ui::put(ui::FNT_TEXT, 0, 78, ui::W, 22, gen::TITLES[fork].name, ui::DIM, ui::AL_CENTER, ui::BG);   // the fork's name, light font
  snprintf(b, sizeof b, "fork %u of %u   sine", fork + 1, (unsigned)gen::N_TITLES);
  ui::tft.fillRect(0, 100, ui::W, 12, ui::BG);
  ui::label((ui::W - (int16_t)strlen(b) * 6) / 2, 102, b, 1, ui::DIM);

  // one dot per fork, the chosen one filled
  const int16_t n = gen::N_TITLES, gap = 26, x0 = ui::W / 2 - (n - 1) * gap / 2, y = 124;
  ui::tft.fillRect(0, y - 8, ui::W, 16, ui::BG);
  for (int i = 0; i < n; i++) {
    if (i == fork) ui::tft.fillCircle(x0 + i * gap, y, 7, col);
    else           ui::tft.drawCircle(x0 + i * gap, y, 5, ui::DIM);
  }

  // volume bar
  int pct = (level * 100 + 63) / 127;
  ui::tft.fillRect(BAR_X - 2, BAR_Y - 2, BAR_W + 4, BAR_H + 4, stage == ST_VOLUME ? ui::WARN : ui::PANEL);
  ui::tft.fillRect(BAR_X, BAR_Y, BAR_W, BAR_H, ui::BG);
  ui::tft.fillRect(BAR_X, BAR_Y, BAR_W * level / 127, BAR_H, stage == ST_VOLUME ? ui::WARN : ui::ACCENT);
  snprintf(b, sizeof b, "Volume %d %%", pct);
  ui::put(ui::FNT_TEXTB, 0, 176, ui::W, 24, b, stage == ST_VOLUME ? ui::WARN : ui::DIM, ui::AL_CENTER, ui::BG);

  static const char *const HINT[] = { "Turn: choose fork    Push: start",
                                      "Turn: change fork    Push: volume",
                                      "Turn: volume    Push: stop" };
  ui::status(HINT[stage]);
}

void enter() {
  board::Settings &s = board::settings();
  fork = s.genTitle < gen::N_TITLES ? s.genTitle : 4;
  level = START_LEVEL;                               // quiet, whatever the last session ended on
  stage = ST_FORK;
  gen::begin();
  gen::setWave(gen::SINE);
  applyFork();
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
  if (e.type == board::EV_PRESS) {
    board::beep(1500, 30);
    if (stage == ST_FORK)        { level = START_LEVEL; applyLevel(); gen::start(); stage = ST_ON; }   // every start at START_PCT
    else if (stage == ST_ON)     { stage = ST_VOLUME; }
    else                         { gen::stop(); stage = ST_FORK; save(); }
    draw();
    return;
  }
  if (stage == ST_VOLUME) {
    if (e.type == board::EV_FINE) {                 // every click counts
      int l = constrain((int)level + e.delta, 0, 127);
      if (l != level) { level = (uint8_t)l; applyLevel(); draw(); }
    }
    return;
  }
  if (e.type == board::EV_TURN) {                   // FORK and ON: choose the fork (live while it plays)
    int n = (int)gen::N_TITLES;
    fork = (uint8_t)(((fork + (e.clicks > 0 ? 1 : -1)) % n + n) % n);
    applyFork();
    board::beep(2400, 3);
    draw();
  }
}

}  // namespace

const App appGenerator = { "Generator", enter, leave, run, input, nullptr };   // the panel button always goes back to the products
