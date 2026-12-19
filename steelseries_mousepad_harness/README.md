# steelseries_mousepad_harness

Puts the LEDs of a SteelSeries QcK Prism Cloth mousepad (the two-zone one) under Home Assistant control. The board acts as the USB host the mousepad is plugged into, and shows up in Home Assistant as the "QcK Prism" device through MQTT discovery.

- **Board:** Waveshare ESP32-S3-Zero (ESP32-S3FH4R2, 4MB flash)
- **Tested with:** esp32 core 4.0.0, home-assistant-integration (ArduinoHA) 2.1.0
- **Tested pad:** USB ID `1038:150A`. On/off and per-zone control from Home Assistant, restore after reboot, and OTA were all confirmed on it. The protocol is taken from the sources below, not from our own captures.

## Entities

| Entity | Type | Behaviour |
|---|---|---|
| Bottom, Top | light | On/off, brightness and RGB colour for the lower and upper half of the pad (protocol zones 0 and 1). Retained, so the last state is restored after a reboot |
| Effect | select | `Solid` (no effect), `Color Cycle`, `Breathe`, `Color Swap` or `Palette Cycle`. Retained |
| Effect Speed | number | 1 to 100; one cycle of the effect takes 60 s / speed, so 10 is 6 s. Retained |
| Transition Time | number | 0 to 5000 ms, default 750. How long a zone takes to fade when it is turned on or off or its brightness or colour changes; 0 is instant. Retained |
| Mousepad Connected | binary sensor | Whether the mousepad is enumerated on the USB port |

Fades apply per zone and work under any effect. A colour change blends in a straight line through RGB from the colour showing to the new one; a zone that is dark takes the new colour at once, so it fades up in it. Under Color Cycle, which ignores the lights' colours, a colour change shows nothing. The restore of the retained state in the first 2 s after MQTT connects is instant, so a reboot does not fade in. Home Assistant shows the new state at once; only the pad fades.

Both zones start off until Home Assistant says otherwise. The state is sent again whenever the mousepad is plugged back in. At power-up the pad shows its built-in rainbow for a moment, until the board has joined Wi-Fi and enumerated it. Brightness is applied by scaling the colour; the pad's own brightness setting is left at full.

Effects are animated by the board, not by the pad, and apply to whichever zones are on:

- **Color Cycle** rotates both zones through the hue wheel together. It keeps each light's brightness and ignores its colour.
- **Breathe** fades each light's own colour out and back in.
- **Color Swap** cross-fades each zone between the two lights' colours, half a cycle apart, so the colours trade places.
- **Palette Cycle** does the same around a loop of four colours: the two lights' colours plus a neighbour of each, 30° further round the hue wheel on the side facing away from the other colour. A white or grey light has no hue, so its neighbour is the same colour.

The last two take colours from both lights even when one is off, and each zone keeps its own brightness.

## Realtime control

