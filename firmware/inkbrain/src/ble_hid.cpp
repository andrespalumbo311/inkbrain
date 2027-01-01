#include "ble_hid.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>

#include <cstring>

#include "radio_power_guard.h"

namespace inkbrain {

namespace {

constexpr const char* kHidDeviceName = "InkBrain-Pad";

// Composite USB HID 1.11 Report Map:
//  - Report ID 1: Standard Keyboard (8B IN, 1B OUT LEDs; usages 0x00..0x65 incl. ISO <>)
//  - Report ID 2: Relative Mouse + Vertical Wheel (4B IN: buttons, dx, dy, wheel)
//  - Report ID 3: Consumer Control (1B IN: bit0 VolUp 0xE9, bit1 VolDown 0xEA)
const uint8_t kHidReportMap[] = {
    // --- Report ID 1: Keyboard ---
    0x05, 0x01,  // Usage Page (Generic Desktop)
    0x09, 0x06,  // Usage (Keyboard)
    0xA1, 0x01,  // Collection (Application)
    0x85, 0x01,  //   Report ID (1)
    0x05, 0x07,  //   Usage Page (Key Codes)
    0x19, 0xE0,  //   Usage Minimum (224)
    0x29, 0xE7,  //   Usage Maximum (231)
    0x15, 0x00,  //   Logical Minimum (0)
    0x25, 0x01,  //   Logical Maximum (1)
    0x75, 0x01,  //   Report Size (1)
    0x95, 0x08,  //   Report Count (8)
    0x81, 0x02,  //   Input (Data, Variable, Absolute)
    0x95, 0x01,  //   Report Count (1)
    0x75, 0x08,  //   Report Size (8)
    0x81, 0x01,  //   Input (Constant) -- reserved
    0x95, 0x05,  //   Report Count (5)
    0x75, 0x01,  //   Report Size (1)
    0x05, 0x08,  //   Usage Page (LEDs)
    0x19, 0x01,  //   Usage Minimum (1)
    0x29, 0x05,  //   Usage Maximum (5)
    0x91, 0x02,  //   Output (Data, Variable, Absolute)
    0x95, 0x01,  //   Report Count (1)
    0x75, 0x03,  //   Report Size (3)
    0x91, 0x01,  //   Output (Constant)
    0x95, 0x06,  //   Report Count (6)
    0x75, 0x08,  //   Report Size (8)
    0x15, 0x00,  //   Logical Minimum (0)
    0x25, 0x65,  //   Logical Maximum (101 = 0x65)
    0x05, 0x07,  //   Usage Page (Key Codes)
    0x19, 0x00,  //   Usage Minimum (0)
    0x29, 0x65,  //   Usage Maximum (101)
    0x81, 0x00,  //   Input (Data, Array)
    0xC0,        // End Collection

    // --- Report ID 2: Relative Mouse + Wheel ---
    0x05, 0x01,  // Usage Page (Generic Desktop)
    0x09, 0x02,  // Usage (Mouse)
    0xA1, 0x01,  // Collection (Application)
    0x85, 0x02,  //   Report ID (2)
    0x09, 0x01,  //   Usage (Pointer)
    0xA1, 0x00,  //   Collection (Physical)
    0x05, 0x09,  //     Usage Page (Buttons)
    0x19, 0x01,  //     Usage Minimum (1)
    0x29, 0x03,  //     Usage Maximum (3)
    0x15, 0x00,  //     Logical Minimum (0)
    0x25, 0x01,  //     Logical Maximum (1)
    0x95, 0x03,  //     Report Count (3)
    0x75, 0x01,  //     Report Size (1)
    0x81, 0x02,  //     Input (Data, Variable, Absolute)
    0x95, 0x01,  //     Report Count (1)
    0x75, 0x05,  //     Report Size (5)
    0x81, 0x01,  //     Input (Constant)
    0x05, 0x01,  //     Usage Page (Generic Desktop)
    0x09, 0x30,  //     Usage (X)
    0x09, 0x31,  //     Usage (Y)
    0x09, 0x38,  //     Usage (Wheel)
    0x15, 0x81,  //     Logical Minimum (-127)
    0x25, 0x7F,  //     Logical Maximum (127)
    0x75, 0x08,  //     Report Size (8)
    0x95, 0x03,  //     Report Count (3)
    0x81, 0x06,  //     Input (Data, Variable, Relative)
    0xC0,        //   End Collection
    0xC0,        // End Collection

    // --- Report ID 3: Consumer Control (Volume +/-) ---
    0x05, 0x0C,  // Usage Page (Consumer)
    0x09, 0x01,  // Usage (Consumer Control)
    0xA1, 0x01,  // Collection (Application)
    0x85, 0x03,  //   Report ID (3)
    0x15, 0x00,  //   Logical Minimum (0)
    0x25, 0x01,  //   Logical Maximum (1)
    0x75, 0x01,  //   Report Size (1)
    0x95, 0x02,  //   Report Count (2)
    0x09, 0xE9,  //   Usage (Volume Increment)
    0x09, 0xEA,  //   Usage (Volume Decrement)
    0x81, 0x02,  //   Input (Data, Variable, Absolute)
    0x75, 0x06,  //   Report Size (6)
    0x95, 0x01,  //   Report Count (1)
    0x81, 0x01,  //   Input (Constant)
    0xC0,        // End Collection
};

struct HidSharedState {
  SemaphoreHandle_t mutex = nullptr;
  bool connected = false;
  bool encrypted = false;
  bool needRestartAdv = false;
  uint16_t connHandle = BLE_HS_CONN_HANDLE_NONE;
  std::string peerAddr;
};

class HidServerCbs final : public NimBLEServerCallbacks {
 public:
  explicit HidServerCbs(HidSharedState* st) : st_(st) {}

