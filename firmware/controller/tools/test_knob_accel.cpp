// Host test for src/knob_accel.h:   c++ -std=c++11 -Wall -Isrc tools/test_knob_accel.cpp -o /tmp/test_knob && /tmp/test_knob
#include "knob_accel.h"
#include <stdio.h>
static int fails = 0;
#define CHECK(c, ...) do { bool ok_ = (c); printf("%s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

int main() {
  // 1. slow clicks, one every 500 ms, each processed on time: one click each, speed ~2/s, no boost
  { KnobAccel k(2); k.reset(0, 0); int32_t raw = 0; bool ok = true; int maxRate = 0, maxAccel = 0;
    for (int i = 1; i <= 10; i++) { raw += 2; KnobTurn t; if (!k.update(raw, 500 * i, t) || t.clicks != 1) ok = false; if (t.rate > maxRate) maxRate = t.rate; if (t.accel > maxAccel) maxAccel = t.accel; }
    CHECK(ok && maxRate <= 3 && maxAccel == 1, "10 slow clicks: 1 click each, top speed %d/s, top boost %d", maxRate, maxAccel); }

  // 2. slow clicks, but the loop stalls 15 ms every time and two clicks (500 ms apart) get processed together at the end of a stall
  { KnobAccel k(2); k.reset(0, 0); int32_t total = 0; int maxAccel = 0; int maxRate = 0;
    uint32_t now = 0; int32_t raw = 0;
    for (int i = 0; i < 6; i++) { raw += 4; now += 1000; KnobTurn t; if (k.update(raw, now, t)) { total += t.clicks; if (t.accel > maxAccel) maxAccel = t.accel; if (t.rate > maxRate) maxRate = t.rate; } }
    CHECK(total == 12 && maxAccel == 1, "slow clicks processed two at a time: %d clicks counted (12 expected), boost %d, speed %d/s", (int)total, maxAccel, maxRate); }

  // 3. the old bug: a slow knob, but several detents are processed in one pass right after a stall
  { KnobAccel k(2); k.reset(0, 0); KnobTurn t;
    bool got = k.update(6, 900, t);                     // 3 detents found 900 ms after the last look
    CHECK(got && t.clicks == 3 && t.rate <= 4 && t.accel == 1, "3 detents after 900 ms: %d clicks, %d/s, boost %d (old code gave the fastest tier)", t.clicks, t.rate, t.accel); }

  // 4. fast spin: a detent every 20 ms (50/s) for a while -> boost climbs
  { KnobAccel k(2); k.reset(0, 0); int32_t raw = 0; KnobTurn t; int last = 0;
    for (int i = 1; i <= 25; i++) { raw += 2; if (k.update(raw, 20 * i, t)) last = t.accel; }
    CHECK(last == 8 && t.rate >= 40, "steady 50 detents/s: boost %d, speed %d/s", last, t.rate); }

  // 5. medium spin ~15/s settles on boost 2 and does not flip between tiers
  { KnobAccel k(2); k.reset(0, 0); int32_t raw = 0; KnobTurn t; int flips = 0, prev = 0, last = 0;
    for (int i = 1; i <= 30; i++) { raw += 2; uint32_t now = 67 * i + ((i % 3) ? 0 : 6);        // ~15/s with timing jitter
      if (k.update(raw, now, t)) { if (i > 8 && prev && prev != t.accel) flips++; prev = t.accel; last = t.accel; } }
    CHECK(last == 2 && flips <= 1, "~15 detents/s with jitter: boost %d, tier changes %d", last, flips); }

  // 6. direction reversal and the quarter-step remainder
  { KnobAccel k(2); k.reset(0, 0); KnobTurn t;
    bool a = k.update(3, 100, t);   CHECK(a && t.clicks == 1, "3 quarters -> 1 detent (remainder kept)");
    bool b = k.update(4, 600, t);   CHECK(b && t.clicks == 1, "next quarter completes the second detent");
    bool c = k.update(0, 1200, t);  CHECK(c && t.clicks == -2, "reversal of 4 quarters -> -2 detents (got %d)", t.clicks); }

  // 7. after a pause the first click is slow again
  { KnobAccel k(2); k.reset(0, 0); int32_t raw = 0; KnobTurn t;
    for (int i = 1; i <= 20; i++) { raw += 2; k.update(raw, 20 * i, t); }
    raw += 2; k.update(raw, 2000, t);
    CHECK(t.accel == 1 && t.rate <= 3, "first click after a 1.6 s pause: boost %d, %d/s", t.accel, t.rate); }

  printf("\n%d failure(s)\n", fails);
  return fails ? 1 : 0;
}
