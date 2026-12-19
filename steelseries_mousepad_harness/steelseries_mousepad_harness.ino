// steelseries_mousepad_harness.ino — ESP32-S3 as USB host for a SteelSeries QcK Prism Cloth mousepad,
// exposing its two LED zones to Home Assistant as lights via MQTT discovery.
// Libraries: "esp32" by Espressif (Boards Manager), "home-assistant-integration" by Dawid Chyrzynski.
// Board settings: ESP32S3 Dev Module, USB Mode = Hardware CDC and JTAG, USB CDC On Boot = Disabled (see sketch.yaml).
// The USB port is a host port while this runs: logs go to UART0 and telnet, updates go over OTA.

#include <WiFi.h>
#include <ArduinoOTA.h>
#include <ArduinoHA.h>
#include "NetLog.h"
#include "QckPrism.h"
#include "secrets.h"  // copy secrets.example.h -> secrets.h

#define HOSTNAME "qck-prism"

// ---------- Globals ----------
QckPrism Pad;
WiFiClient net;
HADevice device;
HAMqtt mqtt(net, device);

// HA entities (IDs must be unique per device)
HALight lights[QCK_ZONES] = {
  HALight("zone1", HALight::BrightnessFeature | HALight::RGBFeature),
  HALight("zone2", HALight::BrightnessFeature | HALight::RGBFeature),
};
HASelect selEffect("effect");
HANumber numSpeed("effect_speed", HANumber::PrecisionP0);
HANumber numTransition("transition_time", HANumber::PrecisionP0);
HABinarySensor padConnected("pad_connected");

struct Zone {
  bool on = false;
  uint8_t brightness = 255;
  HALight::RGBColor color = HALight::RGBColor(255, 255, 255);
  // Fade towards the on/off and brightness above
  bool fading = false;
  float fadeFrom = 0;  // output level (0 to 1) when the fade began
  uint32_t fadeStart = 0;
  // Blend towards the colour above
  bool colorFading = false;
  uint8_t colorFrom[3] = {};  // colour showing when the blend began
  uint32_t colorFadeStart = 0;
};
Zone zones[QCK_ZONES];

#define RESTORE_WINDOW_MS 2000  // after MQTT connects, retained commands restore the state: no fades
uint16_t transitionMs = 750;    // on/off, brightness and colour fade time, 0 = instant
bool mqttSeen = false;
uint32_t mqttConnectedAt = 0;

// Effects; order matches the select's options
enum Effect { EffectNone, EffectCycle, EffectBreathe, EffectSwap, EffectPalette, EffectCount };
#define EFFECT_OPTIONS "Solid;Color Cycle;Breathe;Color Swap;Palette Cycle"  // not "None": HA reads that MQTT payload as an unknown state
#define EFFECT_FRAME_MS 33     // 30 FPS cap
#define PALETTE_MAX 4
#define PALETTE_HUE_SHIFT (30 / 360.0f)  // how far Palette Cycle's extra colours sit from the chosen ones

int8_t effect = EffectNone;
uint8_t effectSpeed = 10;  // 1-100: one cycle takes 60 s / speed
float effectPhase = 0;     // position in the cycle, 0 to 1

// Fully saturated colour for a position on the hue wheel (0 to 1)
void hueToRgb(float hue, uint8_t out[3]) {
  int h = (int)(hue * 1530) % 1530;  // six 255-step ramps
  int ramp = h % 255;
  switch (h / 255) {
    case 0:  out[0] = 255;        out[1] = ramp;       out[2] = 0;          break;
    case 1:  out[0] = 255 - ramp; out[1] = 255;        out[2] = 0;          break;
    case 2:  out[0] = 0;          out[1] = 255;        out[2] = ramp;       break;
    case 3:  out[0] = 0;          out[1] = 255 - ramp; out[2] = 255;        break;
    case 4:  out[0] = ramp;       out[1] = 0;          out[2] = 255;        break;
    default: out[0] = 255;        out[1] = 0;          out[2] = 255 - ramp; break;
  }
}

// Position of a colour on the hue wheel (0 to 1), or -1 for greys, which have no hue
float hueOf(const uint8_t in[3]) {
  uint8_t hi = max(in[0], max(in[1], in[2]));
  uint8_t lo = min(in[0], min(in[1], in[2]));
  if (hi == lo) return -1;
  float span = hi - lo, hue;
  if (hi == in[0]) hue = (in[1] - in[2]) / span;
  else if (hi == in[1]) hue = (in[2] - in[0]) / span + 2;
  else hue = (in[0] - in[1]) / span + 4;
  hue /= 6;
  return hue - floorf(hue);
}

