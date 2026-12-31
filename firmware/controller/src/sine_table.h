// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// One sine cycle, 1024 steps plus a wrap point, +/- 32767.  In flash (2 KB of RAM saved); used by gen_engine (and speaker on rev B).
#pragma once
#include <stdint.h>

static_assert(sizeof(int16_t) == 2, "table width");
extern const int16_t SINE_TABLE[1025];
