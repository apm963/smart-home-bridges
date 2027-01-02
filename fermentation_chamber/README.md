# fermentation_chamber

A cooling-only fermentation controller: an ESPHome thermostat on a Waveshare ESP32-C6-Zero reads a DS18B20 taped to the fermenter and switches a fridge through a Digital Loggers IoT Relay. It reports to Home Assistant over Zigbee, and the control loop runs on the board with no network at all.

## Status

Tested on the bench (ESPHome 2026.11.0, joined through ZHA), with the spare probe in room air and the IoT Relay wired:

- Temperature readings reach Home Assistant and match the serial log.
- The relay turns on 10 minutes after a reset, to the second, and Fridge Running follows it.
- A setpoint change from Home Assistant takes effect at once and is kept through a power cycle.
- With the probe data wire pulled the failsafe trips in about 2 minutes, and it clears on the first good reading after the wire goes back.
- All four status light colours.

Then in the garage on the real fridge:

- It rejoined Zigbee after the move without pairing again, at LQI 88 to 92 and RSSI -77 dBm.
- A lowered setpoint started the fridge, which then ran its 3-minute minimum to the second.
- The probe reads about 3 °F under the stick-on thermometer on the same wall. Which one is right is not settled, so the setpoint is lowered to suit the warmer one.

Not yet observed: the loop running with the coordinator off, the 10-minute wait after a normal compressor stop, and any of the Home Assistant alerts firing for real.

The board is an ESP32-C6FH8 with 8 MB of flash, whatever the schematic says.

## Wiring

| Part | Connection |
|---|---|
| DS18B20 red | 3V3 |
| DS18B20 black | GND |
| DS18B20 data | GPIO1, with 4.7k from data to 3V3 (a probe breakout marked 472 has it built in) |
| IoT Relay + | GPIO2 |
| IoT Relay - | GND |

GPIO6 and GPIO7 are pads under the board, not holes, so they are not used. The fridge plugs into a "normally OFF" outlet of the relay. The board and relay sit outside the fridge and the probe lead goes through the door gasket.

## Behaviour

- Setpoint 18.5 °C by default. The fridge turns on above setpoint + 0.5 and off below setpoint - 0.5.
- The compressor stays off for at least 10 minutes after it stops and after every reset, and runs for at least 3 minutes.
- Failsafe: four readings in a row (2 minutes) that are missing or outside 0 to 40 °C turn the fridge off and raise Failsafe Tripped. One good reading resumes cooling.
- The setpoint is kept through a reset.
- Every value is sent again each minute, so Home Assistant recovers from a missed report and can alert when the reports stop.

The board's RGB LED shows the state:

| Colour | Meaning |
|---|---|
| Green | Fridge on |
| Yellow | Fridge off, temperature in range |
| Blue | Wants to cool, held off by the compressor timer |
| Blinking red | Failsafe tripped |

## Entities

Each has a fixed Zigbee endpoint. ZHA names them by type, so the endpoint tells them apart.

| Endpoint | Entity | Notes |
|---|---|---|
| 1 | Beer Temp | |
| 2 | Fridge Air Temp | kept for a second probe; reports nothing yet |
| 3 | Setpoint | 10 to 25 °C |
| 4 | Fridge Running | read-only: the relay itself is not on Zigbee |
| 5 | Failsafe Tripped | |
| 6 | Heater Running | kept for a heater output; always off |

A change to this list needs the device removed from the coordinator and paired again.

## Setup

```sh
esphome run fermentation_chamber.yaml --device /dev/cu.usbmodemXXXX
```

There are no credentials. Updates and logs go over USB only. An unpaired board looks for a network for about a minute after power-up and then every 10 minutes, so turn on "add device" in ZHA or Zigbee2MQTT and then power-cycle it.

## Home Assistant alerts

`home_assistant/fermenter.yaml` is a Home Assistant package with six phone alerts: failsafe tripped and cleared, too warm, too cold, not reporting, and fridge running for 2 hours. Its header says how to load it and what to change.

ZHA records no report time for a value that did not change, so the once-a-minute report cannot be used as a heartbeat there. "Not reporting" fires when the temperature has not moved at all for 90 minutes.
