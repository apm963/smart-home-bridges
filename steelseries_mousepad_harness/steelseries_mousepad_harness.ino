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
HABinarySensor padConnected("pad_connected");

struct Zone {
  bool on = false;
  uint8_t brightness = 255;
  HALight::RGBColor color = HALight::RGBColor(255, 255, 255);
};
Zone zones[QCK_ZONES];

// Hand the current zone states to the pad; brightness and on/off are folded into the colour
void pushColors() {
  uint8_t rgb[QCK_ZONES][3] = {};
  for (int i = 0; i < QCK_ZONES; i++) {
    if (!zones[i].on) continue;
    rgb[i][0] = zones[i].color.red * zones[i].brightness / 255;
    rgb[i][1] = zones[i].color.green * zones[i].brightness / 255;
    rgb[i][2] = zones[i].color.blue * zones[i].brightness / 255;
  }
  Pad.setColors(rgb);
}

// ---------- HA command handlers (HA -> device) ----------
void onState(bool state, HALight* sender) {
  zones[sender - lights].on = state;
  sender->setState(state);  // confirm state back to HA
  pushColors();
}

void onBrightness(uint8_t brightness, HALight* sender) {
  zones[sender - lights].brightness = brightness;
  sender->setBrightness(brightness);
  pushColors();
}

void onColor(HALight::RGBColor color, HALight* sender) {
  zones[sender - lights].color = color;
  sender->setRGBColor(color);
  pushColors();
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
  device.setSoftwareVersion("0.1.0");
  device.enableSharedAvailability();
  device.enableLastWill();  // HA marks entities unavailable if the board drops

  setupLight(lights[0], "Bottom");  // lower half of the pad
  setupLight(lights[1], "Top");     // upper half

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

  ArduinoOTA.setHostname(HOSTNAME);
#ifdef OTA_PASS
  ArduinoOTA.setPassword(OTA_PASS);
#endif
  ArduinoOTA.onStart([]() { logf("OTA update starting\n"); });
  ArduinoOTA.begin();

  mqtt.onConnected([]() { logf("MQTT connected\n"); });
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

  // Publish pad connection changes
  static bool lastPad = !Pad.isConnected();
  bool now = Pad.isConnected();
  if (now != lastPad) {
    lastPad = now;
    padConnected.setState(now);
  }
}