// The same colour moved around the hue wheel by `turns` (1 = full circle); greys come back unchanged
void shiftHue(const uint8_t in[3], float turns, uint8_t out[3]) {
  float hue = hueOf(in);
  if (hue < 0) {
    memcpy(out, in, 3);
    return;
  }
  // Same saturation and value at the new hue: squeeze the pure hue into the lo..hi range
  uint8_t hi = max(in[0], max(in[1], in[2]));
  uint8_t lo = min(in[0], min(in[1], in[2]));
  uint8_t pure[3];
  hue += turns;
  hueToRgb(hue - floorf(hue), pure);
  for (int c = 0; c < 3; c++) out[c] = lo + (uint8_t)(pure[c] * (hi - lo) / 255.0f + 0.5f);
}

// Colour a zone is showing right now: its own, or part-way there from the previous one during a blend
void zoneColor(int i, uint8_t out[3]) {
  const uint8_t target[3] = { zones[i].color.red, zones[i].color.green, zones[i].color.blue };
  uint32_t elapsed = millis() - zones[i].colorFadeStart;
  if (zones[i].colorFading && elapsed >= transitionMs) zones[i].colorFading = false;
  for (int c = 0; c < 3; c++) {
    if (zones[i].colorFading) out[c] = (uint8_t)(zones[i].colorFrom[c] + (target[c] - zones[i].colorFrom[c]) * (float)elapsed / transitionMs + 0.5f);
    else out[c] = target[c];
  }
}

// The colours the palette effects move through, built from the two lights' colours. Returns the count.
int buildPalette(uint8_t palette[PALETTE_MAX][3]) {
  for (int i = 0; i < QCK_ZONES; i++) zoneColor(i, palette[i]);
  if (effect != EffectPalette) return 2;
  // Each extra colour is a neighbour of one chosen colour, on the side facing away from the other,
  // so the palette widens the chosen range instead of filling the gap between the two
  float gap = hueOf(palette[1]) - hueOf(palette[0]);
  gap -= roundf(gap);  // shortest way round the wheel from bottom to top, -0.5 to 0.5
  float away = gap < 0 ? PALETTE_HUE_SHIFT : -PALETTE_HUE_SHIFT;
  shiftHue(palette[0], away, palette[2]);
  shiftHue(palette[1], -away, palette[3]);
  return 4;
}

// Colour at `position` along the palette loop (1 = one colour further), cross-fading between neighbours
void paletteColor(const uint8_t palette[PALETTE_MAX][3], int count, float position, uint8_t out[3]) {
  int from = (int)position % count;
  int to = (from + 1) % count;
  float t = position - floorf(position);
  t = t * t * (3 - 2 * t);  // ease in and out, so each colour lingers a little
  for (int c = 0; c < 3; c++) out[c] = (uint8_t)(palette[from][c] + (palette[to][c] - palette[from][c]) * t + 0.5f);
}

// Output level (0 to 1) a zone is at right now: its on/off and brightness, or part-way there during a fade
float zoneLevel(int i) {
  float target = zones[i].on ? zones[i].brightness / 255.0f : 0;
  if (!zones[i].fading) return target;
  uint32_t elapsed = millis() - zones[i].fadeStart;
  if (elapsed >= transitionMs) {
    zones[i].fading = false;
    return target;
  }
  return zones[i].fadeFrom + (target - zones[i].fadeFrom) * elapsed / transitionMs;
}

// Call just before changing a zone's on/off or brightness: the change then fades in from the current level
void startFade(int i) {
  bool restoring = !mqttSeen || millis() - mqttConnectedAt < RESTORE_WINDOW_MS;
  zones[i].fadeFrom = zoneLevel(i);
  zones[i].fadeStart = millis();
  zones[i].fading = transitionMs > 0 && !restoring;
}

// Call just before changing a zone's colour: the change then blends in from the colour showing now.
// A dark zone takes the new colour at once, so it fades up in it.
void startColorFade(int i) {
  bool restoring = !mqttSeen || millis() - mqttConnectedAt < RESTORE_WINDOW_MS;
  zoneColor(i, zones[i].colorFrom);
  zones[i].colorFadeStart = millis();
  zones[i].colorFading = transitionMs > 0 && !restoring && zoneLevel(i) > 0;
}

