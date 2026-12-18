# usb_power_switch

Two USB power switches controlled from Home Assistant. Each one sits across the button of a dumb inline USB on/off toggle and connects or cuts the 5V line to a USB device, while the data lines pass straight through. The board shows up in Home Assistant as the "USB Power Switch" ESPHome device.

It replaces two Zigbee USB adaptors that sat behind a USB switch shared by two computers. They lost power on every changeover, and as Zigbee routers they took part of the mesh down with them. This board is a Wi-Fi station on its own supply, so nothing else depends on it.

Like `toto_washlet_ir`, this is an [ESPHome](https://esphome.io/) config, not an Arduino sketch.

- **Board:** Waveshare ESP32-S3-Zero (ESP32-S3FH4R2, 4MB flash)
- **Tested with:** ESPHome 2026.11.0, compile only. It has not been flashed and the circuit has not been built yet.

## Entities

| Entity | Type | Pin |
|---|---|---|
| Microphone | switch | GPIO 4 |
| Speakers | switch | GPIO 5 |

Both come back in their last state after a reboot, and on if there is none saved.

## Hardware

One of these per switch. The board is powered from an always-on USB supply, not from the switched USB port.

| Part | Connection |
|---|---|
| PC817C optocoupler, LED side | Anode (pin 1) to the GPIO through 1 kΩ; cathode (pin 2) to the board's GND |
| PC817C, transistor side | Collector (pin 4) to the AO3401 gate; emitter (pin 3) to USB GND |
| AO3401 P-channel MOSFET | Source to the computer side of the toggle's button (5V in); drain to the device side (5V out); 100 kΩ from gate to source |

The optocoupler keeps the board's supply isolated from the USB ground, which avoids a ground loop through the audio devices. Do not join the two grounds.

The AO3401 must face the right way: with source and drain swapped, its body diode conducts and the device never turns off. The SOT-23 marking is `A19T`; `A09T` is the N-channel AO3400 and will not work.

With the MOSFET across the button, leave the button off to let the board control power. Pressing it on is a manual override.

Before soldering, check with a multimeter that the toggle's button breaks the 5V line and not ground, and that D+ and D- run straight through.

## Setup

1. Install ESPHome: `brew install esphome`.

2. Copy `secrets.example.yaml` to `secrets.yaml` and fill it in.

3. First flash, over USB. If the upload cannot connect, hold BOOT, tap RESET, release BOOT, then press RESET again after flashing.

   ```sh
   esphome run usb_power_switch.yaml --device /dev/cu.usbmodem1101
   ```

4. Later flashes and the log go over Wi-Fi:

   ```sh
   esphome run usb_power_switch.yaml --device usb-power-switch.local
   esphome logs usb_power_switch.yaml --device usb-power-switch.local
   ```

5. In Home Assistant the device is discovered under Settings → Devices & services. It asks for the `api_key` from `secrets.yaml`.

## Files

- `usb_power_switch.yaml`: the ESPHome config
- `secrets.example.yaml`: template for the gitignored `secrets.yaml`

## Notes

- **A reboot cuts both devices for a moment.** The pins float until the saved state is restored, so an OTA update or power loss disconnects the microphone and speakers briefly. For the same reason the config turns off ESPHome's reboot when Home Assistant or Wi-Fi is unreachable.
- **Another board:** change `board` and `flash_size` under `esp32:`, and pick two pins that are not strapping pins.