  void onConnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo) override {
    if (xSemaphoreTake(st_->mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
      st_->connected = true;
      st_->encrypted = connInfo.isEncrypted();
      st_->connHandle = connInfo.getConnHandle();
      st_->peerAddr = connInfo.getIdAddress().toString();
      st_->needRestartAdv = false;
      xSemaphoreGive(st_->mutex);
    }
    // Request low-latency HID connection interval: 7.5–15 ms
    pServer->updateConnParams(connInfo.getConnHandle(), 6, 12, 0, 400);
  }

  void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override {
    if (xSemaphoreTake(st_->mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
      st_->connected = false;
      st_->encrypted = false;
      st_->connHandle = BLE_HS_CONN_HANDLE_NONE;
      st_->needRestartAdv = true;
      xSemaphoreGive(st_->mutex);
    }
  }

  void onAuthenticationComplete(NimBLEConnInfo& connInfo) override {
    if (xSemaphoreTake(st_->mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
      st_->encrypted = connInfo.isEncrypted();
      st_->peerAddr = connInfo.getIdAddress().toString();
      xSemaphoreGive(st_->mutex);
    }
  }

 private:
  HidSharedState* st_;
};

}  // namespace

struct BleHid::Impl {
  HidSharedState st;
  bool running = false;
  NimBLEServer* server = nullptr;
  std::unique_ptr<NimBLEHIDDevice> hid;
  std::unique_ptr<HidServerCbs> serverCbs;
  NimBLECharacteristic* inputKbd = nullptr;
  NimBLECharacteristic* inputMouse = nullptr;
  NimBLECharacteristic* inputConsumer = nullptr;
};

BleHid::BleHid() : impl_(std::make_unique<Impl>()) {}

BleHid::~BleHid() { end(); }

bool BleHid::begin(uint8_t batteryPct) {
  if (impl_->running) return true;

  // Enforce ESP32-S3 radio exclusivity: Wi-Fi must be fully off before NimBLE starts.
  WifiRadioGuard wifiOff(true);
  wifiOff.teardownNow();

  impl_->st.mutex = xSemaphoreCreateMutex();
  if (!impl_->st.mutex) return false;
  impl_->st.connected = false;
  impl_->st.encrypted = false;
  impl_->st.needRestartAdv = false;
  impl_->st.connHandle = BLE_HS_CONN_HANDLE_NONE;
  impl_->st.peerAddr.clear();

  NimBLEDevice::init(kHidDeviceName);

  // Derive a deterministic Static Random BLE address from the public MAC so HID hosts
  // see a completely separate BLE identity from the Android Sync GATT server.
  uint8_t rndAddr[6] = {};
  std::memcpy(rndAddr, NimBLEDevice::getAddress().getBase()->val, 6);
  rndAddr[0] ^= 0x5Au;
  rndAddr[5] |= 0xC0u;  // Bluetooth Static Random Address requires top 2 MSB bits = 11
  if (NimBLEDevice::setOwnAddr(rndAddr)) {
    NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM);
  }

  NimBLEDevice::setPower(ESP_PWR_LVL_P9);
  NimBLEDevice::setSecurityAuth(true, false, true);  // Bonding + LE Secure Connections (Just Works)
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
  NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);

  impl_->server = NimBLEDevice::createServer();
  impl_->serverCbs = std::make_unique<HidServerCbs>(&impl_->st);
  impl_->server->setCallbacks(impl_->serverCbs.get());
  impl_->server->advertiseOnDisconnect(true);

  impl_->hid = std::make_unique<NimBLEHIDDevice>(impl_->server);
  impl_->hid->setManufacturer("InkBrain");
  impl_->hid->setPnp(0x02, 0xE502, 0xA111, 0x0122);
  impl_->hid->setHidInfo(0x00, 0x02);
  impl_->hid->setReportMap(const_cast<uint8_t*>(kHidReportMap), sizeof(kHidReportMap));

