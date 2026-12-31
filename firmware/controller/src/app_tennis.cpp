// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Tennis: a small bat-and-ball game for the wait while a meter warms up.  The knob is the left paddle, the unit plays
// the right one.  Push = serve / pause / new game, panel button = product menu.  First to 11.  Reads and writes no
// instrument, and saves nothing.  (2026-12-30)
#include "app.h"
#include "ui.h"
#include <math.h>
#include <stdlib.h>

namespace {
constexpr int16_t TOP = 28, BOT = 204;                  // court: between the header and the status line
constexpr int16_t PW = 5, PH = 34, XL = 10, XR = ui::W - 10 - PW, BS = 6, NET = ui::W / 2 - 1;
constexpr int WIN = 11;
constexpr float START = 150.0f, FASTEST = 330.0f, CPU_SPEED = 118.0f;   // px / s
enum State : uint8_t { SERVE, PLAY, PAUSED, OVER };

State st;
bool mine;                                              // whose serve
uint8_t me, cpu;
float bx, by, vx, vy, speed, yl, yr, aim;
int16_t obx, oby, oyl, oyr;                             // what is on the screen
uint32_t last, since;

float limit(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
float spread(float r) { return ((float)rand() / (float)RAND_MAX * 2 - 1) * r; }

void say() {
  ui::tft.fillRect(0, BOT + 1, ui::W, ui::INFO_Y - BOT - 1, ui::BG);    // tall and hanging letters reach past the status line
  ui::status(st == OVER ? (me > cpu ? "You win!  Push = new game" : "The unit wins.  Push = new game")
             : st == PAUSED ? "Paused.  Push = play" : st == SERVE ? (mine ? "Your serve: push the knob" : "Unit serves")
             : "Knob = paddle   Push = pause", st == OVER ? (me > cpu ? ui::OK : ui::WARN) : ui::STATUS_COL);
  ui::info();
}

void scores(bool wipe) {
  char b[6];
  snprintf(b, sizeof b, "%u", me);  ui::put(ui::FNT_BIG, NET - 66, TOP + 4, 50, 32, b, ui::DIM, ui::AL_CENTER, wipe ? (int32_t)ui::BG : -1);
  snprintf(b, sizeof b, "%u", cpu); ui::put(ui::FNT_BIG, NET + 18, TOP + 4, 50, 32, b, ui::DIM, ui::AL_CENTER, wipe ? (int32_t)ui::BG : -1);
}

void paddle(int16_t x, int16_t &old, float y, uint16_t c) {
  int16_t n = (int16_t)lroundf(y);
  if (n != old) ui::tft.fillRect(x, old, PW, PH, ui::BG);
  ui::tft.fillRect(x, n, PW, PH, c);
  old = n;
}

void draw() {
  ui::tft.fillRect(obx, oby, BS, BS, ui::BG);
  for (int16_t y = TOP + 3; y < BOT - 6; y += 12) ui::tft.fillRect(NET, y, 2, 6, ui::DIM);
  scores(false);
  paddle(XL, oyl, yl, ui::OK);
  paddle(XR, oyr, yr, ui::WARN);
  obx = (int16_t)lroundf(limit(bx, 0, ui::W - BS)); oby = (int16_t)lroundf(by);
  ui::tft.fillRect(obx, oby, BS, BS, ui::FG);
}

void ready(bool myServe) { mine = myServe; st = SERVE; speed = START; since = millis(); aim = spread(12); say(); }

void serve() {
  vx = (mine ? 1 : -1) * speed * 0.9f; vy = spread(speed * 0.5f);
  st = PLAY; board::beep(480, 25); say();
}

void newGame() { me = cpu = 0; scores(true); ready(true); }

void point(bool toMe) {
  if (toMe) me++; else cpu++;
  board::flash(toMe ? board::col::GREEN : board::col::RED, 250);
  scores(true);
  if (me >= WIN || cpu >= WIN) { st = OVER; since = millis(); board::beep2(toMe ? 660 : 330, toMe ? 990 : 220, 160, 40); say(); }
  else { board::beep(toMe ? 880 : 220, 140); ready(!toMe); }      // the side that lost the point serves
}

// Ball meets a paddle: the further from the middle, the steeper it leaves; every hit is a little faster.
void hit(float py, int dir) {
  float off = limit((by + BS / 2.0f - (py + PH / 2.0f)) / (PH / 2.0f), -1, 1);
  speed = speed * 1.05f > FASTEST ? FASTEST : speed * 1.05f;
  float a = off * 0.95f;                                 // up to about 54 degrees
  vx = dir * speed * cosf(a); vy = speed * sinf(a);
  aim = spread(15);                                      // where on its paddle the unit will try to take the next one
  board::beep(480, 20);
}

void step(float dt) {
  // the unit follows the ball only while it is coming, and no faster than CPU_SPEED: it can be beaten
  float want = (st == PLAY && vx > 0) ? by + BS / 2.0f - PH / 2.0f + aim : (TOP + BOT - PH) / 2.0f;
  yr = limit(yr + limit(want - yr, -CPU_SPEED * dt, CPU_SPEED * dt), TOP, BOT - PH);
  if (st == SERVE) {
    bx = mine ? XL + PW + 2 : XR - BS - 2; by = (mine ? yl : yr) + PH / 2.0f - BS / 2.0f;
    if (!mine && (uint32_t)(millis() - since) > 900) serve();
    return;
  }
  float px = bx;
  bx += vx * dt; by += vy * dt;
  if (by < TOP) { by = 2 * TOP - by; vy = fabsf(vy); board::beep(240, 12); }
  else if (by > BOT - BS) { by = 2 * (BOT - BS) - by; vy = -fabsf(vy); board::beep(240, 12); }
  by = limit(by, TOP, BOT - BS);
  if (vx < 0 && px >= XL + PW && bx < XL + PW && by + BS > yl && by < yl + PH) { bx = XL + PW; hit(yl, 1); }
  else if (vx > 0 && px + BS <= XR && bx + BS > XR && by + BS > yr && by < yr + PH) { bx = XR - BS; hit(yr, -1); }
  if (bx < 0) point(false); else if (bx > ui::W - BS) point(true);
}

void enter() {
  srand(micros());
  ui::header("Tennis", "FIRST TO 11", ui::DIM);
  ui::tft.drawFastHLine(0, TOP - 1, ui::W, ui::DIM); ui::tft.drawFastHLine(0, BOT, ui::W, ui::DIM);
  yl = yr = (TOP + BOT - PH) / 2.0f; oyl = oyr = (int16_t)yl;
  bx = XL + PW + 2; by = yl + PH / 2.0f - BS / 2.0f; obx = (int16_t)bx; oby = (int16_t)by;
  last = millis();
  newGame(); draw();
}

void leave() { board::led(board::col::OFF); }

void run() {
  uint32_t now = millis(), d = now - last;
  if (d < 16) return;                                    // about 60 frames a second
  last = now;
  if (st == SERVE || st == PLAY) step((d > 40 ? 40 : d) / 1000.0f);
  draw();
}

void input(board::Event e) {
  if (e.type == board::EV_FINE) {
    if (st == PAUSED || st == OVER) return;
    yl = limit(yl + e.clicks * (e.rate > 12 ? 12.0f : 7.0f), TOP, BOT - PH);
  } else if (e.type == board::EV_PRESS) {
    if (st == SERVE) { if (mine) serve(); }
    else if (st == PLAY) { st = PAUSED; say(); }
    else if (st == PAUSED) { st = PLAY; last = millis(); say(); }
    else if ((uint32_t)(millis() - since) > 600) newGame();   // not by a push meant for the last ball
  }
}
}  // namespace

const App appTennis = { "Tennis", enter, leave, run, input, nullptr };
