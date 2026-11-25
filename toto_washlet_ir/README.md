# toto_washlet_ir

An infrared remote for a Toto Washlet S7A, controlled from Home Assistant. The board replays codes learned from the Washlet's own remote and shows up in Home Assistant as the "Toto Washlet" ESPHome device.

Unlike the other projects here, this one is an [ESPHome](https://esphome.io/) config, not an Arduino sketch.

- **Board:** ESP32 dev board with an ESP32-WROOM-32D (ESP32-D0WD-V3, 4MB flash)
- **Tested with:** ESPHome 2026.11.0
- **Tested Washlet:** Toto S7A. Both buttons were confirmed on it: it beeps long for off and short for on.

## Entities

| Entity | Type | Toto command |
|---|---|---|
| Auto Lid On | button | `0x9C` |
| Auto Lid Off | button | `0x5C` |

The remote's single "auto lid open" button alternates between these two codes, so Home Assistant gets a definite on and off. Infrared is one-way: a press cannot confirm the Washlet received it.

## Hardware

| Part | Connection |
|---|---|
| TSAL6200 IR LED | Anode to `5V` through 33 Ω; cathode to the 2N7000 drain |
| 2N7000 | Source to GND; gate to GPIO 25, with 10 kΩ from gate to GND. Flat face towards you, legs down: source, gate, drain |
| TSOP38238 IR receiver | OUT to GPIO 26, GND, VS to `3V3`. Lens towards you: OUT, GND, VS |

The receiver is only needed for learning codes and can be left off afterwards.

The LED peaks at roughly 100 mA. The 2N7000 is only guaranteed to switch fully at 4.5 V on the gate, so an individual part may not work from the ESP32's 3.3 V; test one by touching its gate to `3V3` and checking the LED through a phone camera.

## Setup

1. Install ESPHome: `brew install esphome`.

2. Copy `secrets.example.yaml` to `secrets.yaml` and fill it in.

3. First flash, over USB:

   ```sh
   esphome run toto_washlet_ir.yaml --device /dev/cu.usbserial-0001
   ```

4. Later flashes and the log go over Wi-Fi:

   ```sh
   esphome run toto_washlet_ir.yaml --device toto-washlet-ir.local
   esphome logs toto_washlet_ir.yaml --device toto-washlet-ir.local
   ```

5. In Home Assistant the device is discovered under Settings → Devices & services. It asks for the `api_key` from `secrets.yaml`.

## Learning more codes

With the receiver connected, point the Washlet's remote at it and press a button while reading the log. Each press prints lines like:

```
Received Toto data: rc_code_1=0x0, rc_code_2=0x0, command=0x9C
```

Add a button with `remote_transmitter.transmit_toto` and that command. The remote sends each frame three times, and so does ESPHome by default.

Stop was captured once and sent three different frames in a row (`rc_code_1=0xA, rc_code_2=0xA, command=0xDA`, then `command=0x00`, then `command=0xCE`). Which of them is needed has not been worked out, and it has not been replayed.

To see signals that are not Toto frames, set `dump: all` on the receiver.

## Files

- `toto_washlet_ir.yaml`: the ESPHome config
- `secrets.example.yaml`: template for the gitignored `secrets.yaml`

## Notes

- **The receiver sees phantom pulses** of about 5 ms while the board boots and joins Wi-Fi, most likely noise on its supply. They never decode as a Toto frame.
- **A transmission swamps the receiver**, so a remote press that lands during one of the board's own sends is lost.
- **The board hears itself:** every send is also logged as a received Toto frame when the receiver is connected, which makes a handy self-test.
