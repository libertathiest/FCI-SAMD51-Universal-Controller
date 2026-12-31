// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Service & bring-up > Serial LED: proves the addressable LED (rev A: one, rev B: the ring of 32).
#pragma once
#include "board.h"
namespace led_test {
void enter();
void loop();
void input(board::Event e);
void leave();
}
