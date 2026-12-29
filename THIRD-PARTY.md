# Parts by others

| Part | Where | License |
|---|---|---|
| The CameraWebServer example in [arduino-esp32](https://github.com/espressif/arduino-esp32), Copyright Espressif Systems (Shanghai) PTE LTD, in Seeed Studio's variant for the XIAO ESP32S3 Sense | Adapted in `src/camera.cpp`, `src/cam_stream.cpp` and `src/camera_pins.h` | Apache-2.0, see `licenses/Apache-2.0.txt`. The changes are listed at the top of these files |
| X11 font "Misc Fixed 6x9", for the status screen | `include/screen_font.h` | Public domain, as its own notice says |

Not in this repository. PlatformIO downloads these when you build:

| Part | License |
|---|---|
| [arduino-esp32](https://github.com/espressif/arduino-esp32) 3.3.13 | LGPL-2.1, see `licenses/LGPL-2.1.txt` |
| [ESP-IDF](https://github.com/espressif/esp-idf) 5.5, inside arduino-esp32 | Apache-2.0, Mbed TLS too; lwIP, FreeRTOS, wpa_supplicant, TLSF, newlib and others under BSD and MIT licenses, see `licenses/ESP-IDF.txt` |
| [pioarduino](https://github.com/pioarduino/platform-espressif32) 55.03.313, the PlatformIO package that builds it. Not part of the firmware | Apache-2.0 |
| [ArduinoJson](https://github.com/bblanchon/ArduinoJson) | MIT |
| [PubSubClient](https://github.com/knolleary/pubsubclient) | MIT |
| [python-mnemonic](https://github.com/trezor/python-mnemonic), its English word list, in `include/reel_words.h` | MIT, see `licenses/mnemonic-MIT.txt` |

The browser installer downloads and includes this, and lists the license texts of all the parts in its `licenses` folder:

| Part | License |
|---|---|
| [ESP Web Tools](https://github.com/esphome/esp-web-tools) | Apache-2.0; Lit (BSD-3-Clause) and pako (MIT) inside it, see `licenses/web-parts.txt` |

If you share firmware that you built, these licenses apply to it as well. LGPL-2.1 for one asks that the
person who gets it can rebuild it with a changed version of that library, so share the source with it.

The firmware on the installer page is built from the source that the page links to.

Error descriptions from Bambu Studio belong to Bambu Lab and are not part of this project. Build with
`custom_error_list = none` before you share firmware.
