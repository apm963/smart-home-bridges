// Copy to secrets.h (gitignored) and fill in.

#pragma once

#define WIFI_SSID "your-ssid"
#define WIFI_PASS "your-password"
#define MQTT_HOST IPAddress(192, 168, 1, 10)  // your HA / broker IP
#define MQTT_USER "mqtt-user"
#define MQTT_PASS "mqtt-password"

// Optional: require a password for OTA updates. Without it anyone on the network can reflash the board.
// #define OTA_PASS "ota-password"
