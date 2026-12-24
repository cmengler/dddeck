# Boards

One `.ini` file per board. `platformio.ini` reads every file in this folder, so a board is
added by adding a file; nothing else lists the boards.

| File | Board | Screen | Touch | Builds |
|---|---|---|---|---|
| `jc4827w543.ini` | Guition JC4827W543C / R | 4.3" 480x272, NV3041A QSPI, ESP32-S3 | capacitive GT911 / resistive XPT2046 | `jc4827w543c`, `jc4827w543r` |

The JC4827W543 is an ESP32-S3 with a QSPI NV3041A. Resistive boards also have a PN532 NFC reader.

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
| `boards/<board>.ini` | Everything about one board: chip, pins, screen size, which drivers, which UI folder |
| `platformio.ini` | What all boards share, and one section per driver (library + flag) |
| `src/board.h` | Checks the board's flags are complete; fails the build with a hint when not |
| `src/drivers/` | One file per panel or touch driver, compiled only when its flag is set |
| `src/display.cpp` | Drivers to LVGL: draw buffer, touch with calibration, backlight, LED |
| `src/ui/core/`, `src/ui/logic/` | Shared widgets and screen decisions |
| `src/ui/480x272/` | How the 480x272 screens are drawn |

Nothing outside `boards/` and `src/drivers/` names a board, a chip or a pin.

## Adding a board

1. Copy `jc4827w543.ini` to `<your-board>.ini` and rename its sections. Section names must
   be unique across the folder; `[env:...]` names are what `pio run -e` takes.
2. Set `board` and the partition table. The firmware needs two app slots of about 1.9 MB.
3. Set `SCREEN_W` and `SCREEN_H` to the screen as the UI should see it, in landscape, and
   `PANEL_ROTATION` to the rotation that puts it the right way up.
4. Pull in one panel driver and one touch driver. If the chip has no driver yet, add
   `src/drivers/<name>.cpp` wrapped in its own `#if`, a `[panel_...]` or `[touch_...]` section
   in `platformio.ini`, and the matching flag check in `src/board.h`.
5. If the screen is a new size, add `src/ui/<WxH>/` with its own `ui_internal.h`, exclude that
   folder from `[esp32] build_src_filter`, and have the board file link it.
6. `BACKLIGHT_PIN` and `LED_R`/`LED_G`/`LED_B` are optional.
7. Look at the UI in the simulator before flashing: `pio run -e sim -t exec`.

### Flags a board's file sets

| Flag | Needed | Meaning |
|---|---|---|
| `SCREEN_W`, `SCREEN_H` | yes | The screen in pixels, as the UI sees it |
| `PANEL_ROTATION` | yes | Rotation 0-3. The JC4827W543 uses 0 or 2 |
| `TFT_*` | NV3041A | QSPI pins |
| `TOUCH_*` | yes | Touch pins, and for capacitive chips the grid orientation |
| `BACKLIGHT_PIN` | no | PWM backlight |
| `NFC_PN532`, `NFC_SDA`, `NFC_SCL` | no | PN532 reader, resistive JC4827 only |
