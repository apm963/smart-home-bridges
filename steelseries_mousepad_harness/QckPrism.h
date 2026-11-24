// QckPrism.h — USB host driver for the two-zone SteelSeries QcK Prism Cloth mousepad.
// Uses the ESP-IDF USB Host Library directly (not TinyUSB, not the Arduino USBHost classes).
//
// Protocol, from https://github.com/bahorn/QCKPrism and OpenRGB's SteelSeriesQCKMatController:
//   0x0E  set colours   524-byte HID feature report, one 12-byte record per zone
//   0x0B  effects       524-byte HID feature report; an empty pair turns the stored effect off
//   0x0C  brightness    64-byte HID output report
//   0x0D  apply         64-byte HID output report, sent after a change
// Reports have no report ID. Output reports go to the interrupt OUT endpoint if the pad has one,
// otherwise over the control endpoint, which is what hidapi does.

#pragma once

#include <Arduino.h>
#include "usb/usb_host.h"
#include "NetLog.h"

#define STEELSERIES_VID 0x1038
#define QCK_INTERFACE 0
#define QCK_FEATURE_LEN 524
#define QCK_OUTPUT_LEN 64
#define QCK_ZONES 2

#define HID_SET_REPORT 0x09
#define HID_REPORT_OUTPUT 0x02
#define HID_REPORT_FEATURE 0x03

class QckPrism {
public:
  // Installs the USB host stack and starts its tasks. From here on the USB port is a host port.
  bool begin() {
    usb_host_config_t hostConfig = {};
    hostConfig.intr_flags = ESP_INTR_FLAG_LEVEL1;
    hostConfig.enum_filter_cb = enumFilter;  // required: the core is built with the filter on, and NULL rejects every device
    esp_err_t err = usb_host_install(&hostConfig);
    if (err != ESP_OK) {
      logf("USB: host install failed: %s\n", esp_err_to_name(err));
      return false;
    }

    usb_host_client_config_t clientConfig = {};
    clientConfig.is_synchronous = false;
    clientConfig.max_num_event_msg = 5;
    clientConfig.async.client_event_callback = onClientEvent;
    clientConfig.async.callback_arg = this;
    err = usb_host_client_register(&clientConfig, &_client);
    if (err != ESP_OK) {
      logf("USB: client register failed: %s\n", esp_err_to_name(err));
      return false;
    }

    err = usb_host_transfer_alloc(USB_SETUP_PACKET_SIZE + QCK_FEATURE_LEN, 0, &_xfer);
    if (err != ESP_OK) {
      logf("USB: transfer alloc failed: %s\n", esp_err_to_name(err));
      return false;
    }
    _xfer->callback = onTransferDone;
    _xfer->context = this;

    xTaskCreate(daemonTask, "usb_daemon", 4096, NULL, 5, NULL);
    xTaskCreate(clientTask, "usb_client", 4096, this, 5, NULL);
    logf("USB: host started, waiting for the mousepad\n");
    return true;
  }

  bool isConnected() const {
    return _ready;
  }

  // Safe from any task. Colours are sent by the USB task, only when they differ from what the pad
  // already shows, and again whenever the pad reconnects.
  void setColors(const uint8_t rgb[QCK_ZONES][3]) {
    portENTER_CRITICAL(&_mux);
    memcpy(_wanted, rgb, sizeof(_wanted));
    portEXIT_CRITICAL(&_mux);
    if (_client) usb_host_client_unblock(_client);  // wake the USB task now rather than at its next poll
  }

private:
  usb_host_client_handle_t _client = NULL;
  usb_device_handle_t _dev = NULL;
  usb_transfer_t* _xfer = NULL;
  uint8_t _outEp = 0;  // interrupt OUT endpoint address, 0 if the pad has none
  bool _claimed = false;
  volatile bool _ready = false;
  volatile bool _xferDone = false;
  volatile uint8_t _newAddr = 0;  // set by the event callback, handled by the task
  volatile bool _gone = false;
  portMUX_TYPE _mux = portMUX_INITIALIZER_UNLOCKED;
  uint8_t _wanted[QCK_ZONES][3] = {};
  uint8_t _shown[QCK_ZONES][3] = {};  // last colours sent to the pad
  bool _resend = false;               // send even if unchanged (fresh connection)
  uint32_t _updates = 0;              // colour updates since the last log line
  uint32_t _lastStats = 0;

  static bool enumFilter(const usb_device_desc_t* desc, uint8_t* bConfigurationValue) {
    (void)desc;
    *bConfigurationValue = 1;
    return true;
  }

