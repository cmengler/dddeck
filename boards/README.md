# Boards

The firmware builds for the Guition JC4827W543. Capacitive (`jc4827w543c`, GT911) and
resistive (`jc4827w543r`, XPT2046 + PN532 NFC) boards share the 4.3" 480x272 NV3041A
display. `jc4827w543r_cycle` is a debug build that walks the status screens on tap.

| File | Board | Screen | Touch | Builds |
|---|---|---|---|---|
| `jc4827w543.ini` | Guition JC4827W543C / R | 4.3" 480x272, NV3041A QSPI, ESP32-S3 | capacitive GT911 / resistive XPT2046 | `jc4827w543c`, `jc4827w543r` |

These profiles have compile checks only. They have not yet been run on the real board with this
firmware. If `qio_opi` boot-loops or PSRAM fails in the log, the board file's `memory_type`
wants `dio_opi` instead.

| Symptom | Change in the board's file |
|---|---|
| Colours look like a negative | `PANEL_IPS=1` to `0`, or the other way |
| Picture upside down | `PANEL_ROTATION=0` to `2` (capacitive: also swap the touch mirrors; resistive: the panel asks for a new touch calibration) |
| Capacitive touch mirrored left-right or top-bottom | flip `TOUCH_MIRROR_X` or `TOUCH_MIRROR_Y` |
| Resistive touch lands in the wrong place | recalibrate: hold the screen at start-up |

## How the pieces fit

| Where | What it knows |
|---|---|
| `boards/jc4827w543.ini` | Chip, pins, screen size, which drivers |
| `platformio.ini` | Shared flags, NV3041A / GT911 / XPT2046 drivers |
| `src/platform/board.h` | Checks the board's flags are complete; fails the build with a hint when not |
| `src/platform/drivers/` | NV3041A, GT911, XPT2046 |
| `src/platform/display_esp32.cpp` | Drivers to LVGL: draw buffer, touch with calibration, backlight |
| `src/ui/` | Theme, fonts, icons and the shared widgets |
| `src/features/` | One folder per screen or flow: what it decides, and how it is drawn |

Look at the UI in the simulator before flashing: `pio run -e sim -t exec`.

### Flags the board file sets

| Flag | Needed | Meaning |
|---|---|---|
| `SCREEN_W`, `SCREEN_H` | yes | 480x272, as the UI sees it |
| `PANEL_ROTATION` | yes | Rotation 0-3. The JC4827W543 uses 0 or 2 |
| `TFT_*` | yes | NV3041A QSPI pins |
| `TOUCH_*` | yes | Touch pins, and for GT911 the grid orientation |
| `BACKLIGHT_PIN` | yes | PWM backlight |
| `NFC_PN532`, `NFC_SDA`, `NFC_SCL` | resistive | PN532 reader |
