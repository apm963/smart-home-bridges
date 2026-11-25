// lamparray_bridge.ino — ESP32-S3 as a USB HID LampArray, the device class Windows Dynamic Lighting
// controls, bridging the lamps the PC sets to WLED strips (DDP) and MQTT topics.
// Libraries: "esp32" by Espressif (Boards Manager), "home-assistant-integration" by Dawid Chyrzynski.
// Board settings: ESP32S3 Dev Module, USB Mode = USB-OTG (TinyUSB), USB CDC On Boot = Disabled (see sketch.yaml).
// The USB port is the HID device while this runs: logs go to UART0 and telnet, updates go over OTA.

#include <WiFi.h>
#include <ArduinoOTA.h>
#include <ArduinoHA.h>
#include "USB.h"
#include "NetLog.h"
#include "LampArray.h"
#include "Targets.h"  // pulls in config.h
#include "secrets.h"  // copy secrets.example.h -> secrets.h

#define HOSTNAME "lamparray-bridge"

#define FRAME_MS 16           // fastest frames are forwarded to WLED
#define KEEPALIVE_MS 1000     // a still frame is repeated this often, or WLED's realtime mode times out (2.5 s by default)
#define MQTT_LAMP_MS 100      // fastest an MQTT lamp's colour is published
#define AVERAGE_MS 1000       // fastest the average colour sensor is published

// ---------- Globals ----------
LampArray Lamps;
WiFiClient net;
HADevice device;
HAMqtt mqtt(net, device);

// HA entities (IDs must be unique per device)
HASwitch swEnabled("enabled");
HABinarySensor hostControl("host_control");
HABinarySensor usbConnected("usb_connected");
HASensor averageColor("average_color");

bool enabled = true;             // off: the PC's frames are dropped and the lights are left alone
volatile bool usbMounted = false;
uint8_t (*frame)[3] = NULL;      // the frame being shown, one RGB triple per lamp
uint8_t (*published)[3] = NULL;  // what each MQTT lamp last published
uint32_t framesSent = 0;

void onUsbEvent(void* arg, esp_event_base_t base, int32_t id, void* data) {
  if (base != ARDUINO_USB_EVENTS) return;
  if (id == ARDUINO_USB_STARTED_EVENT || id == ARDUINO_USB_RESUME_EVENT) usbMounted = true;
  if (id == ARDUINO_USB_STOPPED_EVENT || id == ARDUINO_USB_SUSPEND_EVENT) {
    usbMounted = false;
    Lamps.release();  // the PC is gone or asleep
  }
}

// ---------- HA command handlers (HA -> device) ----------
void onEnabled(bool state, HASwitch* sender) {
  enabled = state;
  sender->setState(state);  // confirm state back to HA
}

// Publish the colour of each MQTT lamp that changed
void publishMqttLamps() {
  static uint32_t lastPublish = 0;
  if (!mqtt.isConnected() || millis() - lastPublish < MQTT_LAMP_MS) return;
  for (size_t t = 0; t < TARGET_COUNT; t++) {
    if (TARGETS[t].kind != TargetMqtt) continue;
    uint16_t lamp = targetState[t].firstLamp;
    if (!memcmp(frame[lamp], published[lamp], 3)) continue;
    char payload[12];
    snprintf(payload, sizeof(payload), "%u,%u,%u", frame[lamp][0], frame[lamp][1], frame[lamp][2]);
    if (mqtt.publish(TARGETS[t].address, payload)) memcpy(published[lamp], frame[lamp], 3);
    lastPublish = millis();
  }
}

// Publish the mean colour of all lamps, for automations that only want the gist
void publishAverage() {
  static uint32_t lastPublish = 0;
  static char payload[12] = "";  // HASensor keeps the pointer
  if (millis() - lastPublish < AVERAGE_MS) return;
  uint32_t sum[3] = {};
  for (uint16_t i = 0; i < Lamps.count(); i++)
    for (int c = 0; c < 3; c++) sum[c] += frame[i][c];
  char now[12];
  snprintf(now, sizeof(now), "%u,%u,%u", (unsigned)(sum[0] / Lamps.count()), (unsigned)(sum[1] / Lamps.count()), (unsigned)(sum[2] / Lamps.count()));
  if (!strcmp(now, payload)) return;
  strcpy(payload, now);
  averageColor.setValue(payload);
  lastPublish = millis();
}

