# toto_washlet_ir

An infrared remote for a Toto Washlet S7A, controlled from Home Assistant. The board replays codes learned from the Washlet's own remote and shows up in Home Assistant as the "Toto Washlet" ESPHome device. It also flushes the toilet, with a servo that lifts the flapper chain in the tank, either from Home Assistant or when the seat's own flush buttons are pressed.

Unlike the other projects here, this one is an [ESPHome](https://esphome.io/) config, not an Arduino sketch.

- **Board:** ESP32 dev board with an ESP32-WROOM-32D (ESP32-D0WD-V3, 4MB flash)
- **Tested with:** ESPHome 2026.11.0
- **Tested Washlet:** Toto S7A. Both lid buttons were confirmed on it: it beeps long for off and short for on.
- **Flush:** installed with a DS3225 lifting the flapper chain. Full and half flush were both tested end to end in the tank, and on the bench from the Home Assistant buttons and from the seat's own buttons through the optocouplers.

## Entities

| Entity | Type | Action |
|---|---|---|
| Full Flush | button | Lifts the flapper chain to the full position, holds, and releases |
| Half Flush | button | The same, to the half position and for the half hold time |
| Full Flush Position | number | How far the servo lifts for a full flush: 0 to 100% of its travel, default 50% |
| Full Flush Hold Time | number | How long it holds there: 0.5 to 10 s, default 1 s |
| Half Flush Position | number | Lift for a half flush: 0 to 100%, default 25% |
| Half Flush Hold Time | number | Hold for a half flush: 0.5 to 10 s, default 3 s |
| Flush Cooldown | number | How long after a flush before Home Assistant can start another: 5 to 600 s, default 60 s |
| Seat Full Flush | binary sensor | On while the seat signals a full flush; starts one |
| Seat Half Flush | binary sensor | On while the seat signals a half flush; starts one |
| Auto Lid | switch | Sends `0x9C` for on and `0x5C` for off |
| Auto Flush | switch | Sends `0xDC` for on and `0x3C` for off |
| Warm Water Temperature | number | 0 (off) to 5. Sends the temperature frame |
| Seat Temperature | number | 0 (off) to 5. The same frame carries both temperatures |
| Drying Temperature | number | 1 to 5 |
| Auto Energy Saver | number | 0 off, 1 Auto energy saver, 2 Auto energy saver+ |
| Timer Energy Saver | number | Hours: 0 (off), 6 or 9 |
| Send Code | number | Sends any frame, see below |
| Last Code | sensor | The last frame heard, from the remote or the board itself, then back to 0 |

On Zigbee the two flush buttons are switches that turn themselves back off, as Zigbee has no button.

Infrared is one-way, so the board cannot ask the Washlet for its settings. The switches and numbers above hold the last value sent, and the receiver keeps them in step with the Washlet's own remote: a press there that the board hears updates the matching entity. A press it does not hear leaves that entity wrong until the setting is next changed.

Send Code covers everything else in [Remote codes](#remote-codes). Its value read as four hex digits is `rc_code_1`, `rc_code_2` and the two-digit command: `0x000E` (14) opens or closes the lid, and `0x2C80` (11392) is a rear wash at pressure 3 and position 3. A button that sends two frames, like Stop, takes two writes. Last Code packs what it hears the same way, so Home Assistant can react to any button on the remote.

`home_assistant/toto_washlet.yaml` is a Home Assistant package that puts names on the commands with no setting to keep: a script that writes one or more codes to Send Code, and thirteen buttons that call it (lid, seat, Stop, the four washes, dry, oscillate, pulsate, power deodorizer, wand clean and bowl mist). The file says how to load it. It runs on the author's Home Assistant, where Stop was pressed and sent both its frames; the wash, dry and cleaning buttons were not pressed.

The settings, Send Code and Last Code were tested on the Zigbee build. The Wi-Fi builds compile with them but have not been run since they were added.

A full flush only has to knock the flapper open, so its hold is short. A half flush holds the flapper part way up, like a partial press of the handle, and lets water through for as long as it is held. The number entities are kept across reboots. With the default servo range, 1% of travel is about 2.4°.

A flush requested during another flush is ignored. The buttons are also ignored during the cooldown, with a warning in the log, so a runaway automation cannot empty the tank over and over. The seat inputs are not: a press on the seat's remote always flushes. A reboot clears a cooldown in progress. The rest position is the `flush_rest_position` substitution at the top of the board's config. `flush_direction` beside it sets which way the servo turns to lift: 1 or -1, to suit how it is mounted.

## Hardware

| Part | Connection |
|---|---|
| TSAL6200 IR LED | Anode to `5V` through 33 Ω; cathode to the 2N7000 drain |
| 2N7000 | Source to GND; gate to GPIO 25, with 10 kΩ from gate to GND. Flat face towards you, legs down: source, gate, drain |
| TSOP38238 IR receiver | OUT to GPIO 26, GND, VS to `3V3`. Lens towards you: OUT, GND, VS |
| DS3225 servo | Signal to GPIO 27; power from its own 5 to 6 V, 3 A supply with 470 to 1000 µF across it at the servo; supply GND joined to the board's GND |
| Seat flush port | One pin through 10 kΩ to two PC817C optocouplers with their LEDs back to back (pin 1 of each to pin 2 of the other); the other port pin to the far side of the pair |
| PC817C outputs | Emitters (pin 3) to GND. Collector (pin 4) of the one that lights on a full flush to GPIO 32, the other to GPIO 33 |

The receiver is only needed for learning codes and can be left off afterwards.

The seat's flush port puts out 25 V for one second: one polarity for a full flush, the reverse for a half flush, measured on an S7A. The optocouplers keep that voltage away from the board, and each LED protects the other from reverse voltage. If the two flushes come out swapped, swap the port's two wires.

Do not power the servo from the board's `5V` pin: it draws a couple of amps in bursts. Sharing one 5 V supply between the board and the servo was tried on a breadboard and the board browned out whenever the servo started. Mount it above the waterline, with a little slack in the chain at rest so the flapper seats and the manual handle still works.

The LED peaks at roughly 100 mA. The 2N7000 is only guaranteed to switch fully at 4.5 V on the gate, so an individual part may not work from the ESP32's 3.3 V; test one by touching its gate to `3V3` and checking the LED through a phone camera.

## Circuit board

`pcb/` holds a two-layer, through-hole board for the whole circuit, 72 × 54 mm, drawn in KiCad 10. A rev 1 board has been built and is in use on an S7A: IR send and receive, the servo flush and both seat flush inputs all work on it. It was built with a XIAO ESP32-C6 soldered straight in, a 1N5817 in D1 and a 10 µF electrolytic in C3. Its radio is weak, though, and the files here are rev 2, which has not been made: see [Radio range](#radio-range).

The board takes a Seeed Studio XIAO ESP32-C3 in place of the dev board above, and runs from one 5 V, 3 A supply. The XIAO goes on two 1×7 sockets, or its own pin headers can be soldered straight into the board. Its USB socket sits flush with the top edge of the board, so a cable's plug clears the board either way. The XIAO ESP32-C6 and ESP32-S3 share the footprint.

The IR LED lies flat and the receiver stands upright, both facing out of the left edge. `toto_washlet_ir_xiao_c3.yaml` and `toto_washlet_ir_xiao_c6.yaml` are the configs for a XIAO ESP32-C3 and ESP32-C6 on this board, with the pins below. The C6 one ran on the built board, which now runs the Zigbee one; the C3 one compiles but has not been run on hardware. An S3 would need its own file with its board and pins.

The XIAO ESP32-C6's red LED is the battery charge light and goes out about 30 seconds after power-up with no battery, which is not a fault.

| Function | XIAO pin | C3 | C6 | S3 |
|---|---|---|---|---|
| IR LED drive | D1 | GPIO 3 | GPIO 1 | GPIO 2 |
| IR receiver | D2 | GPIO 4 | GPIO 2 | GPIO 3 |
| Servo signal | D3 | GPIO 5 | GPIO 21 | GPIO 4 |
| Seat full flush | D4 | GPIO 6 | GPIO 22 | GPIO 5 |
| Seat half flush | D5 | GPIO 7 | GPIO 23 | GPIO 6 |

It differs from the hand-wired circuit in three places: a 1N5817 and 470 µF feed the XIAO's 5 V pin (Seeed requires the diode, and together they carry the XIAO through the servo's dips), the IR LED runs from that same protected rail, and the IR receiver's supply is filtered by 100 Ω and 10 µF, as its datasheet recommends. The filter is optional: a wire link in place of R4 and no C3 gives the hand-wired circuit.

| Ref | Part |
|---|---|
| U1 | Seeed Studio XIAO ESP32-C3. Two 1×7 2.54 mm sockets are optional |
| U2, U3 | PC817C optocoupler, DIP-4 |
| U4 | TSOP38238 IR receiver |
| D1 | 1N5817 Schottky diode |
| D2 | TSAL6200 IR LED, 5 mm, legs bent 90° so it lies flat with its tip at the board edge |
| Q1 | 2N7000 |
| R1 | 33 Ω, ¼ W |
| R2, R3 | 10 kΩ, ¼ W |
| R4 | 100 Ω, ¼ W |
| C1 | 1000 µF 16 V electrolytic, 10 mm diameter, 5 mm pitch |
| C2 | 470 µF 16 V electrolytic, 8 mm diameter, 3.5 mm pitch |
| C3 | 10 µF leaded ceramic, 5 mm pitch, or an electrolytic of 6.3 V or more with its positive leg in the pad nearer U4 (the footprint has no polarity mark) |
| J1, J2 | 2-way 5.08 mm screw terminal, or wires soldered into the holes |
| J3 | 1×3 2.54 mm pin header for the servo: GND, +5 V, signal |

### Radio range

The rev 1 board has ground copper on both layers under the whole XIAO, its onboard antenna included, and the built one has a weak radio. Readings from it, at the toilet unless noted:

| Radio | Result |
|---|---|
| Wi-Fi, at a desk | -68 dB |
| Wi-Fi | -70 to -79 dB on a good run; once took minutes to join; later the same evening it heard no network at all in about 50 scans, with the antenna switch set either way and after a full flash erase |
| Zigbee, with a router beside it | joins in seconds; ZHA reports RSSI -65, LQI 140 |

The ground under the antenna is the likely cause, but that was not proven, and why Wi-Fi went from weak to deaf in one evening is not known.

Rev 2 clears all copper, tracks included, from under the end of the XIAO away from its USB socket and for 4.5 mm past it. **N.B. rev 2 has not been made or tested.** It passes the same KiCad checks as rev 1, but the board was routed again to make room, so it is unproven as a whole, and there is no measurement showing that the clear area fixes the range: the antenna still sits inside the board with ground on three sides. Rev 1, the one that was built, is in the git history at commit `168ddc9`.

On either revision an antenna on the XIAO's U.FL socket avoids the onboard antenna altogether; the C6 configs say how to select it. That has not been tried either.

To order boards, upload `pcb/toto_washlet_ir-gerbers.zip` to JLCPCB or any other fab: two layers, 1.6 mm, everything else at its default. `pcb/schematic.pdf`, `pcb/board.png` and `pcb/board_top.png` show the schematic and the board without opening KiCad.

The schematic and board were generated by the scripts in `pcb/tools/`, which place the parts, route the board and run KiCad's checks (macOS paths, KiCad 10): `sh build.sh <work folder>`, then `sh export.sh <work folder> <pcb folder>`. A rebuild overwrites the KiCad files, so a change made by hand in KiCad has to be carried into the scripts or it is lost.

J2 pin 1 is the seat port pin that goes positive on a full flush. There is no copper pour around the seat port side of the optocouplers, and nothing on that side connects to the rest of the board.

## Enclosure

`enclosure/` holds a printable case for the circuit board: a base and a lid, 77 × 59 × 32 mm, held by four M3 × 10 or M3 × 12 screws. It has not been printed yet: both parts were only checked against a 3D model of the populated board.

The screws go in from underneath, through the base and the board's mounting holes, and thread into the lid's pillars, which clamps the board between the two parts. Print `base.stl` as it stands and `lid.stl` as exported, roof down, without supports. The case has openings for the IR LED and receiver on the left, the XIAO's USB-C socket at the top, the two pairs of wires at the bottom and the servo cable on the right.

`enclosure.scad` is the OpenSCAD source. `xiao_mount` narrows the USB opening to a XIAO on sockets or one soldered straight in (the default fits both), and `heat_set_inserts` sizes the pillars for M3 heat-set inserts where the screws would otherwise cut their own thread. `above` is the room over the board, 23 mm by default.

## Setup

Pick the config for the board and the radio. Wi-Fi is the better choice wherever the signal is good enough: it has updates and logs over the network and real buttons in Home Assistant. Zigbee is for a spot with poor Wi-Fi and a Zigbee router near, and only the ESP32-C6 has the radio for it.

| Board | Wi-Fi | Zigbee |
|---|---|---|
| ESP32-WROOM dev board | `toto_washlet_ir.yaml` | |
| XIAO ESP32-C3 on the circuit board | `toto_washlet_ir_xiao_c3.yaml` | |
| XIAO ESP32-C6 on the circuit board | `toto_washlet_ir_xiao_c6.yaml` | `toto_washlet_ir_xiao_c6_zigbee.yaml` |

The steps below are for Wi-Fi, with the dev board's file as the example. [Zigbee](#zigbee) has its own.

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

For a XIAO ESP32-C3 on the circuit board, use `toto_washlet_ir_xiao_c3.yaml` in the same commands, or `toto_washlet_ir_xiao_c6.yaml` for an ESP32-C6. The first flash goes over the XIAO's USB-C port, which shows up as `/dev/cu.usbmodem` followed by a number (`ls /dev/cu.usbmodem*`):

```sh
esphome run toto_washlet_ir_xiao_c3.yaml --device /dev/cu.usbmodem101
```

All the Wi-Fi configs build the same device, `toto-washlet-ir`, with the same entities, so a XIAO board takes the place of the dev board in Home Assistant and the two should not be powered at the same time.

If a new XIAO's port drops off a few seconds after it is plugged in, hold BOOT while plugging it in and flash it then.

Home Assistant ties the device to the board's MAC address, so after a swap the entities stay unavailable until the device is reconfigured: under Settings → Devices & services → ESPHome, reconfigure it with the same host name and choose to migrate to the new hardware, which keeps the entities. The flush positions, hold times and cooldown are stored on the board, so a new one starts from the defaults and they have to be set again.

### Zigbee

`toto_washlet_ir_xiao_c6_zigbee.yaml` runs on the built board, joined through ZHA. Every entity was used from Home Assistant, the seat's own flush buttons work, and presses on the Washlet's remote showed up on the switches and numbers within a second.

1. Install ESPHome as above. No `secrets.yaml` is needed.

2. Flash over USB. Every later flash goes over USB too, and so does the log:

   ```sh
   esphome run toto_washlet_ir_xiao_c6_zigbee.yaml --device /dev/cu.usbmodem101
   ```

3. Put ZHA or Zigbee2MQTT into pairing mode. A board with no network looks for one for a short while after power-up and then every ten minutes, so power-cycle it to make it try at once.

It differs from the Wi-Fi version in three ways:

- **Switches, not buttons:** Zigbee has no button, so Full Flush and Half Flush are switches that turn themselves back off after a second. ZHA names every switch just "Switch", so each has a fixed endpoint to tell them apart when renaming them in Home Assistant: 3 Full Flush, 4 Half Flush, 5 Auto Lid, 6 Auto Flush. The numbers and the sensor arrive with their names.
- **No ESPHome device:** it joins as a Zigbee device with new entities, so it does not take over from a Wi-Fi board in Home Assistant, and automations have to be pointed at the new entities.
- **An end device:** it does not relay for other Zigbee devices unless `router: true` is set in `zigbee.yaml`.

To go back to Wi-Fi, flash the Wi-Fi file over USB.

## Remote codes

Every button on the S7A's remote, captured with the board's receiver on 2026-12-29 and written the way ESPHome logs them. A field that is not given is `0x0`. Sent back from the board, the Washlet obeyed every one that was tried: Stop, both open/close buttons, Auto open/close, Auto flushing and the temperature frame. The rest were not tried. The button names are the ones in [Toto's manual](https://www.totousa.com/filemanager_uploads/product_assets/OwnersManual/D07G50_SW4725_SW4735_EN_IM.pdf) (pages 22 to 25).

| Button | `command` | Notes |
|---|---|---|
| Power | `0xA3` | The same for on and off. The manual says to hold it for 3 seconds |
| Stop | `0xDA`, then `0x00` | Two frames per press. The `0xDA` has `rc_code_1` and `rc_code_2` both `0xA`, whatever the settings are |
| Rear washing | `0x80` | Carries the pressure and wand position, see below |
| Rear soft washing | `0xA8` | Second press of the same button. Carries them too |
| Front washing | `0x40` | Carries them too |
| Wide front washing | `0x91` | Second press of the same button. Carries them too |
| Warm air drying | `0xC0` | |
| Pulsating washing | `0xE0` | The same on every press |
| Oscillating washing | `0x60`, then `0x10` | Two frames per press, the same on every press |
| Power deodorizer | `0x7C` | The same on every press |
| Wand CLEAN (front) | `0x11` | |
| Full flush | `0xB0` | |
| Light flush | `0x88` | |
| Unnamed button between Light flush and the seat button | `0xB6` | Not in the manual |
| Opening and closing the toilet seat | `0xF6` | The same for open and close |
| Opening and closing the toilet lid | `0x0E` | The same for open and close |
| Wand cleaning (back) | `0x74` | |
| Manual spray | `0x59` | |
| Toilet scrub | `0x12` | The manual says the S7A does not use it |
| Auto clean | `0x3D` | The manual says the S7A does not use it |
| Auto open/close | `0x9C` on, `0x5C` off | |
| Auto flushing | `0xDC` on, `0x3C` off | |
| Auto energy saver | `0x34` saver, `0x2A` saver+, `0xB4` off | |
| Setting confirmation | none | Only lights the remote |
| The two blank buttons on the back | none | |

The remote keeps the settings itself and sends the level it has moved to, not "up" or "down":

| Button | `command` | Field | Values |
|---|---|---|---|
| Warm water temperature | `0xEC` | `rc_code_1` | off `0x0`, 1 `0x8`, 2 `0xA`, 3 `0x1`, 4 `0x9`, 5 `0xD` |
| Toilet seat temperature | `0xEC` | `rc_code_2` | The same values. One frame carries both temperatures |
| Drying air temperature | `0x1C` | `rc_code_1` | 1 `0x8`, 2 `0x4`, 3 `0xC`, 4 `0x2`, 5 `0xA`. It has no off |
| Water pressure | `0x20` | `rc_code_1` | 1 `0x4`, 2 `0xC`, 3 `0x2`, 4 `0xA`, 5 `0x6` |
| Wand position | `0xA0` | `rc_code_2` | 1 `0x8`, 2 `0x4`, 3 `0xC`, 4 `0x2`, 5 `0xA`. [▼] lowers the number and draws the wand back toward the tank; [▲] moves it toward the front |
| Timer energy saver | `0x68` | `rc_code_1` | 6 hours `0x6`, 9 hours `0x9`, off `0x0` |
| Personal setting | `0xD5` | `rc_code_1` | Person 1 `0x0`, 2 `0x4`, 3 `0xC`, 4 `0x2`. Two more frames follow, see below |

- **The wash commands carry the pressure and position:** `rc_code_1` is the pressure and `rc_code_2` the wand position, with the values above. `0x80` with `0x2` and `0xC` is a rear wash at pressure 3, position 3.
- **Personal setting sends three frames:** `0xD5` with the person, then `0x95` with that person's pressure in `rc_code_1` and wand position in `rc_code_2`, then `0x55` with their warm water temperature in `rc_code_1`, all with the values above. This was checked by saving pressure 5, position 1 and water level 1 to person 4, which then sent `0x95` with `0x6` and `0x8`, and `0x55` with `0x8`, while the other three kept the defaults.
- **The remote forgets pressure and position:** both go back to 3 once it has been left alone, seen here within six and a half minutes. The manual gives 5 minutes at most, and has a setting that keeps them (page 44).
- **A first press can be silent:** on the buttons with lights on the back, a press while the lights are dark only lights them. Pressure and wand position send on every press, and a press at either end sends the end value again.
- **`0xCE` is unexplained:** it followed Stop in two earlier captures and came from no button in this one.

## Learning more codes

With the receiver connected, point the Washlet's remote at it and press a button while reading the log. Each press prints lines like:

```
Received Toto data: rc_code_1=0x0, rc_code_2=0x0, command=0x9C
```

Add a button with `remote_transmitter.transmit_toto` and that command. The remote sends each frame three times, and so does ESPHome by default.

Every button on the S7A's remote is already listed under [Remote codes](#remote-codes).

To see signals that are not Toto frames, set `dump: all` on the receiver.

## Files

- `toto_washlet_ir.yaml`: the ESPHome config for the ESP32-WROOM dev board
- `toto_washlet_ir_xiao_c3.yaml`: the same for a XIAO ESP32-C3 on the circuit board; compiles, not yet run on hardware
- `toto_washlet_ir_xiao_c6.yaml`: the same for a XIAO ESP32-C6; ran on the built board
- `toto_washlet_ir_xiao_c6_zigbee.yaml`: the XIAO ESP32-C6 on Zigbee in place of Wi-Fi; runs on the built board
- `common.yaml`: the device itself, shared by all of them; each board file only sets the board and its pins and picks a radio
- `wifi.yaml`: Wi-Fi, the ESPHome API and the flush buttons
- `zigbee.yaml`: Zigbee, with switches in place of the buttons
- `toto_codes.h`: the level values the temperature frames use
- `home_assistant/toto_washlet.yaml`: a Home Assistant package with named buttons for the stateless commands
- `secrets.example.yaml`: template for the gitignored `secrets.yaml`
- `pcb/`: the KiCad project, with Gerbers ready to upload, a schematic PDF and a render of the board
- `enclosure/`: the printable case, as OpenSCAD source and STL files

## Notes

- **The receiver sees phantom pulses** of about 5 ms while the board boots and joins Wi-Fi, most likely noise on its supply. They never decode as a Toto frame.
- **A transmission swamps the receiver**, so a remote press that lands during one of the board's own sends is lost.
- **The board hears itself:** every send is also logged as a received Toto frame when the receiver is connected, which makes a handy self-test.
- **The servo returns to rest on every boot**, then stops being driven. A reset in the middle of a flush would otherwise leave the flapper held open and the toilet running. A power cut mid-flush is not covered until power returns.