// Realtime override: zone colours sent over DDP (UDP 4048, what WLED also accepts), one RGB pixel per zone.
// They are shown as they are, over whatever Home Assistant has set, which comes back when the frames stop.
#define DDP_PORT 4048
#define REALTIME_TIMEOUT_MS 2500
WiFiUDP ddp;
bool realtime = false;
uint32_t realtimeAt = 0;
uint8_t realtimeRgb[QCK_ZONES][3] = {};

// Hand the current frame to the pad; brightness, on/off and the effect are folded into the colour.
// The pad driver drops frames that match what is already showing.
void pushColors() {
  if (realtime) return;  // state changes are kept, and shown once the override ends
  uint8_t palette[PALETTE_MAX][3];
  int paletteSize = (effect == EffectSwap || effect == EffectPalette) ? buildPalette(palette) : 0;

  uint8_t rgb[QCK_ZONES][3] = {};
  for (int i = 0; i < QCK_ZONES; i++) {
    float level = zoneLevel(i);
    uint8_t color[3];
    zoneColor(i, color);
    if (level <= 0) continue;
    if (effect == EffectCycle) hueToRgb(effectPhase, color);                       // replaces the zone's colour
    else if (effect == EffectBreathe) level *= (1 - cosf(effectPhase * TWO_PI)) / 2;  // fades the zone's colour out and in
    else if (paletteSize) paletteColor(palette, paletteSize, effectPhase * paletteSize + i, color);  // each zone one colour ahead of the last
    for (int c = 0; c < 3; c++) rgb[i][c] = (uint8_t)(color[c] * level + 0.5f);
  }
  Pad.setColors(rgb);
}

// Call from loop(): takes DDP frames in, and ends the override when they stop
void realtimeLoop() {
  uint8_t packet[10 + QCK_ZONES * 3];  // header: flags, sequence, type, destination, offset (4, big-endian), length (2)
  while (ddp.parsePacket() > 0) {
    int size = ddp.read(packet, sizeof(packet));  // anything past our zones is dropped
    if (size < 10 || (packet[0] & 0xC0) != 0x40) continue;  // not DDP version 1
    uint32_t offset = (uint32_t)packet[4] << 24 | packet[5] << 16 | packet[6] << 8 | packet[7];
    for (int i = 0; i < size - 10; i++) {
      uint32_t channel = offset + i;
      if (channel < QCK_ZONES * 3) realtimeRgb[channel / 3][channel % 3] = packet[10 + i];
    }
    if (!realtime) logf("Realtime control from %s\n", ddp.remoteIP().toString().c_str());
    realtime = true;
    realtimeAt = millis();
    if (packet[0] & 0x01) Pad.setColors(realtimeRgb);  // push flag: the frame is complete
  }
  if (realtime && millis() - realtimeAt > REALTIME_TIMEOUT_MS) {
    realtime = false;
    logf("Realtime control ended\n");
    pushColors();
  }
}

// ---------- HA command handlers (HA -> device) ----------
void onState(bool state, HALight* sender) {
  startFade(sender - lights);
  zones[sender - lights].on = state;
  sender->setState(state);  // confirm state back to HA
  pushColors();
}

void onBrightness(uint8_t brightness, HALight* sender) {
  startFade(sender - lights);
  zones[sender - lights].brightness = brightness;
  sender->setBrightness(brightness);
  pushColors();
}

void onColor(HALight::RGBColor color, HALight* sender) {
  startColorFade(sender - lights);
  zones[sender - lights].color = color;
  sender->setRGBColor(color);
  pushColors();
}

void onEffect(int8_t index, HASelect* sender) {
  if (index < 0 || index >= EffectCount) return;
  effect = index;
  effectPhase = 0;
  sender->setState(index);
  pushColors();
}

void onSpeed(HANumeric value, HANumber* sender) {
  if (!value.isSet()) return;
  effectSpeed = constrain(value.toInt32(), 1, 100);
  sender->setState(value);
}

void onTransition(HANumeric value, HANumber* sender) {
  if (!value.isSet()) return;
  transitionMs = constrain(value.toInt32(), 0, 5000);
  sender->setState(value);
}

