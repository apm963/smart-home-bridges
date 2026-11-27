# lamparray_bridge

Lets Windows Dynamic Lighting drive lights that are not PC peripherals. The board plugs into the PC and presents itself as a USB HID LampArray, the device class Dynamic Lighting controls. Each lamp the PC sets is forwarded to a WLED strip over the network, or published to an MQTT topic. It shows up in Home Assistant as the "LampArray Bridge" device through MQTT discovery.

- **Board:** Waveshare ESP32-S3-Zero (ESP32-S3FH4R2, 4MB flash)
- **Tested with:** esp32 core 4.0.0, home-assistant-integration (ArduinoHA) 2.1.0, WLED 16.0.1
- **Tested how:** on Windows 11 Dynamic Lighting with a WLED strip and the mousepad of `steelseries_mousepad_harness`: detection, brightness, solid colours and effects, and handing the strip back to WLED when Dynamic Lighting is turned off for the device. Also from a Mac with `tools/lamparray_test.py`, which speaks the same HID reports, and OTA. **Not yet tried:** MQTT lamp targets, the Home Assistant entities (only the broker connection was seen), and release on unplug or sleep.

## How it behaves

The PC reads the lamp count and every lamp's position, then takes control when Dynamic Lighting (or an app using it) has something to show. From its first frame until it hands control back, the bridge forwards frames:

- **WLED targets** get every frame over DDP (UDP port 4048), up to about 60 per second. WLED shows this as realtime data over whatever it was doing, and goes back to it by itself about 2.5 s after the frames stop. A still frame is repeated once a second so WLED holds it. WLED's own brightness still applies.
- **MQTT targets** are single lamps. Their colour is published as `r,g,b` when it changes, at most 10 times a second. Nothing is published on release, so the light keeps the last colour.

Control ends when the PC hands it back, is unplugged or goes to sleep. A program that dies without handing back leaves the last frame held until the PC next takes or releases control; Windows itself handles that for its apps.

## Entities

| Entity | Type | Behaviour |
|---|---|---|
| Enabled | switch | Off: the PC's frames are dropped and the lights are left alone. The PC is not told, so it carries on sending. Retained, on by default |
| Host Control | binary sensor | On while the PC is driving the lights (and Enabled is on). Use it to pause other effects, or to restore a scene afterwards |
| USB Connected | binary sensor | Whether a PC has the board enumerated and is awake |
| Average Color | sensor | Mean colour of all lamps as `r,g,b`, at most once a second while the PC is in control. For tinting lights that are not worth a lamp of their own |

## Layout: `config.h`

`TARGETS` lists where the lamps go; lamp IDs run through the table in order. Each row gives the target, how many lamps the PC sees for it, and the positions of its first and last lamp in millimetres (the rest are spread evenly between). X runs left to right, Y from the back towards you and Z down, as for a keyboard lying on the desk. Windows uses the positions to lay effects out across the lamps, so they only need to be roughly right relative to each other. Coordinates must not be negative.

- A WLED row also gives the LED range the lamps cover. With fewer lamps than LEDs each lamp is stretched over several, as blocks or blended (`smooth`).
- Anything else that takes DDP goes in as a WLED row too. `steelseries_mousepad_harness` does, as two pixels, and hands the pad back to Home Assistant when the frames stop.
- An MQTT row is one lamp and a topic, for lights that take neither. An ArduinoHA light takes `r,g,b` on `aha/<device id>/<light id>/rgb_cmd_t`; the light has to be on already, and it keeps the last colour afterwards.

`LAMP_ARRAY_KIND` sets how Windows files the device (scene, peripheral and so on).

**The committed `config.h` is the author's desk, not a default.** It has two rows, with host names from the author's network: a 116-LED WLED strip along the back of the desk, and the two-zone mousepad driven by `steelseries_mousepad_harness` (another project in this repo, which accepts DDP as a two-pixel strip). The bridge needs neither. Replace the rows with your own lights before flashing; a row whose host does not exist only costs a failed lookup every 30 s.