  impl_->inputKbd = impl_->hid->getInputReport(1);
  impl_->hid->getOutputReport(1);
  impl_->inputMouse = impl_->hid->getInputReport(2);
  impl_->inputConsumer = impl_->hid->getInputReport(3);
  impl_->hid->setBatteryLevel(batteryPct, false);

  impl_->server->start();

  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData advData;
  advData.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  advData.setAppearance(GENERIC_HID);
  advData.addServiceUUID(impl_->hid->getHidService()->getUUID());
  adv->setAdvertisementData(advData);

  NimBLEAdvertisementData scanResp;
  scanResp.setName(kHidDeviceName);
  adv->setScanResponseData(scanResp);
  adv->start();

  impl_->running = true;
  return true;
}

void BleHid::end() {
  if (!impl_) return;
  if (impl_->running) {
    NimBLEDevice::deinit(true);
    impl_->hid.reset();
    impl_->serverCbs.reset();
    impl_->server = nullptr;
    impl_->inputKbd = nullptr;
    impl_->inputMouse = nullptr;
    impl_->inputConsumer = nullptr;
    impl_->running = false;
  }
  if (impl_->st.mutex) {
    vSemaphoreDelete(impl_->st.mutex);
    impl_->st.mutex = nullptr;
  }
  impl_->st.connected = false;
  impl_->st.encrypted = false;
  impl_->st.needRestartAdv = false;
  impl_->st.connHandle = BLE_HS_CONN_HANDLE_NONE;
}

bool BleHid::isRunning() const { return impl_ && impl_->running; }

void BleHid::poll(BleHidSnapshot& out) {
  out = BleHidSnapshot{};
  if (!impl_ || !impl_->running || !impl_->st.mutex) return;

  bool restartAdv = false;
  if (xSemaphoreTake(impl_->st.mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    out.running = impl_->running;
    out.connected = impl_->st.connected;
    out.encrypted = impl_->st.encrypted;
    out.peerAddr = impl_->st.peerAddr;
    restartAdv = impl_->st.needRestartAdv;
    impl_->st.needRestartAdv = false;
    xSemaphoreGive(impl_->st.mutex);
  }
  if (restartAdv) {
    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    if (adv && !adv->isAdvertising()) adv->start();
  }
}

void BleHid::setBatteryLevel(uint8_t batteryPct) {
  if (!impl_ || !impl_->running || !impl_->hid) return;
  impl_->hid->setBatteryLevel(batteryPct, true);
}

void BleHid::sendKeyTap(HidKeyCombo combo) {
  if (!impl_ || !impl_->running || !impl_->inputKbd || !combo.valid()) return;
  uint8_t down[8] = {combo.mod, 0x00, combo.key, 0, 0, 0, 0, 0};
  uint8_t up[8] = {0, 0, 0, 0, 0, 0, 0, 0};
  impl_->inputKbd->setValue(down, sizeof(down));
  impl_->inputKbd->notify();
  delay(8);
  impl_->inputKbd->setValue(up, sizeof(up));
  impl_->inputKbd->notify();
}

void BleHid::sendMouseReport(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel) {
  if (!impl_ || !impl_->running || !impl_->inputMouse) return;
  uint8_t rpt[4] = {
      buttons,
      static_cast<uint8_t>(dx),
      static_cast<uint8_t>(dy),
      static_cast<uint8_t>(wheel),
  };
  impl_->inputMouse->setValue(rpt, sizeof(rpt));
  impl_->inputMouse->notify();
}

void BleHid::sendConsumerTap(uint8_t mask) {
  if (!impl_ || !impl_->running || !impl_->inputConsumer || mask == 0) return;
  uint8_t down[1] = {mask};
  uint8_t up[1] = {0};
  impl_->inputConsumer->setValue(down, sizeof(down));
  impl_->inputConsumer->notify();
  delay(12);
  impl_->inputConsumer->setValue(up, sizeof(up));
  impl_->inputConsumer->notify();
}

void BleHid::clearHidBond(const std::string& hidPeerAddr) {
  if (!impl_ || !impl_->running) return;
  uint16_t handle = BLE_HS_CONN_HANDLE_NONE;
  if (impl_->st.mutex && xSemaphoreTake(impl_->st.mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    handle = impl_->st.connHandle;
    xSemaphoreGive(impl_->st.mutex);
  }
  if (impl_->server && handle != BLE_HS_CONN_HANDLE_NONE) {
    impl_->server->disconnect(handle);
    delay(40);
  }
  if (!hidPeerAddr.empty()) {
    // Delete matching bond regardless of public/random peer address type
    const int n = NimBLEDevice::getNumBonds();
    for (int i = n - 1; i >= 0; --i) {
      NimBLEAddress addr = NimBLEDevice::getBondedAddress(i);
      if (addr.toString() == hidPeerAddr) {
        NimBLEDevice::deleteBond(addr);
      }
    }
  }
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  if (adv && !adv->isAdvertising()) adv->start();
}

}  // namespace inkbrain
