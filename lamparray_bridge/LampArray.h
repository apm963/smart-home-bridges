// LampArray.h — the USB side: a HID LampArray device (HID Usage Tables 1.4, Lighting and
// Illumination page 0x59), which is what Windows Dynamic Lighting drives.
// The host reads the lamp count and each lamp's position, takes control by clearing AutonomousMode,
// then sends colours as multi updates (a list of lamps) or range updates (a run of lamps). Updates
// are staged until one arrives with the Complete flag, and that makes a frame.

#pragma once

#include "USB.h"
#include "USBHID.h"

#define LAMP_MULTI_MAX 10             // lamps per multi update: 3 + 6 per lamp must fit TinyUSB's 64-byte report buffer
#define LAMP_MIN_INTERVAL_US 16000    // fastest the host may send frames
#define LAMP_LATENCY_US 20000         // advertised delay between an update and the light changing
#define LAMP_PURPOSE_ACCENT 0x02

enum {
  ReportArrayAttributes = 1,  // get: lamp count, bounding box, kind, min update interval
  ReportLampRequest,          // set: which lamp the next response describes
  ReportLampResponse,         // get: one lamp's attributes; moves on to the next lamp by itself
  ReportMultiUpdate,          // set: up to LAMP_MULTI_MAX lamp IDs and colours
  ReportRangeUpdate,          // set: one colour for lamps start..end
  ReportControl,              // set: AutonomousMode
};

#define LAMP_U16_MAX 0x15, 0x00, 0x27, 0xFF, 0xFF, 0x00, 0x00  // Logical Min 0, Max 65535
#define LAMP_U31_MAX 0x15, 0x00, 0x27, 0xFF, 0xFF, 0xFF, 0x7F  // Logical Min 0, Max 2^31-1
#define LAMP_U8_MAX 0x15, 0x00, 0x26, 0xFF, 0x00               // Logical Min 0, Max 255
#define LAMP_RGBI 0x09, 0x51, 0x09, 0x52, 0x09, 0x53, 0x09, 0x54  // Usages Red, Green, Blue, Intensity update channel