Windows remembers a device's lamps: after the lamp count went from 110 to 118 it kept lighting only the first 110 and set the rest black. So the USB serial number carries a hash of the layout, and a changed layout arrives as a device Windows has not seen before. Per-device settings made in Windows for the old layout do not carry over.

A full frame of 110 individually set lamps took 11 reports. From the Mac that ran at 320 frames per second, so the per-lamp path has plenty of room.

## Hardware

Nothing but the board: its USB-C port goes to the PC, which also powers it.

## Setup

1. Install the core and library:

   ```sh
   arduino-cli core install esp32:esp32
   arduino-cli lib install home-assistant-integration
   ```

2. Copy `secrets.example.h` to `secrets.h` and fill in Wi-Fi (2.4GHz) and MQTT broker details. `OTA_PASS` is optional. Edit `config.h` for your lights.

3. First flash, over USB:

   ```sh
   arduino-cli compile --upload -p /dev/cu.usbmodemXXXX .
   ```

   Once this sketch is running the port is a HID device and not a serial port. To flash over USB again, hold BOOT, tap RESET, release BOOT, flash, then press RESET.

4. Later flashes go over Wi-Fi, with the board still plugged into the PC:

   ```sh
   arduino-cli compile . && arduino-cli upload -p <board-ip> --protocol network --upload-field password=<OTA_PASS> .
   ```

   The password field is required even when no `OTA_PASS` is set; leave it empty (`password=`).

5. Read the log over telnet. It replays the last 4KB, so the boot is visible even when connecting late:

   ```sh
   nc -4 lamparray-bridge.local 23
   ```

   A healthy boot prints `USB: LampArray with <n> lamps`, `WiFi up: <ip>`, `MQTT connected`, `WLED <name> is <ip>` and `USB: connected`. Then `Host control taken` / `released` as the PC comes and goes, and a frame count and how many lamps are lit every 10 s while frames flow. The same log is on the UART0 TX pin at 115200.

6. On Windows 11: Settings > Personalization > Dynamic Lighting. The board should be listed as "LampArray Bridge".

## Testing without Windows

`tools/lamparray_test.py` talks to the board from whatever computer it is plugged into (`pip install hidapi`):

```sh
python3 tools/lamparray_test.py info            # what the PC will see
python3 tools/lamparray_test.py rainbow         # also: solid R G B, chase, bench
```

While it runs, WLED's `/json/info` reports `"live": true, "lm": "DDP"`.

## Files

- `lamparray_bridge.ino`: Wi-Fi, MQTT, OTA, the Home Assistant entities and the forwarding loop
- `LampArray.h`: the HID report descriptor and report handling
- `Targets.h`: the lamp layout and the WLED (DDP) sender
- `config.h`: USB identity and the target table
- `NetLog.h`: the UART and telnet log
- `sketch.yaml`: board options and port

## Notes

- **All reports are feature reports** on the control endpoint, as in Microsoft's LampArray samples. TinyUSB's HID buffer in the core is 64 bytes, which caps a multi update at 10 lamps (`LAMP_MULTI_MAX`); the descriptor and `tools/lamparray_test.py` must agree with it.
- **Intensity is on or off.** The lamps advertise 255 levels per colour and one intensity level, so Windows sends intensity as 0 or 1 and does its brightness in the colour values.
- **USB is started before Wi-Fi**, so the PC can enumerate the lamps straight away, but `setup()` then waits for Wi-Fi indefinitely and nothing is forwarded until it is up.
- **WLED must accept realtime data** (Sync Interfaces > Realtime > Receive UDP realtime, on by default). The whole strip is addressed by LED index, ignoring segments, unless WLED's "use main segment only" is set.
- **WLED names ending in `.local` are looked up over mDNS**, again every 10 minutes. A name that does not answer blocks the loop for up to a second per try, every 30 s.
- **The telnet log and OTA are unauthenticated** unless `OTA_PASS` is set (which covers OTA only). DDP has no authentication either: the bridge sends plain UDP, and anything on the network can send the same frames to a WLED or to the mousepad harness.