The board also listens for [DDP](http://www.3waylabs.com/ddp/) on UDP port 4048, the realtime protocol WLED accepts, as a strip of two RGB pixels: pixel 0 is Bottom, pixel 1 is Top. While frames arrive they are shown exactly as sent, over the entities' state and any effect. Home Assistant is not told, and commands it sends meanwhile are kept. 2.5 s after the last frame the pad goes back to the entities' state. `lamparray_bridge` uses this to put the pad under Windows Dynamic Lighting; anything that can drive a WLED over DDP works too. The log prints `Realtime control from <ip>` and `Realtime control ended`.

Frames are produced at up to 30 per second, and one is only sent to the pad when its colours differ from what the pad is showing, so a static state causes no USB traffic. While colours are changing the log prints one summary line every 10 s.

## Hardware

The mousepad plugs into the board's USB-C port through a USB-C to USB-A (OTG) adapter. The board cannot be powered through that port at the same time, so feed 5V into the `5V` and `GND` pins.

The mousepad takes its power from the port's VBUS, which on this board is fed from the `5V` pin.

## Setup

1. Install the core and library:

   ```sh
   arduino-cli core install esp32:esp32
   arduino-cli lib install home-assistant-integration
   ```

2. Copy `secrets.example.h` to `secrets.h` and fill in Wi-Fi (2.4GHz) and MQTT broker details. `OTA_PASS` is optional.

3. First flash, over USB with the board plugged into the computer:

   ```sh
   arduino-cli compile --upload .
   ```

   Once this sketch is running the port is a USB host port and the computer no longer sees the board. To flash over USB again, hold BOOT, tap RESET, release BOOT, flash, then press RESET.

4. Later flashes go over Wi-Fi, so the mousepad can stay plugged in:

   ```sh
   arduino-cli compile . && arduino-cli upload -p <board-ip> --protocol network --upload-field password=<OTA_PASS> .
   ```

   The password field is required even when no `OTA_PASS` is set; leave it empty (`password=`).

5. Read the log over telnet. It replays the last 4KB, so the boot is visible even when connecting late:

   ```sh
   nc -4 qck-prism.local 23
   ```

   Without `-4`, macOS `nc` hangs on the `.local` name. A healthy boot prints `WiFi up: <ip>`, `USB: host started`, `MQTT connected`, and once the pad is plugged in `USB: device 1 is 1038:xxxx` and `USB: mousepad connected`. `MQTT connect failed: state 5` (or 4) means the broker rejected the credentials. The same log is on the UART0 TX pin at 115200.

## Files

- `steelseries_mousepad_harness.ino`: Wi-Fi, MQTT, OTA and the Home Assistant entities
- `QckPrism.h`: the USB host side and the mousepad's HID reports
- `NetLog.h`: the UART and telnet log
- `sketch.yaml`: board options and port

## Protocol

Worked out by others from Wireshark captures: [bahorn/QCKPrism](https://github.com/bahorn/QCKPrism) and OpenRGB's [SteelSeriesQCKMatController](https://gitlab.com/CalcProgrammer1/OpenRGB/-/tree/master/Controllers/SteelSeriesController/SteelSeriesQCKMatController). The pad is USB vendor `1038`; reports have no report ID and go to interface 0.

| Command | Report | Payload |
|---|---|---|
| `0E` set colours | feature, 524 bytes | `0E 00 <count> 00`, then 12 bytes per zone: `R G B FF 32 C8 00 00 <zone> 01 00 <zone>` |
| `0B` effects | feature, 524 bytes | Sent as a pair, `0B 00 01 ...` then `0B 00 00 ...`. With no effect data it turns the stored effect off |
| `0C` brightness | output, 64 bytes | `0C 00 <level>` |
| `0D` apply | output, 64 bytes | `0D`, sent after a change |

On connect the sketch sends what the official app sends when it starts: `0D`, `10` (unknown), the empty `0B` pair, then brightness and colours. Colours sent without that opening did not stop the rainbow effect. The pad has no interrupt OUT endpoint, so output reports go over the control endpoint (`SET_REPORT`).

## Notes

- **Any SteelSeries device is accepted**, not a fixed product ID, because the pad sizes have different IDs. The log prints the ID it found.
- **`0D` is required after every colour change** except the first one after the opening sequence; without it the pad accepts the colours but does not show them. It does not look like a flash write: it completes in about 0.2 ms, the same as other reports and also when sent twice in a row, and the pad never restores applied colours after a power cycle. A colour update plus `0D` takes about 1.1 ms.
- **Wi-Fi is required at boot.** `setup()` waits for Wi-Fi indefinitely, and the USB host only starts after it.
- **The USB stack is the ESP-IDF USB Host Library**, not TinyUSB, hence `USBMode=hwcdc`. The core is built with the enumeration filter enabled, so `usb_host_install()` needs a filter callback or no device ever enumerates.
- **The telnet log, OTA and realtime control are unauthenticated** unless `OTA_PASS` is set (which covers OTA only).