static const uint8_t lampArrayDescriptor[] = {
  0x05, 0x59,  // Usage Page (Lighting and Illumination)
  0x09, 0x01,  // Usage (LampArray)
  0xA1, 0x01,  // Collection (Application)

  0x85, ReportArrayAttributes,
  0x09, 0x02,  // Usage (LampArrayAttributesReport)
  0xA1, 0x02,  // Collection (Logical)
  0x09, 0x03,  //   Usage (LampCount)
  LAMP_U16_MAX, 0x75, 0x10, 0x95, 0x01, 0xB1, 0x03,  // 1 x 16 bits, Feature (Const, Var)
  0x09, 0x04, 0x09, 0x05, 0x09, 0x06,  // Usages (BoundingBoxWidth, Height, Depth InMicrometers)
  0x09, 0x07, 0x09, 0x08,              // Usages (LampArrayKind, MinUpdateIntervalInMicroseconds)
  LAMP_U31_MAX, 0x75, 0x20, 0x95, 0x05, 0xB1, 0x03,  // 5 x 32 bits, Feature (Const, Var)
  0xC0,

  0x85, ReportLampRequest,
  0x09, 0x20,  // Usage (LampAttributesRequestReport)
  0xA1, 0x02,
  0x09, 0x21,  //   Usage (LampId)
  LAMP_U16_MAX, 0x75, 0x10, 0x95, 0x01, 0xB1, 0x02,  // 1 x 16 bits, Feature (Data, Var)
  0xC0,

  0x85, ReportLampResponse,
  0x09, 0x22,  // Usage (LampAttributesResponseReport)
  0xA1, 0x02,
  0x09, 0x21,  //   Usage (LampId)
  LAMP_U16_MAX, 0x75, 0x10, 0x95, 0x01, 0xB1, 0x02,
  0x09, 0x23, 0x09, 0x24, 0x09, 0x25,  // Usages (PositionX, Y, Z InMicrometers)
  0x09, 0x27, 0x09, 0x26,              // Usages (UpdateLatencyInMicroseconds, LampPurposes)
  LAMP_U31_MAX, 0x75, 0x20, 0x95, 0x05, 0xB1, 0x02,
  0x09, 0x28, 0x09, 0x29, 0x09, 0x2A, 0x09, 0x2B,  // Usages (Red, Green, Blue, Intensity LevelCount)
  0x09, 0x2C, 0x09, 0x2D,                          // Usages (IsProgrammable, InputBinding)
  LAMP_U8_MAX, 0x75, 0x08, 0x95, 0x06, 0xB1, 0x02,
  0xC0,

  0x85, ReportMultiUpdate,
  0x09, 0x50,  // Usage (LampMultiUpdateReport)
  0xA1, 0x02,
  0x09, 0x03,  //   Usage (LampCount)
  0x15, 0x00, 0x25, LAMP_MULTI_MAX, 0x75, 0x08, 0x95, 0x01, 0xB1, 0x02,
  0x09, 0x55,  //   Usage (LampUpdateFlags)
  0x15, 0x00, 0x25, 0x01, 0x75, 0x08, 0x95, 0x01, 0xB1, 0x02,
  0x09, 0x21,  //   Usage (LampId)
  LAMP_U16_MAX, 0x75, 0x10, 0x95, LAMP_MULTI_MAX, 0xB1, 0x02,
  LAMP_RGBI, LAMP_RGBI, LAMP_RGBI, LAMP_RGBI, LAMP_RGBI,  // one set of usages per lamp: LAMP_MULTI_MAX of them
  LAMP_RGBI, LAMP_RGBI, LAMP_RGBI, LAMP_RGBI, LAMP_RGBI,
  LAMP_U8_MAX, 0x75, 0x08, 0x95, LAMP_MULTI_MAX * 4, 0xB1, 0x02,
  0xC0,

  0x85, ReportRangeUpdate,
  0x09, 0x60,  // Usage (LampRangeUpdateReport)
  0xA1, 0x02,
  0x09, 0x55,  //   Usage (LampUpdateFlags)
  0x15, 0x00, 0x25, 0x01, 0x75, 0x08, 0x95, 0x01, 0xB1, 0x02,
  0x09, 0x61, 0x09, 0x62,  // Usages (LampIdStart, LampIdEnd)
  LAMP_U16_MAX, 0x75, 0x10, 0x95, 0x02, 0xB1, 0x02,
  LAMP_RGBI,
  LAMP_U8_MAX, 0x75, 0x08, 0x95, 0x04, 0xB1, 0x02,
  0xC0,

  0x85, ReportControl,
  0x09, 0x70,  // Usage (LampArrayControlReport)
  0xA1, 0x02,
  0x09, 0x71,  //   Usage (AutonomousMode)
  0x15, 0x00, 0x25, 0x01, 0x75, 0x08, 0x95, 0x01, 0xB1, 0x02,
  0xC0,

  0xC0,
};

// Report payloads as they travel, without the report ID
struct __attribute__((packed)) LampArrayAttributes {
  uint16_t lampCount;
  uint32_t width, height, depth;  // micrometers
  uint32_t kind;
  uint32_t minIntervalUs;
};

struct __attribute__((packed)) LampAttributes {
  uint16_t id;
  uint32_t x, y, z;  // micrometers
  uint32_t latencyUs;
  uint32_t purposes;
  uint8_t redLevels, greenLevels, blueLevels, intensityLevels;
  uint8_t programmable;
  uint8_t inputBinding;
};

struct __attribute__((packed)) LampMultiUpdate {
  uint8_t count;
  uint8_t flags;  // bit 0: update complete
  uint16_t ids[LAMP_MULTI_MAX];
  uint8_t rgbi[LAMP_MULTI_MAX][4];
};

struct __attribute__((packed)) LampRangeUpdate {
  uint8_t flags;
  uint16_t start, end;  // inclusive
  uint8_t rgbi[4];
};

struct LampPos {
  uint32_t x, y, z;  // micrometers
};

class LampArray : public USBHIDDevice {
public:
  // Before USB.begin(). `positions` must stay valid.
  void begin(uint16_t count, const LampPos* positions, uint32_t kind) {
    _count = count;
    _positions = positions;
    _kind = kind;
    _staged = (uint8_t(*)[3])calloc(count, 3);
    _shown = (uint8_t(*)[3])calloc(count, 3);
    for (uint16_t i = 0; i < count; i++) {
      _box.x = max(_box.x, positions[i].x);
      _box.y = max(_box.y, positions[i].y);
      _box.z = max(_box.z, positions[i].z);
    }
    USBHID::addDevice(this, sizeof(lampArrayDescriptor));
    _hid.begin();
  }

  uint16_t count() { return _count; }

  // True while the host has taken the lamps over (AutonomousMode cleared)
  bool hostControl() { return !_autonomous; }

