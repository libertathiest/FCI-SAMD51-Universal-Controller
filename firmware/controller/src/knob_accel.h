// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Knob detents and turning speed, pure C++ (no Arduino calls) so it can be unit-tested on a PC.
//
// Input: the decoder's running quarter-step count and the time. Output per call: how many whole detents happened
// since the last call (signed), a smoothed speed in detents per second, and an acceleration multiplier.
// The speed is worked out from elapsed time and the number of detents, never from "how many arrived in this
// pass", so a main loop that stalls for a few milliseconds cannot turn a slow knob into a fast one.
#pragma once
#include <stdint.h>

struct KnobTurn {
  int16_t clicks;     // signed detents since the last call (exact: one per click)
  int16_t rate;       // smoothed detents per second
  int16_t accel;      // 1, 2, 4 or 8 per detent from the speed (for editors that want a gentle boost)
};

class KnobAccel {
 public:
  explicit KnobAccel(int quartersPerDetent = 4) : qpd_(quartersPerDetent) {}
  void reset(int32_t raw, uint32_t nowMs) { used_ = raw; last_ = nowMs; rate_ = 0; }

  // Returns true when at least one detent happened.
  bool update(int32_t raw, uint32_t nowMs, KnobTurn &out) {
    int32_t diff = raw - used_;
    int32_t k = diff / qpd_;                              // whole detents, truncated toward zero
    if (k == 0) return false;
    used_ += k * qpd_;
    int32_t cnt = k < 0 ? -k : k;
    uint32_t dt = nowMs - last_;
    last_ = nowMs;
    // instantaneous speed: detents over the time since the previous detent(s). A long pause means a slow start.
    float inst = dt ? 1000.0f * (float)cnt / (float)dt : 60.0f;
    if (inst > 80.0f) inst = 80.0f;
    rate_ = dt > 400 ? inst : 0.6f * rate_ + 0.4f * inst; // smoothed; reset after a pause
    out.clicks = (int16_t)(k < 0 ? -cnt : cnt);
    out.rate = (int16_t)(rate_ + 0.5f);
    out.accel = rate_ > 40.0f ? 8 : rate_ > 20.0f ? 4 : rate_ > 10.0f ? 2 : 1;
    return true;
  }

 private:
  int qpd_;
  int32_t used_ = 0;
  uint32_t last_ = 0;
  float rate_ = 0;
};
