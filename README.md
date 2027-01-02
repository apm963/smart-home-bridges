# smart-home-bridges

Small, self-contained bridges between a smart home and things that do not speak its language: a Bluetooth host, a mousepad, Windows Dynamic Lighting, an infrared remote, a Mac. Most are microcontroller sketches and most report to Home Assistant. Each project lives in its own folder with its own README, build config and secrets.

## Projects

| Folder | Board | What it does |
|---|---|---|
| [`ha_mouse/`](ha_mouse/) | Waveshare ESP32-S3-Zero | Bluetooth LE mouse controlled from Home Assistant over MQTT |
| [`steelseries_mousepad_harness/`](steelseries_mousepad_harness/) | Waveshare ESP32-S3-Zero | USB host for a SteelSeries QcK Prism mousepad, exposing its LED zones to Home Assistant over MQTT |
| [`lamparray_bridge/`](lamparray_bridge/) | Waveshare ESP32-S3-Zero | USB HID LampArray for Windows Dynamic Lighting, bridging its lamps to WLED strips and MQTT |
| [`toto_washlet_ir/`](toto_washlet_ir/) | XIAO ESP32-C6 on its own circuit board, or an ESP32-WROOM-32D dev board | ESPHome infrared remote and flush servo for a Toto Washlet S7A, with buttons in Home Assistant |
| [`usb_power_switch/`](usb_power_switch/) | Waveshare ESP32-S3-Zero | ESPHome switches that cut USB power to a microphone and speakers, isolated through optocouplers |
| [`fermentation_chamber/`](fermentation_chamber/) | Waveshare ESP32-C6-Zero | ESPHome Zigbee thermostat that cools a fermenting beer by switching a fridge, with a probe failsafe |
| [`mac_media_bridge/`](mac_media_bridge/) | none (runs on a Mac) | Python agent exposing the Mac's Now Playing state, play/pause and a sleep button to Home Assistant over MQTT |

## Tooling

Projects are Arduino sketches built with [`arduino-cli`](https://arduino.github.io/arduino-cli/) (`brew install arduino-cli`). Each sketch folder has a `sketch.yaml` holding the board (FQBN with options) and port, so from inside a project folder:

```sh
arduino-cli compile --upload .                 # build and flash
arduino-cli monitor -c baudrate=115200         # serial log
```

Each project's README lists the core and library versions it was tested with.

## Secrets

Credentials go in a `secrets.h` next to the sketch. It is gitignored; copy the project's `secrets.example.h` and fill it in. `mac_media_bridge` uses a gitignored `config.toml` the same way, and `toto_washlet_ir` a gitignored `secrets.yaml`.

## License

[MIT](LICENSE). Two things come from elsewhere:

- `ha_mouse/patches/` holds a small patch to [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino), which is Apache-2.0.
- The mousepad protocol in `steelseries_mousepad_harness` was learned from [bahorn/QCKPrism](https://github.com/bahorn/QCKPrism) (MIT) and [OpenRGB](https://gitlab.com/CalcProgrammer1/OpenRGB) (GPL-2.0-or-later): the report layouts, not their code.

These projects are built for one home: no authentication on the network log or realtime lighting ports, and configs that describe the author's own devices. Read a project's README before putting it on a network you do not trust.
