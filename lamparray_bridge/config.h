// config.h — what the PC sees and where each lamp goes. Included by Targets.h.

#pragma once

// USB identity. 1209:0001 is a pid.codes ID reserved for private testing; any ID works as long as
// no other device of yours uses it, because Windows remembers a device's layout by these.
#define USB_VID 0x1209
#define USB_PID 0x0001
#define USB_MANUFACTURER "microcontroller-misc"
#define USB_PRODUCT "LampArray Bridge"

// How Windows files the device: 1 keyboard, 2 mouse, 3 game controller, 4 peripheral, 5 scene (room lighting),
// 6 notification, 7 chassis, 8 wearable, 9 furniture, 10 art
#define LAMP_ARRAY_KIND 5

// Lamp IDs run through this table in order. Columns:
//   kind, address, lamps, first LED, LED count, smooth, first lamp's position {x, y, z} in mm, last lamp's position
// Changing the lamp count or positions changes what the PC enumerated: replug the board afterwards.
static const Target TARGETS[] = {
  { TargetWled, "wled-9aaadc.local", 110, 0, 110, false, { 0, 0, 0 }, { 1100, 0, 0 } },

  // A longer strip shown to the PC as 30 lamps, blended across 300 LEDs:
  // { TargetWled, "192.168.1.50", 30, 0, 300, true, { 0, 500, 0 }, { 3000, 500, 0 } },

  // A light that is not a WLED: one lamp whose colour is published as "r,g,b" whenever it changes.
  // This is the RGB command topic of an ArduinoHA light, e.g. a zone of steelseries_mousepad_harness:
  // { TargetMqtt, "aha/<device id>/zone1/rgb_cmd_t", 1, 0, 0, false, { 400, 0, 100 }, { 400, 0, 100 } },
};
