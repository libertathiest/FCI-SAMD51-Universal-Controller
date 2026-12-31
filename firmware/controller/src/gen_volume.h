// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#pragma once
#include <stdint.h>
namespace genvolume {
// Current 8 W speaker: user-selected ceiling, not a measured power rating.
// 25/127 was displayed as 20% on the original full-range control.
constexpr uint8_t SPEAKER_8W_MAX = 25;
constexpr uint8_t MAX_LEVEL = SPEAKER_8W_MAX;
constexpr uint8_t START_LEVEL = 3; // preserve the previous physical startup level
inline uint8_t clamp(int value) { return value < 0 ? 0 : value > MAX_LEVEL ? MAX_LEVEL : value; }
inline int percent(uint8_t value) { return (clamp(value) * 100 + MAX_LEVEL / 2) / MAX_LEVEL; }
}