void setupLight(HALight& light, const char* name) {
  light.setName(name);
  light.setIcon("mdi:led-strip-variant");
  light.setRetain(true);  // last HA commands are redelivered after a reboot
  light.setCurrentBrightness(255);
  light.setCurrentRGBColor(HALight::RGBColor(255, 255, 255));
  light.onStateCommand(onState);
  light.onBrightnessCommand(onBrightness);
  light.onRGBColorCommand(onColor);
}

void setup() {
  Serial.begin(115200);  // UART0 (TX pin); the USB port is not a serial port in this sketch
  logBegin();
  logf("\nsteelseries_mousepad_harness starting\n");

  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  byte id[7];
  WiFi.macAddress(id);
  id[6] = 'Q';  // keep the ID distinct from other sketches run on the same board
  device.setUniqueId(id, sizeof(id));
  device.setName("QcK Prism");
  device.setManufacturer("SteelSeries");
  device.setModel("QcK Prism Cloth");
  device.setSoftwareVersion("0.8.0");
  device.enableSharedAvailability();
  device.enableLastWill();  // HA marks entities unavailable if the board drops

  setupLight(lights[0], "Bottom");  // lower half of the pad
  setupLight(lights[1], "Top");     // upper half

  selEffect.setName("Effect");
  selEffect.setIcon("mdi:animation-play");
  selEffect.setOptions(EFFECT_OPTIONS);
  selEffect.setCurrentState(effect);
  selEffect.setRetain(true);
  selEffect.onCommand(onEffect);

  numSpeed.setName("Effect Speed");
  numSpeed.setIcon("mdi:speedometer");
  numSpeed.setMin(1);
  numSpeed.setMax(100);
  numSpeed.setStep(1);
  numSpeed.setCurrentState(effectSpeed);
  numSpeed.setRetain(true);
  numSpeed.onCommand(onSpeed);

  numTransition.setName("Transition Time");
  numTransition.setIcon("mdi:transition");
  numTransition.setMin(0);
  numTransition.setMax(5000);
  numTransition.setStep(50);
  numTransition.setUnitOfMeasurement("ms");
  numTransition.setMode(HANumber::ModeBox);
  numTransition.setCurrentState(transitionMs);
  numTransition.setRetain(true);
  numTransition.onCommand(onTransition);

  padConnected.setName("Mousepad Connected");
  padConnected.setDeviceClass("connectivity");

  logf("Connecting to WiFi \"%s\"", WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    logf(".");
  }
  logf("\nWiFi up: %s\n", WiFi.localIP().toString().c_str());
  logListen();
  ddp.begin(DDP_PORT);

  ArduinoOTA.setHostname(HOSTNAME);
#ifdef OTA_PASS
  ArduinoOTA.setPassword(OTA_PASS);
#endif
  ArduinoOTA.onStart([]() { logf("OTA update starting\n"); });
  ArduinoOTA.begin();

  mqtt.onConnected([]() {
    mqttSeen = true;
    mqttConnectedAt = millis();
    logf("MQTT connected\n");
  });
  mqtt.onDisconnected([]() { logf("MQTT disconnected\n"); });
  mqtt.onStateChanged([](HAMqtt::ConnectionState state) {
    if (state > 0 || state == HAMqtt::StateConnectionFailed) logf("MQTT connect failed: state %d\n", (int)state);  // 4/5 = bad credentials, -2 = broker unreachable
  });
  mqtt.begin(MQTT_HOST, MQTT_USER, MQTT_PASS);  // auto-reconnects in mqtt.loop()

  // Last, so a USB flash can still auto-reset the board while Wi-Fi is connecting
  Pad.begin();
}

void loop() {
  mqtt.loop();
  ArduinoOTA.handle();
  logLoop();
  realtimeLoop();

  // Publish pad connection changes
  static bool lastPad = !Pad.isConnected();
  bool now = Pad.isConnected();
  if (now != lastPad) {
    lastPad = now;
    padConnected.setState(now);
  }

  // Advance the running effect and any fades
  static uint32_t lastFrame = 0;
  uint32_t elapsed = millis() - lastFrame;
  bool animating = effect != EffectNone;
  for (int i = 0; i < QCK_ZONES; i++) animating |= zones[i].fading || zones[i].colorFading;
  if (animating && elapsed >= EFFECT_FRAME_MS) {
    lastFrame += elapsed;
    if (elapsed > 1000) elapsed = 0;  // first frame, or the loop was stalled: do not jump ahead
    effectPhase += elapsed * effectSpeed / 60000.0f;
    effectPhase -= floorf(effectPhase);
    pushColors();
  }
}
