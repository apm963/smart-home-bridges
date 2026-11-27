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
// Positions: x runs left to right, y from the back of the desk towards you, z down; none may be negative.
// Here the origin is the back left corner of the desk.
// A changed layout shows up on the PC as a new device (see the serial number in the sketch).
// The two live rows are the author's desk (a WLED strip and the mousepad of steelseries_mousepad_harness);
// replace them with your own lights.
static const Target TARGETS[] = {
  // Strip along the back of the desk, 48" long. LED 0 is at the right end, next to the PC.
  { TargetWled, "wled-9aaadc.local", 116, 0, 116, false, { 1219, 0, 0 }, { 0, 0, 0 } },

  // Mousepad (steelseries_mousepad_harness takes DDP like a WLED): pixel 0 is the bottom zone, pixel 1 the top.
  // 13" x 11", its right edge 10" left of the strip's right end and its top edge 8" in front of the strip.
  { TargetWled, "qck-prism.local", 2, 0, 2, false, { 800, 413, 0 }, { 800, 273, 0 } },

  // A longer strip shown to the PC as 30 lamps, blended across 300 LEDs:
  // { TargetWled, "192.168.1.50", 30, 0, 300, true, { 0, 500, 0 }, { 3000, 500, 0 } },

  // A light that takes neither: one lamp whose colour is published as "r,g,b" whenever it changes,
  // e.g. to the RGB command topic of an ArduinoHA light:
  // { TargetMqtt, "aha/<device id>/<light id>/rgb_cmd_t", 1, 0, 0, false, { 400, 0, 100 }, { 400, 0, 100 } },
};