  // Call when the bus goes away: the host's claim on the lamps goes with it
  void release() { _autonomous = true; }

  // True once the host has completed a frame since it last took control
  bool hasFrame() { return _hasFrame; }

  // Counts completed frames
  uint32_t frame() { return _frame; }

  // Copy of the last completed frame, `count` RGB triples
  void read(uint8_t (*out)[3]) {
    portENTER_CRITICAL(&_mux);
    memcpy(out, _shown, _count * 3);
    portEXIT_CRITICAL(&_mux);
  }

  // ---- USBHIDDevice; these run on the TinyUSB task ----
  uint16_t _onGetDescriptor(uint8_t* buffer) override {
    memcpy(buffer, lampArrayDescriptor, sizeof(lampArrayDescriptor));
    return sizeof(lampArrayDescriptor);
  }

  uint16_t _onGetFeature(uint8_t id, uint8_t* buffer, uint16_t len) override {
    if (id == ReportArrayAttributes && len >= sizeof(LampArrayAttributes)) {
      LampArrayAttributes a = { _count, max(_box.x, (uint32_t)1000), max(_box.y, (uint32_t)1000), max(_box.z, (uint32_t)1000), _kind, LAMP_MIN_INTERVAL_US };
      memcpy(buffer, &a, sizeof(a));
      return sizeof(a);
    }
    if (id == ReportLampResponse && len >= sizeof(LampAttributes)) {
      const LampPos& p = _positions[_cursor];
      LampAttributes a = { _cursor, p.x, p.y, p.z, LAMP_LATENCY_US, LAMP_PURPOSE_ACCENT, 255, 255, 255, 1, 1, 0 };
      memcpy(buffer, &a, sizeof(a));
      if (++_cursor >= _count) _cursor = 0;
      return sizeof(a);
    }
    return 0;
  }

  void _onSetFeature(uint8_t id, const uint8_t* buffer, uint16_t len) override {
    if (id == ReportLampRequest && len >= 2) {
      uint16_t lamp = buffer[0] | buffer[1] << 8;
      _cursor = lamp < _count ? lamp : 0;
    } else if (id == ReportMultiUpdate && len >= sizeof(LampMultiUpdate)) {
      LampMultiUpdate u;
      memcpy(&u, buffer, sizeof(u));
      for (int i = 0; i < u.count && i < LAMP_MULTI_MAX; i++) stage(u.ids[i], u.rgbi[i]);
      if (u.flags & 1) commit();
    } else if (id == ReportRangeUpdate && len >= sizeof(LampRangeUpdate)) {
      LampRangeUpdate u;
      memcpy(&u, buffer, sizeof(u));
      for (uint32_t lamp = u.start; lamp <= u.end && lamp < _count; lamp++) stage(lamp, u.rgbi);
      if (u.flags & 1) commit();
    } else if (id == ReportControl && len >= 1) {
      if (buffer[0] || _autonomous) _hasFrame = false;  // handing back, or taking over: frames from before do not count
      _autonomous = buffer[0] != 0;
    }
  }

  // No output reports are declared, but a host may still send a feature report's data that way
  void _onOutput(uint8_t id, const uint8_t* buffer, uint16_t len) override {
    _onSetFeature(id, buffer, len);
  }

private:
  // Channel values run from 0 to the advertised level count, so with one intensity level the host
  // sends intensity 1 for a lit lamp, not 255. Intensity is folded into the colour as on or off.
  void stage(uint16_t lamp, const uint8_t rgbi[4]) {
    if (lamp >= _count) return;
    for (int c = 0; c < 3; c++) _staged[lamp][c] = rgbi[3] ? rgbi[c] : 0;
  }

  void commit() {
    portENTER_CRITICAL(&_mux);
    memcpy(_shown, _staged, _count * 3);
    portEXIT_CRITICAL(&_mux);
    _frame = _frame + 1;
    _hasFrame = true;
  }

  USBHID _hid;
  uint16_t _count = 0;
  const LampPos* _positions = NULL;
  uint32_t _kind = 0;
  LampPos _box = {};
  uint16_t _cursor = 0;  // lamp the next attributes response describes
  uint8_t (*_staged)[3] = NULL;
  uint8_t (*_shown)[3] = NULL;
  volatile bool _autonomous = true;
  volatile uint32_t _frame = 0;
  volatile bool _hasFrame = false;
  portMUX_TYPE _mux = portMUX_INITIALIZER_UNLOCKED;
};
