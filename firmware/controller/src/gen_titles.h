// Generator titles: the nine Solfeggio tuning forks (from the user's picture, 2026-10-13).
// The saved choice is the row number, so keep the order stable once units are in the field; append new titles at the end.
#pragma once

namespace gen {

// name: the fork's own name, shown under the frequency ("" = none).  The six syllables are the traditional Solfeggio ones and
// are placeholders until the real names are confirmed; 174, 285 and 963 Hz have no standard syllable.
struct Title { const char *name; float hz; };

constexpr Title TITLES[] = {
  { "",      174.0f },
  { "",      285.0f },
  { "UT",    396.0f },
  { "RE",    417.0f },
  { "MI",    528.0f },
  { "FA",    639.0f },
  { "SOL",   741.0f },
  { "LA",    852.0f },
  { "",      963.0f },
};
constexpr unsigned N_TITLES = sizeof TITLES / sizeof TITLES[0];

}  // namespace gen
