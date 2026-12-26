# Deckbuddy

Deckbuddy is a 480×272 touch panel for your 3D printers. It connects to your
[Bambuddy](https://github.com/maziggy/bambuddy) or
[Printbuddy](https://github.com/vmhomelab/printbuddy) server over WiFi and shows printer status,
the queue, and a few actions you want while standing at the machine.

The firmware currently builds for the Guition JC4827W543 (ESP32-S3, 4.3″ 480×272). Capacitive
(`jc4827w543c`) and resistive (`jc4827w543r`) boards share the display. The resistive board
also has a PN532 NFC reader, used on the Assign screen.

The screens start on Home: Bambuddy link, fleet counts, Printers, Assign, Queue and Reset Device. The
spool on a printer's screen opens Filament: its slots and the spool assigned to each. Tap one to
assign, change or remove its spool on the Assign screen. Board pins and drivers are in
[boards/README.md](boards/README.md).

The wrench on a printer's screen opens Maintenance: its tasks, most urgent first. Tap one to
see when it was last done and how often it repeats, and hold the button there to mark it done in
Bambuddy.

Hold Reset Device on Home to restart the panel into its settings. It erases nothing.

## Build and flash

Install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html).

```bash
pio run -e jc4827w543r
pio run -e jc4827w543r -t upload
pio device monitor -b 115200
```

Use `jc4827w543c` for the capacitive board. These profiles have compile checks only; they
have not yet been run on the real JC4827 with this firmware.

On first boot the panel offers a setup network. Join it from a phone, choose WiFi, then open
the settings page and enter the Bambuddy address, API key, and printer.

## Simulator

The desktop simulator runs the 480×272 UI in an SDL2 window. On macOS, install SDL2 with
`brew install sdl2`. On Debian or Ubuntu, install `libsdl2-dev` and `libcurl4-openssl-dev`.

```bash
pio run -e sim -t exec
```

The window starts on Home. Left and right arrows change sample printer states. Click or hold
with the mouse. **Q** quits. On the
**Assign** screen **N** scans a sample printer tag and **S** a spool tag; tap a card to pick from a list.

To view a real Bambuddy, set `BAMBUDDY_URL` and `BAMBUDDY_KEY`, then:

```bash
.pio/build/sim/program --live
```

Live mode reads status and suppresses writes.

## Code

| Folder | What is in it | May use |
| --- | --- | --- |
| `src/app/` | Start-up, and which screen is drawn when | everything below |
| `src/features/` | A folder per screen or flow: home, printers, status, queue, filament, maintenance, setup | `ui`, `bambuddy`, `platform`, and its own folder |
| `src/ui/` | Theme, fonts, components, navigator, buttons, notices | `bambuddy`, and `platform/display.h` |
| `src/bambuddy/` | Reading Bambuddy, its commands, and the rules for sending one | itself; `platform` only in `*_esp32` files |
| `src/platform/` | Display, touch, NFC, saved settings | itself |
| `src/sim/` | The desktop simulator | everything |

- A feature never includes another one. It opens the other's screen by name: `nav_open(ScreenId::Queue)`.
- Colours, fonts and standard sizes come from `src/ui/theme.h`. Buttons, headers, page arrows, cards and the
  other repeated parts are in `src/ui/components/`.
- `*_screen.cpp` draws with LVGL, so the unit tests leave it out. `*_esp32.cpp` needs the hardware, so the
  simulator leaves it out too. `platformio.ini` picks files by these endings.
- Includes are written from `src/`: `#include "features/queue/queue_text.h"`.

`tools/check_layers.py` checks these rules, and `tools/metrics.py` measures the code.

## Tests

```bash
pio test -e test
python3 tools/check_layers.py   # which folder may include which, and styling outside the theme
```

## License

Deckbuddy is available under the [GNU Affero General Public License v3](LICENSE). Code originally
written for Bambuddy Panel remains credited under the MIT license in [NOTICE](NOTICE). Bundled
icons, fonts, and libraries have their own [licenses and credits](THIRD_PARTY.md).