  // ---------- Tasks and callbacks ----------
  static void daemonTask(void*) {
    while (true) {
      uint32_t flags = 0;
      usb_host_lib_handle_events(portMAX_DELAY, &flags);
    }
  }

  static void clientTask(void* arg) {
    QckPrism* self = (QckPrism*)arg;
    while (true) {
      usb_host_client_handle_events(self->_client, pdMS_TO_TICKS(20));
      self->service();
    }
  }

  // Runs inside usb_host_client_handle_events(): only take notes here, service() does the work
  static void onClientEvent(const usb_host_client_event_msg_t* msg, void* arg) {
    QckPrism* self = (QckPrism*)arg;
    if (msg->event == USB_HOST_CLIENT_EVENT_NEW_DEV) self->_newAddr = msg->new_dev.address;
    else if (msg->event == USB_HOST_CLIENT_EVENT_DEV_GONE && msg->dev_gone.dev_hdl == self->_dev) self->_gone = true;
  }

  static void onTransferDone(usb_transfer_t* xfer) {
    ((QckPrism*)xfer->context)->_xferDone = true;
  }

  void service() {
    if (_gone) {
      _gone = false;
      closeDevice();
      logf("USB: mousepad disconnected\n");
    }
    if (_newAddr) {
      uint8_t addr = _newAddr;
      _newAddr = 0;
      if (!_dev) openDevice(addr);
    }
    if (!_ready) return;

    uint8_t rgb[QCK_ZONES][3];
    portENTER_CRITICAL(&_mux);
    memcpy(rgb, _wanted, sizeof(rgb));
    portEXIT_CRITICAL(&_mux);
    if (_resend || memcmp(rgb, _shown, sizeof(rgb)) != 0) {
      _resend = false;
      memcpy(_shown, rgb, sizeof(_shown));  // a failed update is not retried
      if (sendColors(rgb)) _updates++;
      else logf("USB: colour update failed\n");
    }

    // One summary line per 10 s of activity instead of one per update
    if (millis() - _lastStats >= 10000) {
      if (_updates) logf("USB: %u colour update(s), now %02X%02X%02X %02X%02X%02X\n", _updates, rgb[0][0], rgb[0][1], rgb[0][2], rgb[1][0], rgb[1][1], rgb[1][2]);
      _updates = 0;
      _lastStats = millis();
    }
  }

  // ---------- Device open / close ----------
  void openDevice(uint8_t addr) {
    usb_device_handle_t dev = NULL;
    if (usb_host_device_open(_client, addr, &dev) != ESP_OK) {
      logf("USB: could not open device %u\n", addr);
      return;
    }
    const usb_device_desc_t* desc = NULL;
    const usb_config_desc_t* config = NULL;
    if (usb_host_get_device_descriptor(dev, &desc) != ESP_OK || usb_host_get_active_config_descriptor(dev, &config) != ESP_OK) {
      logf("USB: could not read descriptors of device %u\n", addr);
      usb_host_device_close(_client, dev);
      return;
    }
    logf("USB: device %u is %04X:%04X\n", addr, desc->idVendor, desc->idProduct);
    if (desc->idVendor != STEELSERIES_VID) {
      logf("USB: not a SteelSeries device, ignoring\n");
      usb_host_device_close(_client, dev);
      return;
    }

    // Look for an interrupt OUT endpoint on the HID interface
    _outEp = 0;
    int offset = 0;
    const usb_intf_desc_t* intf = usb_parse_interface_descriptor(config, QCK_INTERFACE, 0, &offset);
    if (intf) {
      logf("USB: interface %u class %02X, %u endpoint(s)\n", QCK_INTERFACE, intf->bInterfaceClass, intf->bNumEndpoints);
      for (int i = 0; i < intf->bNumEndpoints; i++) {
        int epOffset = offset;
        const usb_ep_desc_t* ep = usb_parse_endpoint_descriptor_by_index(intf, i, config->wTotalLength, &epOffset);
        if (!ep) continue;
        logf("USB:   endpoint %02X attr %02X mps %u\n", ep->bEndpointAddress, ep->bmAttributes, USB_EP_DESC_GET_MPS(ep));
        if (USB_EP_DESC_GET_XFERTYPE(ep) == USB_BM_ATTRIBUTES_XFER_INT && !USB_EP_DESC_GET_EP_DIR(ep)) _outEp = ep->bEndpointAddress;
      }
    }
    if (_outEp) {
      esp_err_t err = usb_host_interface_claim(_client, dev, QCK_INTERFACE, 0);
      _claimed = (err == ESP_OK);
      if (!_claimed) {
        logf("USB: interface claim failed (%s), using the control endpoint\n", esp_err_to_name(err));
        _outEp = 0;
      }
    }

    _dev = dev;
    _ready = true;
    logf("USB: mousepad connected, output reports via %s\n", _outEp ? "interrupt OUT" : "control endpoint");

    // Same opening sequence as the official app: apply, 0x10 (unknown), then effects off (a 0x0B pair)
    uint8_t out[QCK_OUTPUT_LEN] = { 0x0D };
    uint8_t feature[QCK_FEATURE_LEN] = { 0x0B, 0x00, 0x01 };
    bool ok = sendOutput(out);
    out[0] = 0x10;
    ok = sendOutput(out) && ok;
    ok = controlSetReport(HID_REPORT_FEATURE, feature, sizeof(feature)) && ok;
    feature[2] = 0x00;
    ok = controlSetReport(HID_REPORT_FEATURE, feature, sizeof(feature)) && ok;
    // Full hardware brightness; per-zone brightness is done by scaling the colours
    out[0] = 0x0C;
    out[2] = 0xFF;
    ok = sendOutput(out) && ok;
    if (!ok) logf("USB: init sequence failed\n");
    _resend = true;  // push the current colours to the freshly connected pad
  }

