// FCI SAMD51 Universal Controller - application interface.
//
// The user picks a product from the top menu; it then runs that product until
// the panel button is pressed on its top screen, or the knob and the panel button
// are held together for 1 s (EV_SELECT) from anywhere, which return to product select. The choice is saved in flash.
#pragma once
#include "board.h"

struct App {
  const char *name;                  // shown in the top menu
  void (*enter)();                   // draw its screen, start its work
  void (*leave)();                   // stop its work, release ports
  void (*loop)();                    // called continuously while active
  void (*input)(board::Event e);     // knob / button events (never EV_SELECT)
  bool (*atTop)();                    // true when on the app's top screen (nullptr: always). The panel
                                     // button then returns to the product menu; otherwise the app
                                     // gets EV_PANEL and goes up one level itself.
};

extern const App appFs10;
extern const App appSt51;
extern const App appGenerator;
extern const App appRs485;
extern const App appService;
extern const App appHart;

#define FW_NUMBER  "0.1.0"
#define FW_VERSION FW_NUMBER " " __DATE__
