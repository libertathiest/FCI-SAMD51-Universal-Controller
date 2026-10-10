# Fail-safe I2C master (experimental, not built)

A time-limited I2C layer (bus check, recovery by clocking SCL, clear fault codes) to replace
Wire in `board.cpp` and `app_service.cpp`, so a stuck or missing chip cannot freeze the firmware.
Written on 2026-10-10 on the Grand Central bench, where the bus had no pull-ups; it correctly
reported "SCL stuck low". **Never tested against a working I2C device**, so it is not in the build.

To try it after the real board is up: copy `i2c.h`/`i2c.cpp` into `../src/`, replace the Wire calls
(RTC read/set, I2C scan, volume chip), and test with the DS3231 (0x68) and TPL0401A (0x2E).