  void closeDevice() {
    if (!_dev) return;
    _ready = false;
    if (_claimed) usb_host_interface_release(_client, _dev, QCK_INTERFACE);
    _claimed = false;
    usb_host_device_close(_client, _dev);
    _dev = NULL;
  }

  // ---------- Reports ----------
  bool sendColors(const uint8_t rgb[QCK_ZONES][3]) {
    uint8_t report[QCK_FEATURE_LEN] = {};
    report[0] = 0x0E;
    report[2] = QCK_ZONES;
    for (uint8_t zone = 0; zone < QCK_ZONES; zone++) {
      uint8_t* rec = report + 4 + zone * 12;
      rec[0] = rgb[zone][0];
      rec[1] = rgb[zone][1];
      rec[2] = rgb[zone][2];
      rec[3] = 0xFF;
      rec[4] = 0x32;
      rec[5] = 0xC8;
      rec[8] = zone;  // matches OpenRGB; meaning unknown
      rec[9] = 0x01;  // hold this colour rather than cycle
      rec[11] = zone;
    }
    if (!controlSetReport(HID_REPORT_FEATURE, report, sizeof(report))) return false;
    uint8_t apply[QCK_OUTPUT_LEN] = { 0x0D };
    return sendOutput(apply);
  }

  bool sendOutput(const uint8_t report[QCK_OUTPUT_LEN]) {
    if (!_outEp) return controlSetReport(HID_REPORT_OUTPUT, report, QCK_OUTPUT_LEN);
    memcpy(_xfer->data_buffer, report, QCK_OUTPUT_LEN);
    _xfer->num_bytes = QCK_OUTPUT_LEN;
    _xfer->bEndpointAddress = _outEp;
    return runTransfer(false);
  }

  bool controlSetReport(uint8_t type, const uint8_t* report, uint16_t len) {
    usb_setup_packet_t* setup = (usb_setup_packet_t*)_xfer->data_buffer;
    setup->bmRequestType = 0x21;  // host to device, class, interface
    setup->bRequest = HID_SET_REPORT;
    setup->wValue = (uint16_t)type << 8;  // report ID 0
    setup->wIndex = QCK_INTERFACE;
    setup->wLength = len;
    memcpy(_xfer->data_buffer + USB_SETUP_PACKET_SIZE, report, len);
    _xfer->num_bytes = USB_SETUP_PACKET_SIZE + len;
    _xfer->bEndpointAddress = 0;
    return runTransfer(true);
  }

  // Submits _xfer and pumps client events until it completes. Only called from the client task.
  bool runTransfer(bool control) {
    _xfer->device_handle = _dev;
    _xferDone = false;
    esp_err_t err = control ? usb_host_transfer_submit_control(_client, _xfer) : usb_host_transfer_submit(_xfer);
    if (err != ESP_OK) {
      logf("USB: submit failed: %s\n", esp_err_to_name(err));
      return false;
    }
    // The stack always completes a submitted transfer (with an error status if the pad is unplugged)
    while (!_xferDone) usb_host_client_handle_events(_client, pdMS_TO_TICKS(20));
    if (_xfer->status != USB_TRANSFER_STATUS_COMPLETED) {
      logf("USB: transfer status %d\n", (int)_xfer->status);
      return false;
    }
    return true;
  }
};
