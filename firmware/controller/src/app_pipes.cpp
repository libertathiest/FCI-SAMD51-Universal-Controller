// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Pipe Run: steer a slug of flow through a pipe network and open every valve before the line pressure is gone.
// Knob = turn the arrow (it takes that way at the next junction), push = turn back / start, panel button = product menu.
// Pipes that flash are about to burst; running through a burst costs pressure.  Every network is new and has no dead
// islands.  Reads and writes no instrument, and saves nothing.  (2026-12-30)
#include "app.h"
#include "ui.h"
#include <stdlib.h>

namespace {
constexpr int NX = 8, NY = 5, NN = NX * NY, N_BURST = 4;
constexpr int16_t X0 = 20, Y0 = 43, DX = 40, DY = 34, HALF = 9, R = 7;    // junction grid, half pipe width, slug radius
constexpr int16_t BAR_Y = 193, BAR_H = 9;
constexpr uint16_t WALL = 0x7BEF, INSIDE = 0x0147, SLUG = 0x05FF;
constexpr int8_t VX[4] = { 0, 1, 0, -1 }, VY[4] = { -1, 0, 1, 0 };          // up, right, down, left
enum State : uint8_t { READY, RUN, OVER };
struct Burst { int8_t node, dir; uint32_t since; bool hit; };               // node < 0 = none

State st;
uint8_t open_[NN];                                       // bit d = a pipe leaves this junction in direction d
uint8_t valve[NN];                                       // 0 none, 1 closed, 2 open
Burst burst[N_BURST];
int node, level, left, score;
uint8_t dir, want;                                       // travelling, and where the arrow points
bool moving;
float along, press;                                      // px from the junction, line pressure 0..100
int16_t ox, oy;
uint32_t last, nextBurst, since;

int next(int n, int d) { return n + VX[d] + VY[d] * NX; }
bool inside(int n, int d) { int x = n % NX + VX[d], y = n / NX + VY[d]; return x >= 0 && x < NX && y >= 0 && y < NY; }
int16_t nx(int n) { return X0 + (n % NX) * DX; }
int16_t ny(int n) { return Y0 + (n / NX) * DY; }
int16_t len(int d) { return d & 1 ? DX : DY; }

void say() {
  char b[48];
  if (st == READY) snprintf(b, sizeof b, "Level %d: push to start", level);
  else if (st == OVER) snprintf(b, sizeof b, "No pressure.  %d valves.  Push = again", score);
  else snprintf(b, sizeof b, "Push = turn back   To open: %d", left);
  ui::tft.fillRect(0, BAR_Y + BAR_H + 2, ui::W, ui::INFO_Y - BAR_Y - BAR_H - 2, ui::BG);
  ui::status(b, st == OVER ? ui::WARN : ui::STATUS_COL);
  ui::info();
}

void join(int n, int d) { open_[n] |= 1 << d; open_[next(n, d)] |= 1 << (d ^ 2); }

// A random tree reaches every junction, then extra pipes make loops and leave no junction with a single pipe.
void network() {
  for (int i = 0; i < NN; i++) open_[i] = valve[i] = 0;
  uint8_t stack[NN]; int sp = 0; bool seen[NN] = {};
  stack[sp++] = 0; seen[0] = true;
  while (sp) {
    int n = stack[sp - 1], d = rand() & 3, k = 0;
    for (; k < 4; k++, d = (d + 1) & 3) if (inside(n, d) && !seen[next(n, d)]) break;
    if (k == 4) { sp--; continue; }
    join(n, d); seen[next(n, d)] = true; stack[sp++] = next(n, d);
  }
  for (int n = 0; n < NN; n++) {
    int d = rand() & 3;
    for (int k = 0; k < 4 && !(open_[n] & (open_[n] - 1)); k++, d = (d + 1) & 3) if (inside(n, d) && !(open_[n] >> d & 1)) join(n, d);
  }
  left = level + 3 > 9 ? 9 : level + 3;
  for (int k = 0; k < left;) { int n = rand() % NN; if (n != node && !valve[n]) { valve[n] = 1; k++; } }
  for (Burst &b : burst) b.node = -1;
}

void drawValve(int n) { if (valve[n]) ui::tft.fillCircle(nx(n), ny(n), 5, valve[n] == 1 ? ui::WARN : ui::OK); }

void drawNetwork() {
  ui::tft.fillRect(0, ui::HEADER_H, ui::W, BAR_Y - ui::HEADER_H, ui::BG);
  for (int pass = 0; pass < 2; pass++) for (int n = 0; n < NN; n++) {       // walls first, then the insides over them
    int16_t h = pass ? HALF - 1 : HALF; uint16_t c = pass ? INSIDE : WALL;
    ui::tft.fillRect(nx(n) - h, ny(n) - h, 2 * h + 1, 2 * h + 1, c);
    if (open_[n] & 2) ui::tft.fillRect(nx(n), ny(n) - h, DX, 2 * h + 1, c);
    if (open_[n] & 4) ui::tft.fillRect(nx(n) - h, ny(n), 2 * h + 1, DY, c);
  }
  for (int n = 0; n < NN; n++) drawValve(n);
  ui::tft.drawRect(9, BAR_Y - 1, 302, BAR_H + 2, WALL);
}

void drawBar() {
  int16_t w = (int16_t)(press * 3.0f + 0.5f);
  ui::tft.fillRect(10, BAR_Y, w, BAR_H, press > 40 ? ui::OK : press > 20 ? ui::WARN : ui::BAD);
  ui::tft.fillRect(10 + w, BAR_Y, 300 - w, BAR_H, ui::BG);
}

void burstBox(const Burst &b, uint16_t c, bool cross) {
  int16_t x = nx(b.node) + VX[b.dir] * DX / 2, y = ny(b.node) + VY[b.dir] * DY / 2;
  if (!cross) { ui::tft.fillRect(x - 5, y - 5, 11, 11, c); return; }
  for (int8_t k = -1; k <= 1; k++) { ui::tft.drawLine(x - 5, y - 4 + k, x + 5, y + 4 + k, c); ui::tft.drawLine(x - 5, y + 4 + k, x + 5, y - 4 + k, c); }
}

void drawSlug() {
  int16_t x = nx(node) + (int16_t)(VX[dir] * along), y = ny(node) + (int16_t)(VY[dir] * along);
  if (x != ox || y != oy) ui::tft.fillRect(ox - R, oy - R, 2 * R + 1, 2 * R + 1, INSIDE);
  drawValve(node); drawValve(next(node, dir) >= 0 && inside(node, dir) ? next(node, dir) : node);
  for (const Burst &b : burst) if (b.node >= 0) {
    uint32_t t = millis() - b.since;
    if (t < 1500) burstBox(b, (t / 150) & 1 ? ui::WARN : INSIDE, true); else burstBox(b, ui::BAD, true);
  }
  ui::tft.fillCircle(x, y, R, SLUG);
  int16_t tx = x + VX[want] * 5, ty = y + VY[want] * 5, px = VY[want] * 4, py = VX[want] * 4;   // the arrow
  ui::tft.fillTriangle(tx, ty, x - VX[want] * 2 + px, y - VY[want] * 2 + py, x - VX[want] * 2 - px, y - VY[want] * 2 - py, ui::FG);
  ox = x; oy = y;
}

void startLevel() {
  st = READY; since = millis(); moving = false; along = 0; press = 100;
  network(); dir = 0; while (!(open_[node] >> dir & 1)) dir++;
  want = dir; ox = nx(node); oy = ny(node);
  char b[12]; snprintf(b, sizeof b, "LEVEL %d", level);
  ui::header("Pipe Run", b, ui::DIM);
  drawNetwork(); drawBar(); drawSlug(); say();
}
void newGame() { level = 1; score = 0; node = NN / 2; startLevel(); }

void arrive() {
  if (valve[node] == 1) {
    valve[node] = 2; left--; score++; press = press + 14 > 100 ? 100 : press + 14;
    board::beep(900, 40); board::flash(board::col::GREEN, 120);
    if (!left) { level++; board::beep2(660, 990, 120, 30); startLevel(); return; }
    say();
  }
}

// At a junction: the arrow's way if there is a pipe, else straight on, else wait there for the knob.
void choose() {
  if (open_[node] >> want & 1) dir = want;
  else if (!(open_[node] >> dir & 1)) { moving = false; return; }
  moving = true;
}

void bursts(uint32_t now) {
  for (Burst &b : burst) if (b.node >= 0) {
    uint32_t t = now - b.since;
    if (t > 6000) { burstBox(b, INSIDE, false); b.node = -1; continue; }
    if (t < 1500 || b.hit || !moving) continue;
    bool same = (node == b.node && dir == b.dir) || (next(node, dir) == b.node && dir == (b.dir ^ 2));
    if (same && along > len(dir) / 2 - 8 && along < len(dir) / 2 + 8) { b.hit = true; press -= 15; board::beep(180, 120); board::flash(board::col::RED, 200); }
  }
  if ((int32_t)(now - nextBurst) < 0) return;
  nextBurst = now + (level > 6 ? 1500 : 3300 - level * 300);
  int n = rand() % NN, d = 1 + (rand() & 1);              // each pipe is known by its right or down end
  if (!(open_[n] >> d & 1) || n == node || next(n, d) == node) return;
  for (const Burst &b : burst) if (b.node == n && b.dir == d) return;
  for (Burst &b : burst) if (b.node < 0) { b = { (int8_t)n, (int8_t)d, now, false }; return; }
}

void enter() { srand(micros()); last = millis(); newGame(); }
void leave() { board::led(board::col::OFF); }

void run() {
  uint32_t now = millis(), dt = now - last;
  if (dt < 16) return;
  last = now; if (dt > 40) dt = 40;
  if (st == RUN) {
    bursts(now);
    press -= dt * (0.0026f + 0.0005f * level);
    if (!moving) choose();
    if (moving) {
      along += dt * (0.085f + 0.006f * (level > 10 ? 10 : level));
      if (along >= len(dir)) { along -= len(dir); node = next(node, dir); arrive(); if (st != RUN) return; choose(); if (!moving) along = 0; }
    }
    if (press <= 0) { press = 0; st = OVER; since = now; board::beep2(330, 220, 160, 40); say(); }
    drawBar();
  }
  drawSlug();
}

void input(board::Event e) {
  if (e.type == board::EV_TURN && st != OVER) {
    want = (want + (e.clicks > 0 ? 1 : 3)) & 3;           // one step however fast the knob goes
  } else if (e.type == board::EV_PRESS) {
    if (st == READY) { if ((uint32_t)(millis() - since) > 300) { st = RUN; last = millis(); nextBurst = last + 3000; say(); } }
    else if (st == OVER) { if ((uint32_t)(millis() - since) > 600) newGame(); }
    else if (moving) { node = next(node, dir); along = len(dir) - along; dir ^= 2; want = dir; }
  }
}
}  // namespace

const App appPipes = { "Pipe Run", enter, leave, run, input, nullptr };