void setup() {
  Serial.begin(115200);  // UART0 (TX pin); the USB port is not a serial port in this sketch
  logBegin();
  logf("\nlamparray_bridge starting\n");

  // USB first, so the PC can enumerate the lamps while Wi-Fi is still connecting
  uint16_t lampCount = targetsBegin();
  frame = (uint8_t(*)[3])calloc(lampCount, 3);
  published = (uint8_t(*)[3])calloc(lampCount, 3);
  Lamps.begin(lampCount, lampPositions, LAMP_ARRAY_KIND);
  USB.VID(USB_VID);
  USB.PID(USB_PID);
  USB.manufacturerName(USB_MANUFACTURER);
  USB.productName(USB_PRODUCT);
  // Windows remembers a device's lamps and goes on lighting only those, so the serial number carries
  // a hash of the layout: a changed layout arrives as a device Windows has not seen before
  uint32_t layout = 2166136261u;  // FNV-1a
  for (size_t i = 0; i < lampCount * sizeof(LampPos); i++) layout = (layout ^ ((const uint8_t*)lampPositions)[i]) * 16777619u;
  static char serial[24];
  snprintf(serial, sizeof(serial), "%012llX-%08X", (unsigned long long)ESP.getEfuseMac(), (unsigned)layout);
  USB.serialNumber(serial);
  USB.onEvent(onUsbEvent);
  USB.begin();
  logf("USB: LampArray with %u lamps\n", lampCount);

  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  byte id[7];
  WiFi.macAddress(id);
  id[6] = 'L';  // keep the ID distinct from other sketches run on the same board
  device.setUniqueId(id, sizeof(id));
  device.setName("LampArray Bridge");
  device.setManufacturer("microcontroller-misc");
  device.setModel("ESP32-S3-Zero");
  device.setSoftwareVersion("0.1.0");
  device.enableSharedAvailability();
  device.enableLastWill();  // HA marks entities unavailable if the board drops

  swEnabled.setName("Enabled");
  swEnabled.setIcon("mdi:led-strip-variant");
  swEnabled.setRetain(true);  // last HA command is redelivered after a reboot
  swEnabled.setCurrentState(enabled);
  swEnabled.onCommand(onEnabled);

  hostControl.setName("Host Control");
  hostControl.setIcon("mdi:monitor-shimmer");
  hostControl.setDeviceClass("running");

  usbConnected.setName("USB Connected");
  usbConnected.setDeviceClass("connectivity");

  averageColor.setName("Average Color");
  averageColor.setIcon("mdi:palette");

  logf("Connecting to WiFi \"%s\"", WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    logf(".");
  }
  WiFi.setSleep(false);  // no BLE to share the radio with, and modem sleep delays the frames
  logf("\nWiFi up: %s\n", WiFi.localIP().toString().c_str());
  logListen();

  ArduinoOTA.setHostname(HOSTNAME);
#ifdef OTA_PASS
  ArduinoOTA.setPassword(OTA_PASS);
#endif
  ArduinoOTA.onStart([]() { logf("OTA update starting\n"); });
  ArduinoOTA.begin();  // also starts mDNS, which targetsResolve() needs

  mqtt.onConnected([]() { logf("MQTT connected\n"); });
  mqtt.onDisconnected([]() { logf("MQTT disconnected\n"); });
  mqtt.onStateChanged([](HAMqtt::ConnectionState state) {
    if (state > 0 || state == HAMqtt::StateConnectionFailed) logf("MQTT connect failed: state %d\n", (int)state);  // 4/5 = bad credentials, -2 = broker unreachable
  });
  mqtt.begin(MQTT_HOST, MQTT_USER, MQTT_PASS);  // auto-reconnects in mqtt.loop()
}

void loop() {
  mqtt.loop();
  ArduinoOTA.handle();
  logLoop();
  targetsResolve();

  // Publish connection changes
  static bool lastUsb = !usbMounted;
  if (usbMounted != lastUsb) {
    lastUsb = usbMounted;
    usbConnected.setState(lastUsb);
    logf("USB: %s\n", lastUsb ? "connected" : "disconnected");
  }

  // The PC drives the lights from when it takes control until it hands back, unplugs or sleeps
  static bool lastActive = false;
  static uint32_t seenFrame = 0, lastSend = 0, lastReport = 0;
  bool active = enabled && Lamps.hostControl();
  uint32_t now = millis();
  if (active != lastActive) {
    lastActive = active;
    seenFrame = Lamps.frame() - 1;  // whatever frame the PC has already completed is still to be sent
    hostControl.setState(active);
    logf("Host control %s\n", active ? "taken" : "released");
  }
  if (!active) return;

  // Forward new frames, and repeat a still one so WLED holds it. Nothing is sent before the PC's first frame,
  // which can come before this loop has even noticed the PC took control (it does at boot, during the Wi-Fi wait).
  if (!Lamps.hasFrame()) return;
  uint32_t current = Lamps.frame();
  bool fresh = current != seenFrame;
  if ((fresh && now - lastSend >= FRAME_MS) || now - lastSend >= KEEPALIVE_MS) {
    seenFrame = current;
    lastSend = now;
    Lamps.read(frame);
    targetsSendWled(frame);
    if (fresh) framesSent++;
  }
  publishMqttLamps();
  publishAverage();

  if (now - lastReport >= 10000) {
    if (framesSent) {
      // The lit count shows up a PC that is only driving some of the lamps
      int lit = 0;
      for (uint16_t i = 0; i < Lamps.count(); i++) lit += (frame[i][0] | frame[i][1] | frame[i][2]) != 0;
      logf("%u frames in the last 10 s, %d of %u lamps lit\n", (unsigned)framesSent, lit, Lamps.count());
    }
    framesSent = 0;
    lastReport = now;
  }
}
