// FCI SAMD51 Universal Controller - application interface.
//
// The user picks a product from the top menu; it then runs that product until
// the knob and the panel button are held together for 1 s (EV_SELECT, handled
// in main.cpp), which returns to product select. The choice is saved in flash.
#pragma once
#include "board.h"

struct App {
  const char *name;                  // shown in the top menu
  void (*enter)();                   // draw its screen, start its work
  void (*leave)();                   // stop its work, release ports
  void (*loop)();                    // called continuously while active
  void (*input)(board::Event e);     // knob / button events (never EV_SELECT)
};

extern const App appFs10;
extern const App appSt51;
extern const App appGenerator;
extern const App appRs485;
extern const App appService;

#define FW_VERSION "0.1.0 " __DATE__
