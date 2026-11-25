// Targets.h — where the lamps go. Each target owns a run of consecutive lamp IDs, in the order
// config.h lists them. WLED targets get whole frames over DDP (UDP 4048), which WLED shows as
// realtime data on top of whatever it was doing and drops by itself when the frames stop.
// MQTT targets are single lamps whose colour is published to a topic; the sketch does that.

#pragma once

#include <WiFi.h>
#include <ESPmDNS.h>
#include "LampArray.h"
#include "NetLog.h"

enum TargetKind { TargetWled, TargetMqtt };

struct Target {
  TargetKind kind;
  const char* address;  // WLED: IP or mDNS name ("wled-abc123.local"). MQTT: topic that gets "r,g,b"
  uint16_t lamps;       // lamps the PC sees for this target (MQTT: 1)
  uint16_t ledStart;    // WLED: first LED the lamps cover
  uint16_t ledCount;    // WLED: LEDs covered; more LEDs than lamps stretches each lamp over several
  bool smooth;          // WLED: blend between neighbouring lamps when stretching, instead of blocks
  float from[3];        // position of the target's first and last lamp in mm (x right, y towards you, z down),
  float to[3];          //   the rest are spread evenly between; the PC uses these to lay effects out
};

#include "config.h"

#define TARGET_COUNT (sizeof(TARGETS) / sizeof(TARGETS[0]))
#define DDP_PORT 4048
#define DDP_MAX_DATA 1440            // 480 LEDs per packet
#define RESOLVE_RETRY_MS 30000       // unresolved names
#define RESOLVE_REFRESH_MS 600000    // resolved ones, in case the address changed

struct TargetState {
  uint16_t firstLamp;
  IPAddress ip;
  bool resolved;
  uint32_t resolvedAt;
  uint8_t* leds;  // WLED: ledCount RGB triples
};

static TargetState targetState[TARGET_COUNT];
static LampPos* lampPositions = NULL;
static WiFiUDP ddp;

// Lays the lamps out from the table. Returns the lamp count.
static uint16_t targetsBegin() {
  uint16_t total = 0;
  for (size_t t = 0; t < TARGET_COUNT; t++) {
    targetState[t].firstLamp = total;
    total += TARGETS[t].lamps;
    if (TARGETS[t].kind == TargetWled) targetState[t].leds = (uint8_t*)calloc(TARGETS[t].ledCount, 3);
  }
  lampPositions = (LampPos*)calloc(total, sizeof(LampPos));
  for (size_t t = 0; t < TARGET_COUNT; t++) {
    const Target& target = TARGETS[t];
    for (uint16_t i = 0; i < target.lamps; i++) {
      float along = target.lamps > 1 ? i / (float)(target.lamps - 1) : 0.5f;
      float mm[3];
      for (int c = 0; c < 3; c++) mm[c] = max(0.0f, target.from[c] + (target.to[c] - target.from[c]) * along);
      lampPositions[targetState[t].firstLamp + i] = { (uint32_t)(mm[0] * 1000), (uint32_t)(mm[1] * 1000), (uint32_t)(mm[2] * 1000) };
    }
  }
  return total;
}

// Call from loop(): looks up WLED addresses. An mDNS lookup blocks for up to a second when the name does not answer.
static void targetsResolve() {
  for (size_t t = 0; t < TARGET_COUNT; t++) {
    if (TARGETS[t].kind != TargetWled) continue;
    TargetState& state = targetState[t];
    uint32_t age = millis() - state.resolvedAt;
    if (state.resolvedAt && age < (state.resolved ? RESOLVE_REFRESH_MS : RESOLVE_RETRY_MS)) continue;
    state.resolvedAt = millis() | 1;
    IPAddress ip;
    String name = TARGETS[t].address;
    if (!ip.fromString(name)) {
      if (name.endsWith(".local")) ip = MDNS.queryHost(name.substring(0, name.length() - 6), 1000);
      else WiFi.hostByName(name.c_str(), ip);
    }
    if (ip == IPAddress()) {
      if (!state.resolved) logf("WLED %s: not found\n", TARGETS[t].address);
      continue;  // keep the last known address
    }
    if (!state.resolved || ip != state.ip) logf("WLED %s is %s\n", TARGETS[t].address, ip.toString().c_str());
    state.ip = ip;
    state.resolved = true;
  }
}

// Sends one frame (every lamp's RGB) to every WLED target
static void targetsSendWled(const uint8_t (*lamps)[3]) {
  for (size_t t = 0; t < TARGET_COUNT; t++) {
    const Target& target = TARGETS[t];
    TargetState& state = targetState[t];
    if (target.kind != TargetWled || !state.resolved) continue;
    const uint8_t (*mine)[3] = lamps + state.firstLamp;
    for (uint16_t led = 0; led < target.ledCount; led++) {
      uint8_t* out = state.leds + led * 3;
      if (!target.smooth || target.lamps >= target.ledCount) {
        memcpy(out, mine[(uint32_t)led * target.lamps / target.ledCount], 3);
        continue;
      }
      // Where this LED's centre falls between lamp centres
      float at = constrain((led + 0.5f) * target.lamps / target.ledCount - 0.5f, 0.0f, target.lamps - 1.0f);
      uint16_t a = (uint16_t)at, b = min(a + 1, target.lamps - 1);
      float mix = at - a;
      for (int c = 0; c < 3; c++) out[c] = (uint8_t)(mine[a][c] + (mine[b][c] - mine[a][c]) * mix + 0.5f);
    }
    // DDP: 10-byte header, then RGB data. Only the last packet of a frame carries the push flag.
    uint32_t total = target.ledCount * 3;
    for (uint32_t sent = 0; sent < total; sent += DDP_MAX_DATA) {
      uint16_t len = min(total - sent, (uint32_t)DDP_MAX_DATA);
      uint32_t offset = target.ledStart * 3 + sent;
      uint8_t header[10] = {
        (uint8_t)(0x40 | (sent + len >= total ? 0x01 : 0)),  // version 1, push
        0,                                                    // no sequence number
        0x01,                                                 // RGB, 8 bits per channel
        1,                                                    // default output device
        (uint8_t)(offset >> 24), (uint8_t)(offset >> 16), (uint8_t)(offset >> 8), (uint8_t)offset,
        (uint8_t)(len >> 8), (uint8_t)len,
      };
      ddp.beginPacket(state.ip, DDP_PORT);
      ddp.write(header, sizeof(header));
      ddp.write(state.leds + sent, len);
      ddp.endPacket();
    }
  }
}
