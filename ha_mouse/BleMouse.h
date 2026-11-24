// BleMouse.h — minimal BLE HID mouse on NimBLE-Arduino 2.x.
// Bonds with the host ("Just Works", no PIN) so it reconnects after a reboot,
// and re-advertises whenever the host disconnects.
// esp32 core 4.x builds NimBLE with extended advertising enabled, so this uses the
// NimBLEExtAdvertising API (with legacy PDUs, which every host can see).

#pragma once

// esp32 core 4.x frees the BLE controller memory at boot unless a BLE library claims it.
// NimBLE-Arduino 2.5.2 doesn't, and the controller then crashes in esp_bt_controller_init().
#include <esp32-hal-alloc-ble-mem.h>
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>

#define MOUSE_LEFT 0x01
#define MOUSE_RIGHT 0x02
#define MOUSE_MIDDLE 0x04

class BleMouse : public NimBLEServerCallbacks {
 public:
  void begin(const char* name) {
    NimBLEDevice::init(name);
    NimBLEDevice::setSecurityAuth(true, false, true);  // bonding, no MITM, secure connections
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);

    NimBLEServer* server = NimBLEDevice::createServer();
    server->setCallbacks(this, false);

    static NimBLEHIDDevice hid(server);
    _input = hid.getInputReport(REPORT_ID);
    hid.setManufacturer("Espressif");
    hid.setPnp(0x02, 0x303A, 0x1001, 0x0100);  // USB-IF source, Espressif VID
    hid.setHidInfo(0x00, 0x01);
    hid.setReportMap((uint8_t*)REPORT_MAP, sizeof(REPORT_MAP));
    hid.setBatteryLevel(100);
    server->start();

    NimBLEExtAdvertisement adv;
    adv.setLegacyAdvertising(true);
    adv.setConnectable(true);
    adv.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
    adv.setAppearance(HID_MOUSE);
    adv.addServiceUUID(hid.getHidService()->getUUID());
    adv.setName(name);
    NimBLEDevice::getAdvertising()->setInstanceData(ADV_INSTANCE, adv);
    NimBLEDevice::startAdvertising(ADV_INSTANCE);
  }

  bool isConnected() const { return _connected; }

  // Relative move. HID deltas are int8, so larger moves are sent as several reports.
  void move(int x, int y, int wheel = 0) {
    while (x || y || wheel) {
      int8_t dx = constrain(x, -127, 127);
      int8_t dy = constrain(y, -127, 127);
      int8_t dw = constrain(wheel, -127, 127);
      send(_buttons, dx, dy, dw);
      x -= dx;
      y -= dy;
      wheel -= dw;
    }
  }

  void press(uint8_t buttons = MOUSE_LEFT) { send(_buttons |= buttons, 0, 0, 0); }
  void release(uint8_t buttons = MOUSE_LEFT) { send(_buttons &= ~buttons, 0, 0, 0); }

  void click(uint8_t buttons = MOUSE_LEFT) {
    press(buttons);
    delay(20);
    release(buttons);
  }

 private:
  static constexpr uint8_t REPORT_ID = 1;
  static constexpr uint8_t ADV_INSTANCE = 0;

  // Standard mouse: 3 buttons, relative X / Y / wheel (int8 each) -> 4-byte report
  static constexpr uint8_t REPORT_MAP[] = {
    0x05, 0x01,       // Usage Page (Generic Desktop)
    0x09, 0x02,       // Usage (Mouse)
    0xA1, 0x01,       // Collection (Application)
    0x85, REPORT_ID,  //   Report ID
    0x09, 0x01,       //   Usage (Pointer)
    0xA1, 0x00,       //   Collection (Physical)
    0x05, 0x09,       //     Usage Page (Buttons)
    0x19, 0x01,       //     Usage Minimum (1)
    0x29, 0x03,       //     Usage Maximum (3)
    0x15, 0x00,       //     Logical Minimum (0)
    0x25, 0x01,       //     Logical Maximum (1)
    0x95, 0x03,       //     Report Count (3)
    0x75, 0x01,       //     Report Size (1)
    0x81, 0x02,       //     Input (Data, Variable, Absolute)
    0x95, 0x01,       //     Report Count (1)
    0x75, 0x05,       //     Report Size (5)
    0x81, 0x03,       //     Input (Constant) - padding
    0x05, 0x01,       //     Usage Page (Generic Desktop)
    0x09, 0x30,       //     Usage (X)
    0x09, 0x31,       //     Usage (Y)
    0x09, 0x38,       //     Usage (Wheel)
    0x15, 0x81,       //     Logical Minimum (-127)
    0x25, 0x7F,       //     Logical Maximum (127)
    0x75, 0x08,       //     Report Size (8)
    0x95, 0x03,       //     Report Count (3)
    0x81, 0x06,       //     Input (Data, Variable, Relative)
    0xC0,             //   End Collection
    0xC0              // End Collection
  };

  void send(uint8_t buttons, int8_t x, int8_t y, int8_t wheel) {
    if (!_connected) return;
    uint8_t report[4] = { buttons, (uint8_t)x, (uint8_t)y, (uint8_t)wheel };
    _input->notify(report, sizeof(report));
  }

  // Called from the NimBLE host task
  void onConnect(NimBLEServer*, NimBLEConnInfo&) override { _connected = true; }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override {
    _connected = false;
    _buttons = 0;
    NimBLEDevice::startAdvertising(ADV_INSTANCE);
  }

  NimBLECharacteristic* _input = nullptr;
  volatile bool _connected = false;
  uint8_t _buttons = 0;
};
