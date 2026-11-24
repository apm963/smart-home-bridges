// ha_mouse.ino — ESP32-S3 BLE HID mouse, controllable from Home Assistant via MQTT discovery.
// Libraries: "esp32" by Espressif (Boards Manager), "home-assistant-integration" by Dawid Chyrzynski,
// "NimBLE-Arduino" by h2zero.
// Board settings: ESP32S3 Dev Module, USB Mode = Hardware CDC and JTAG, USB CDC On Boot = Enabled (see sketch.yaml).
// Wi-Fi and BLE share one radio: leave Wi-Fi modem sleep on (the default) or coexistence breaks.

#include <WiFi.h>
#include <ArduinoHA.h>
#include "BleMouse.h"
#include "secrets.h"  // copy secrets.example.h -> secrets.h

// ---------- Globals ----------
BleMouse Mouse;
WiFiClient net;
HADevice device;
HAMqtt mqtt(net, device);

// HA entities (IDs must be unique per device)
HAButton btnLeft("left_click");
HAButton btnRight("right_click");
HASwitch swJiggle("jiggle");
HANumber numInterval("jiggle_interval", HANumber::PrecisionP0);
HANumber numMoveX("move_x", HANumber::PrecisionP0);
HANumber numMoveY("move_y", HANumber::PrecisionP0);
HANumber numScroll("scroll", HANumber::PrecisionP0);
HABinarySensor bleConnected("ble_connected");

bool jiggleOn = false;
uint32_t jiggleIntervalSec = 60;
uint32_t lastJiggle = 0;

// ---------- HA command handlers (HA -> device) ----------
void onButton(HAButton* sender) {
  if (sender == &btnLeft) Mouse.click(MOUSE_LEFT);
  else if (sender == &btnRight) Mouse.click(MOUSE_RIGHT);
}

void onJiggle(bool state, HASwitch* sender) {
  jiggleOn = state;
  sender->setState(state);  // confirm state back to HA
}

void onInterval(HANumeric value, HANumber* sender) {
  if (!value.isSet()) return;
  jiggleIntervalSec = value.toUInt32();
  sender->setState(value);  // confirm state back to HA
}

// One-shot relative move / scroll: act on the value, then snap the entity back to 0
void onMove(HANumeric value, HANumber* sender) {
  if (value.isSet()) {
    int32_t n = value.toInt32();
    if (sender == &numMoveX) Mouse.move(n, 0);
    else if (sender == &numMoveY) Mouse.move(0, n);
    else if (sender == &numScroll) Mouse.move(0, 0, n);
  }
  sender->setState((int16_t)0, true);
}

void setupMove(HANumber& num, const char* name, const char* icon, float range) {
  num.setName(name);
  num.setIcon(icon);
  num.setMin(-range);
  num.setMax(range);
  num.setStep(1);
  num.setMode(HANumber::ModeBox);
  num.setCurrentState((int16_t)0);
  num.onCommand(onMove);  // not retained: a replayed move after reboot would be a surprise
}

void setup() {
  Serial.begin(115200);  // native USB serial/JTAG (USB CDC On Boot)

  Mouse.begin("HA Mouse");  // starts advertising; pairable even while Wi-Fi is down

  WiFi.mode(WIFI_STA);
  byte mac[6];
  WiFi.macAddress(mac);
  device.setUniqueId(mac, sizeof(mac));
  device.setName("HA Mouse");
  device.setSoftwareVersion("0.2.0");
  device.enableSharedAvailability();
  device.enableLastWill();  // HA marks entities unavailable if the board drops

  btnLeft.setName("Left Click");
  btnLeft.onCommand(onButton);
  btnRight.setName("Right Click");
  btnRight.onCommand(onButton);

  swJiggle.setName("Jiggler");
  swJiggle.setIcon("mdi:mouse-move-vertical");
  swJiggle.setRetain(true);  // last HA command is redelivered after a reboot
  swJiggle.onCommand(onJiggle);

  numInterval.setName("Jiggle Interval");
  numInterval.setMin(5);
  numInterval.setMax(3600);
  numInterval.setStep(5);
  numInterval.setUnitOfMeasurement("s");
  numInterval.setMode(HANumber::ModeBox);
  numInterval.setRetain(true);
  numInterval.onCommand(onInterval);

  setupMove(numMoveX, "Move X", "mdi:arrow-left-right", 2000);  // + = right
  setupMove(numMoveY, "Move Y", "mdi:arrow-up-down", 2000);     // + = down
  setupMove(numScroll, "Scroll", "mdi:mouse-scroll-wheel", 50);  // + = wheel up

  bleConnected.setName("BLE Host Connected");
  bleConnected.setDeviceClass("connectivity");

  Serial.printf("Connecting to WiFi \"%s\"", WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print('.');
  }
  Serial.printf("\nWiFi up: %s\n", WiFi.localIP().toString().c_str());

  mqtt.onConnected([]() { Serial.println("MQTT connected"); });
  mqtt.onDisconnected([]() { Serial.println("MQTT disconnected"); });
  mqtt.begin(MQTT_HOST, MQTT_USER, MQTT_PASS);  // auto-reconnects in mqtt.loop()
}

void loop() {
  mqtt.loop();

  // Publish BLE connection changes
  static bool lastBle = !Mouse.isConnected();
  bool now = Mouse.isConnected();
  if (now != lastBle) {
    lastBle = now;
    bleConnected.setState(now);
    Serial.printf("BLE host %s\n", now ? "connected" : "disconnected");
  }

  // Jiggler: nudge 1px and back
  if (jiggleOn && now && millis() - lastJiggle >= jiggleIntervalSec * 1000UL) {
    lastJiggle = millis();
    Mouse.move(1, 0);
    delay(10);
    Mouse.move(-1, 0);
  }
}
