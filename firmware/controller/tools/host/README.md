# Screen previews on the PC

The real display code (`src/ui.cpp`, `../common/fb.h`, `src/app_st51.cpp`, `src/app_fs10.cpp`) runs on the Mac against a fake
display and a simulated meter / FS10, and saves each screen as a PNG, so layouts and fonts can be checked without a board.

    tools/host/preview.sh        # ST51 screens   -> /tmp/fci_preview/*.png
    tools/host/preview_fs10.sh   # FS10 screens   -> /tmp/fci_preview_fs10/*.png

`Arduino.h`, `Adafruit_ILI9341.h` etc. in this folder are minimal shims. Build flag `FB_HOST` removes the DMA part of
`fb.h`. The scripts need the Adafruit GFX library in `.pio/libdeps` (build once with `pio run`). `sips` (macOS) converts BMP to PNG.
Scenarios (what keys are pressed and when) are in `render.cpp` and `render_fs10.cpp`.
