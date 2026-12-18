# smart-home-bridges

A collection of independent smart home bridge projects, mostly microcontroller sketches, one per top-level folder. See `README.md` for the project index and each project's own `README.md` for its details.

## Layout conventions

- One folder per project. For Arduino sketches the folder name must match the `.ino` name (`ha_mouse/ha_mouse.ino`).
- Each project carries its own `README.md`, `sketch.yaml`, and `secrets.example.h`. Nothing is shared between projects.
- When adding a project, add a row to the table in the root `README.md`.
- Credentials live in a gitignored `secrets.h`. Never read it into context, print it, or commit it; edit `secrets.example.h` when the set of keys changes and ask the user to update `secrets.h`. The same applies to `mac_media_bridge/config.toml` and its `config.example.toml`.
- `toto_washlet_ir` and `usb_power_switch` are ESPHome configs (`esphome run <file>.yaml --device <port or host>`), with credentials in a gitignored `secrets.yaml`. The same never-read rule applies.
- `mac_media_bridge` is the other exception to the sketch layout: a Python agent that runs on the Mac under launchd, with its own README covering setup.

## Building and flashing

Run from inside the project folder; `sketch.yaml` supplies the FQBN and port.

```sh
arduino-cli compile .              # build only
arduino-cli compile --upload .     # build and flash
arduino-cli board list             # find the port
```

- `arduino-cli monitor` is interactive. To capture serial non-interactively, read the port with a timeout: `stty -f $PORT 115200 raw; timeout 30 cat $PORT`.
- Boards with native USB re-enumerate on reset, and early boot output is lost if the reader attaches late. To see a boot from the start, reset with esptool (`--after hard-reset chip-id`) and open the port as soon as it reappears.
- Decode crash backtraces with `xtensa-esp-elf-addr2line -pfiaC -e <elf> <addresses>`; the ELF is under `~/Library/Caches/arduino/sketches/`.

## Working rules

- **Confirm the actual chip before trusting the stated board.** esptool reports the chip type on upload; a mismatch with the FQBN means the wrong board, not a flaky upload.
- **Verify APIs against the installed versions.** Take board option keys from `arduino-cli board details -b <fqbn>` and library signatures from the headers in `~/Documents/Arduino/libraries` and `~/Library/Arduino15/packages`. Do not rely on memory; the esp32 core 4.x changed a lot.
- **A clean compile is not a working build.** Flash and read the serial log before calling something done, and say plainly which behaviours were observed on hardware and which were not.
- **Library patches** go in the project's `patches/` folder as a diff, with the apply command in the project README. The installed library is global, so tell the user when one is applied.
- Keep changes minimal and match the existing sketch style (2-space indent, short section comments).

## esp32 core 4.x gotchas (found in `ha_mouse`)

- BLE on the C3 and S3 runs on NimBLE with extended advertising enabled, so NimBLE-Arduino exposes `NimBLEExtAdvertising` and not `NimBLEAdvertising` or `advertiseOnDisconnect()`.
- The core releases BLE controller memory at boot unless something includes `esp32-hal-alloc-ble-mem.h`. Without it, third-party BLE libraries crash in `esp_bt_controller_init()`.
- NimBLE-Arduino 2.5.2 needs `ha_mouse/patches/NimBLE-Arduino-2.5.2-periodic-sync.patch` to compile.
- Wi-Fi and BLE share one radio; keep Wi-Fi modem sleep on.

## USB host gotchas (found in `steelseries_mousepad_harness`)

- For the ESP-IDF USB Host Library (`usb/usb_host.h`) use `USBMode=hwcdc,CDCOnBoot=default`, so TinyUSB does not start and `Serial` is UART0.
- The core is built with `CONFIG_USB_HOST_ENABLE_ENUM_FILTER_CALLBACK`, so `usb_host_config_t::enum_filter_cb` must be set. With it left NULL every device is rejected silently and the bus looks dead.
- Once the sketch runs, the USB port is a host port: no USB serial, no auto-reset for flashing. Build OTA and a network log in from the first flash (see `NetLog.h`); to flash over USB again, hold BOOT and tap RESET.
- OTA with arduino-cli: `arduino-cli compile . && arduino-cli upload -p <ip> --protocol network --upload-field password=<pass> .`. The password field is required even when empty. `--upload-field` is a flag of `upload` only; `compile --upload` rejects it (arduino-cli 1.6.0).
- Read the telnet log with `nc -4 <host> 23`; without `-4`, macOS `nc` hangs on a `.local` name.

## USB HID device gotchas (found in `lamparray_bridge`)

- For a TinyUSB device use `USBMode=default,CDCOnBoot=default`: the port is then only what the sketch declares, with no serial and no auto-reset, so the OTA and `NetLog.h` rules above apply.
- The core's `USBHID` routes reports by parsing the descriptor, which must open with Usage Page, Usage, Collection (Application). Report IDs 1 to 6 are only reserved if the core's own keyboard/mouse classes are used too.
- A HID report is capped at 64 bytes including the report ID (`CONFIG_TINYUSB_HID_BUFSIZE`).
- Windows Dynamic Lighting sends a channel as 0 to its advertised level count (intensity is 0 or 1 with one level), and remembers a device's lamp count: give a changed layout a new USB serial number or the added lamps stay black.
- The Mac can exercise a custom HID device with Python `hidapi`; see `lamparray_bridge/tools/lamparray_test.py`.
- When scripting the telnet log, feed `nc` a stdin that stays open and bound it: `sleep 2 | timeout 4 nc -4 <ip> 23`.

## Home Assistant gotchas

- An MQTT state payload of `None` is read by Home Assistant as "unknown", so never name a select option `None`.
- ArduinoHA 2.1.0 has no light effect list, no `transition` and no suggested area: expose effects and fade time as separate select/number entities, and set areas in Home Assistant.
