# ha_mouse

A Bluetooth LE HID mouse that Home Assistant controls over MQTT. The board pairs with a computer as an ordinary Bluetooth mouse and shows up in Home Assistant as the "HA Mouse" device through MQTT discovery.

- **Board:** Waveshare ESP32-S3-Zero (ESP32-S3FH4R2, 4MB flash)
- **Tested with:** esp32 core 4.0.0, home-assistant-integration (ArduinoHA) 2.1.0, NimBLE-Arduino 2.5.2 (patched, see below)

## Entities

| Entity | Type | Behaviour |
|---|---|---|
| Left Click, Right Click | button | Clicks once |
| Jiggler | switch | Nudges the cursor 1px and back every interval. Retained, so it is restored after a reboot |
| Jiggle Interval | number | 5 to 3600 s. Retained |
| Move X, Move Y | number | One-shot relative move, ±2000 (+X is right, +Y is down). Snaps back to 0, not retained |
| Scroll | number | One-shot wheel scroll, ±50 (+ is wheel up). Snaps back to 0, not retained |
| BLE Host Connected | binary sensor | Whether a computer is connected over Bluetooth |

Mouse commands are dropped while no BLE host is connected. Moves are relative, and the host applies pointer acceleration, so values are approximate pixels.

## Setup

1. Install the core and libraries:

   ```sh
   arduino-cli core install esp32:esp32
   arduino-cli lib install home-assistant-integration NimBLE-Arduino
   ```

2. Patch NimBLE-Arduino. Version 2.5.2 does not compile against esp32 core 4.0.0 without a one-line fix. Reinstalling or upgrading the library removes it.

   ```sh
   patch -d ~/Documents/Arduino/libraries -p1 < patches/NimBLE-Arduino-2.5.2-periodic-sync.patch
   ```

3. Copy `secrets.example.h` to `secrets.h` and fill in Wi-Fi (2.4GHz) and MQTT broker details.

4. Build, flash and watch the log:

   ```sh
   arduino-cli compile --upload .
   arduino-cli monitor -c baudrate=115200
   ```

   A healthy boot prints `WiFi up: <ip>`, `MQTT connected`, and `BLE host connected` once a paired computer is in range. If the upload cannot connect, hold BOOT, tap RESET, release BOOT, then press RESET again after flashing. Update `default_port` in `sketch.yaml` if the port name differs.

5. Pair: on the computer, connect to "HA Mouse" in the Bluetooth settings. There is no PIN. The bond is stored on the board, so it reconnects by itself after a reboot.

## Files

- `ha_mouse.ino`: Wi-Fi, MQTT and the Home Assistant entities
- `BleMouse.h`: the BLE HID mouse (`move`, `click`, `press`, `release`, `isConnected`)
- `sketch.yaml`: board options and port
- `patches/`: the NimBLE-Arduino fix

## Notes

- **Wi-Fi and BLE share one radio.** Wi-Fi modem sleep must stay on (the default). If MQTT or BLE drops out, look at coexistence first.
- **Wi-Fi is required at boot.** `setup()` waits for Wi-Fi indefinitely; BLE pairing works meanwhile, but no entity does.
- **Flash usage** is about 89% of the default 1.2MB app partition. If it overflows, `PartitionScheme=min_spiffs` (1.9MB app, keeps OTA) fits the 4MB flash.
- **Core 4.x specifics** that `BleMouse.h` works around: NimBLE is built with extended advertising (so it uses `NimBLEExtAdvertisement` and restarts advertising itself on disconnect), and the core frees BLE controller memory at boot unless `esp32-hal-alloc-ble-mem.h` is included.
