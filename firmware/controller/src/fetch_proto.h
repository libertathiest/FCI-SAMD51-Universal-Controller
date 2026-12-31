// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Fetch the saved diagnostics dumps from a PC over the USB serial port (no push on the controller needed).
//
// Text commands, one per line (LF or CR LF), answered while the ST51 product or the product menu is on screen:
//   PING        ->  "FCI-UC <firmware> <build date>"
//   LIST        ->  "LIST <n>", then n lines "<seq><TAB><serial><TAB><time><TAB><bytes>" (newest first), then "END"
//   GET <seq>   ->  "FILE <seq> <bytes>", exactly <bytes> bytes of CSV text, then "\r\nEND"   (or "ERR no such file")
// Every reply line ends in CR LF.  The port must be open on the PC (DTR) for the board to send anything.
#pragma once
#include "dump_store.h"

namespace fetch_proto {

// Execute one command line; the reply goes to the sink. Returns false if the line was not a command (nothing is sent).
bool handle(const char *line, dump_store::Sink sink, void *ctx, const char *fwText);

typedef bool (*Extra)(const char *line);   // called for a line that is not a fetch command; return true if it was handled
void setExtra(Extra fn);
void service();            // call often: reads the USB serial port, runs complete command lines (does nothing in the PC test builds)

}  // namespace fetch_proto
