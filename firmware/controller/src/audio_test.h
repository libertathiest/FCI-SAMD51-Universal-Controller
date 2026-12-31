// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Service & bring-up > Audio: choose Probe or Onboard speaker, then sweeps, a steady tone or the resonance finder.
#pragma once
#include "board.h"
namespace audio_test {
void enter();
void loop();
void input(board::Event e);
bool back();          // panel button: true = went back to the choice, false = leave the page
void leave();
}
