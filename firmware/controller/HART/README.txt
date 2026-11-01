HART / ST100 landscape menu — 29 October 2026

Product selection now includes HART, after RS-485 and before Service.
Existing FS10, ST51, generator and RS-485 product indices remain unchanged.
Service is still excluded from the remembered startup choice.

ST100 is the first profile. The 320x240 landscape browser retains the storyboard's
navy header, yellow selection and grouped pages. Rotate to select, press to open,
and use the red panel button to return. Red from the HART home menu exits to
products. Configuration has five browsable subpages. Long menu lists scroll.

This is an OFFLINE menu implementation. It does not contain a HART modem driver,
transport, DD interpreter, live read commands, device writes, output loop tests,
calibration, or totalizer reset. Unknown instrument values show -- or Unknown.
The profile manufacturer/model labels describe the selected profile, not a
connected or detected instrument. Pressure/other capabilities must ultimately
be gated by the connected device variant and revision. No instrument is queried
and no UART is acquired by this app.

Sources inspected:
  /Users/jesse/Downloads/HART ST100 Interface UI Storyboard.png
  /Users/jesse/Downloads/HART/A67F0101/A67F0101.ddl
  /Users/jesse/Downloads/ST100-HART-EDD 475-v09EN000203 v2.1/0201.sym
The readable DDL identifies device revision 1 / DD revision 1. The newer compiled
EDD package was not interpreted as an executable driver. The page groups draw
from IdentityMenu, process_variables_root_menu, diagnostic_root_menu,
BasicSetupMenu, ConfigurationMenu and ReadTotalizerSetupMenu. The storyboard
supplies the visual direction; its sample numbers and command labels are not
used as live data or validated protocol definitions.

Extension path:
Keep HART in product selection, add supported device profiles within the HART
app, then implement shared transport and identity reads. Match actual device
identity/revision before enabling profile-specific commands. The current small
profile table is a starting point, not a working universal DD loader.

Validation:
  pio run -e fci_uc: passed, 36,172 bytes static RAM; 212,164 bytes flash.
  sh HART/test_ui.sh /tmp/hart-previews: all pages, nested navigation, bounds and
  re-entry passed. Host rendering inspected and menu-label layout corrected.
  SEGGER application readback verified after programming at 0x4000.
  Bootloader and saved-settings regions matched their pre-flash backups.
Dynamic framebuffer allocation is not included in PlatformIO's static RAM figure.
This update validates menu software; it does not validate HART communications.

Running-board check: read the real framebuffer through SEGGER and verified product
selection, the HART home screen, process-variable screen and return navigation.
Inputs were injected into the RAM event queue, not GPIO pins. This checks the
running UI, not physical knob contacts or optical panel output. The controller
was left on HART home; selecting it saves HART as the normal startup choice.
