// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Generator titles: nine Solfeggio tuning forks plus the 128 Hz preset.
// The saved choice is the row number, so keep the order stable once units are in the field; append new titles at the end.
#pragma once

namespace gen {

// Descriptive meditation-theme labels, not claims of medical effects.
struct Title { const char *name; float hz; };

constexpr Title TITLES[] = {
  { "Grounding", 174.0f },
  { "Renewal", 285.0f },
  { "Liberation", 396.0f },
  { "Change", 417.0f },
  { "Transformation", 528.0f },
  { "Harmony", 639.0f },
  { "Expression", 741.0f },
  { "Intuition", 852.0f },
  { "Connection", 963.0f },
  { "128 Hertz tuning fork", 128.0f },
};
constexpr unsigned N_TITLES = sizeof TITLES / sizeof TITLES[0];

}  // namespace gen
