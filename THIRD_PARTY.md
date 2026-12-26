# Third-party work

Deckbuddy's own code is under the GNU Affero General Public License v3 (see `LICENSE`).
It includes MIT-licensed code from Bambuddy Panel (copyright 2026 Chris Loidolt); the
notice is in `NOTICE`. It builds on:

| What | Used for | License |
|---|---|---|
| [Material Icons](https://github.com/google/material-design-icons) (`thumb_up`, `thumb_down`, `build`, `warning`, `power_settings_new`, `wifi_off`, `tune`, `pan_tool`, `play_arrow`, `pause`) | The SVGs in `tools/icons/`, unchanged; rasterised into alpha masks in `src/ui/icons.c` | Apache 2.0 (`tools/icons/LICENSE.txt`) |
| [Lucide](https://github.com/lucide-icons/lucide) (`list-ordered`, `trash-2`, `pencil`, `arrow-up`, `arrow-down`, `rotate-ccw`, `chevron-right`) | `queue`, `trash`, `edit`, `arrow_up`, `arrow_down`, `rotate_ccw` and `chevron_right` in `tools/icons/`; rasterised as above | ISC, with parts from Feather under MIT (`tools/icons/LUCIDE-LICENSE.txt`) |
| [LVGL](https://github.com/lvgl/lvgl) | Drawing the screens | MIT |
| [Montserrat](https://github.com/JulietaUla/Montserrat) | LVGL's built-in `lv_font_montserrat_*` fonts | SIL Open Font License 1.1 |
| [Sora](https://github.com/sora-xor/sora-font) | The 480x272 screens (`src/ui/fonts/`, generated from `tools/fonts/sora`) | SIL Open Font License 1.1 (`tools/fonts/sora/OFL.txt`) |
| [Font Awesome Free](https://github.com/FortAwesome/Font-Awesome) | Symbols in the LVGL fonts | Font: SIL Open Font License 1.1; icons: CC BY 4.0 |
| [GFX Library for Arduino](https://github.com/moononournation/Arduino_GFX) | NV3041A QSPI display driver | BSD 2-Clause |
| [XPT2046_Touchscreen](https://github.com/PaulStoffregen/XPT2046_Touchscreen) | Resistive touch | MIT-style |
| [ArduinoJson](https://github.com/bblanchon/ArduinoJson) | Reading Bambuddy's JSON | MIT |
| [WiFiManager](https://github.com/tzapu/WiFiManager) | WiFi setup portal | MIT |
| [Arduino core for ESP32](https://github.com/espressif/arduino-esp32) | Platform | LGPL 2.1 |
| [ESP-IDF](https://github.com/espressif/esp-idf) | WiFi, TCP/IP, flash, the operating system | Apache 2.0, with parts under their own licenses |
| SDL2 and libcurl | Desktop simulator | zlib and curl licenses |
| [Unity](https://github.com/ThrowTheSwitch/Unity) | Unit tests only | MIT |

The spool symbol is drawn for this project. The print and NFC icons come from the 480 home mockup.
