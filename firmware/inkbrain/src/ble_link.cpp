#include "ble_link.h"

#include <Arduino.h>
#include <NimBLEDevice.h>

#include "radio_power_guard.h"
#include "settings_store.h"

namespace inkbrain {

namespace {

bool has_sync_bond_ignoring_hid(const std::string& hidAddr) {
  const int n = NimBLEDevice::getNumBonds();
  for (int i = 0; i < n; ++i) {
    if (hidAddr.empty() || NimBLEDevice::getBondedAddress(i).toString() != hidAddr) {
      return true;
    }
  }
  return false;
}

void delete_sync_bonds_ignoring_hid(const std::string& hidAddr) {
  if (hidAddr.empty()) {
    NimBLEDevice::deleteAllBonds();
    return;
  }
  const int n = NimBLEDevice::getNumBonds();
  for (int i = n - 1; i >= 0; --i) {
    NimBLEAddress addr = NimBLEDevice::getBondedAddress(i);
    if (addr.toString() != hidAddr) {
      NimBLEDevice::deleteBond(addr);
    }
  }
}

struct SharedState {
  std::string hidBondAddr;
  SemaphoreHandle_t mutex = nullptr;
  bool connected = false;
  uint16_t connHandle = BLE_HS_CONN_HANDLE_NONE;
  uint16_t mtu = 23;
  bool linkEncrypted = false;
  bool linkAuthenticated = false;
  uint32_t pendingPasskey = 0;
  std::deque<BleLinkEvent> linkEvents;
  std::deque<std::string> ctrlRxQueue;
  std::deque<std::vector<uint8_t>> dataRxQueue;

  void pushLinkEventLocked(BleLinkEvent ev) {
    if (linkEvents.size() < 16) linkEvents.push_back(ev);
  }
};

class ServerCbs final : public NimBLEServerCallbacks {
 public:
  explicit ServerCbs(SharedState* st) : st_(st) {}

  void onConnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo) override {
    if (xSemaphoreTake(st_->mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
      st_->connected = true;
      st_->connHandle = connInfo.getConnHandle();
      st_->mtu = pServer->getPeerMTU(connInfo.getConnHandle());
      st_->linkEncrypted = connInfo.isEncrypted();
      st_->linkAuthenticated = connInfo.isAuthenticated();
      xSemaphoreGive(st_->mutex);
    }
    pServer->updateConnParams(connInfo.getConnHandle(), 6, 12, 0, 400);
  }

  void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override {
    if (xSemaphoreTake(st_->mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
      st_->connected = false;
      st_->connHandle = BLE_HS_CONN_HANDLE_NONE;
      st_->linkEncrypted = false;
      st_->linkAuthenticated = false;
      st_->pushLinkEventLocked(BleLinkEvent::DISCONNECTED);
      xSemaphoreGive(st_->mutex);
    }
  }

  void onMTUChange(uint16_t mtu, NimBLEConnInfo&) override {
    if (xSemaphoreTake(st_->mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
      st_->mtu = mtu;
      xSemaphoreGive(st_->mutex);
    }
  }

  uint32_t onPassKeyDisplay() override {
    if (has_sync_bond_ignoring_hid(st_->hidBondAddr)) {
      if (xSemaphoreTake(st_->mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        st_->pushLinkEventLocked(BleLinkEvent::REJECT_STRANGER);
        xSemaphoreGive(st_->mutex);
      }
      return 0;
    }
    uint32_t pin = 100000u + (esp_random() % 900000u);
    if (xSemaphoreTake(st_->mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
      st_->pendingPasskey = pin;
      st_->pushLinkEventLocked(BleLinkEvent::SHOW_PASSKEY);
      xSemaphoreGive(st_->mutex);
    }
    return pin;
  }

  void onAuthenticationComplete(NimBLEConnInfo& connInfo) override {
    if (xSemaphoreTake(st_->mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
      st_->linkEncrypted = connInfo.isEncrypted();
      st_->linkAuthenticated = connInfo.isAuthenticated();
      if (!connInfo.isEncrypted() || !connInfo.isAuthenticated()) {
        st_->pushLinkEventLocked(BleLinkEvent::AUTH_FAILED);
      }
      xSemaphoreGive(st_->mutex);
    }
  }

 private:
  SharedState* st_;
};

class CtrlRxCbs final : public NimBLECharacteristicCallbacks {
 public:
  explicit CtrlRxCbs(SharedState* st) : st_(st) {}
  void onWrite(NimBLECharacteristic* pChar, NimBLEConnInfo&) override {
    std::string val = pChar->getValue();
    if (val.empty()) return;
    if (xSemaphoreTake(st_->mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
      if (st_->ctrlRxQueue.size() < 32) st_->ctrlRxQueue.push_back(std::move(val));
      xSemaphoreGive(st_->mutex);
    }
  }

 private:
  SharedState* st_;
};

class DataRxCbs final : public NimBLECharacteristicCallbacks {
 public:
  explicit DataRxCbs(SharedState* st) : st_(st) {}
  void onWrite(NimBLECharacteristic* pChar, NimBLEConnInfo&) override {
    std::string val = pChar->getValue();
    if (val.size() < ble::kDataHeaderBytes) return;
    std::vector<uint8_t> pkt(val.begin(), val.end());
    if (xSemaphoreTake(st_->mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
      if (st_->dataRxQueue.size() < 48) st_->dataRxQueue.push_back(std::move(pkt));
      xSemaphoreGive(st_->mutex);
    }
  }

 private:
  SharedState* st_;
};

}  // namespace

struct BleLink::Impl {
  SharedState st;
  bool initialized = false;
  NimBLEServer* server = nullptr;
  NimBLECharacteristic* ctrlTx = nullptr;
  NimBLECharacteristic* dataTx = nullptr;
  std::unique_ptr<ServerCbs> serverCbs;
  std::unique_ptr<CtrlRxCbs> ctrlRxCbs;
  std::unique_ptr<DataRxCbs> dataRxCbs;
};

BleLink::BleLink() : impl_(std::make_unique<Impl>()) {}

BleLink::~BleLink() {
  if (!impl_) return;
  if (impl_->initialized) {
    NimBLEDevice::deinit(true);
    impl_->initialized = false;
  }
  if (impl_->st.mutex) {
    vSemaphoreDelete(impl_->st.mutex);
    impl_->st.mutex = nullptr;
  }
}

bool BleLink::begin(const char* deviceName) {
  impl_->st.mutex = xSemaphoreCreateMutex();
  if (!impl_->st.mutex) return false;

  String hidSaved = load_ble_hid_addr_pref();
  impl_->st.hidBondAddr = hidSaved.c_str();
  NimBLEDevice::init(deviceName);
  NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_PUBLIC);
  impl_->initialized = true;
  NimBLEDevice::setMTU(517);
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);
  NimBLEDevice::setSecurityAuth(true, true, true);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);
  NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
  NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);

  impl_->server = NimBLEDevice::createServer();
  impl_->serverCbs = std::make_unique<ServerCbs>(&impl_->st);
  impl_->server->setCallbacks(impl_->serverCbs.get());

  NimBLEService* svc = impl_->server->createService(ble::kServiceUuid);
  NimBLECharacteristic* ctrlRx = svc->createCharacteristic(
      ble::kCtrlRxUuid,
      NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::WRITE_AUTHEN);
  impl_->ctrlTx = svc->createCharacteristic(
      ble::kCtrlTxUuid, NIMBLE_PROPERTY::NOTIFY);
  impl_->dataTx = svc->createCharacteristic(
      ble::kDataTxUuid, NIMBLE_PROPERTY::NOTIFY);
  NimBLECharacteristic* dataRx = svc->createCharacteristic(
      ble::kDataRxUuid,
      NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC |
          NIMBLE_PROPERTY::WRITE_AUTHEN);

  impl_->ctrlRxCbs = std::make_unique<CtrlRxCbs>(&impl_->st);
  impl_->dataRxCbs = std::make_unique<DataRxCbs>(&impl_->st);
  ctrlRx->setCallbacks(impl_->ctrlRxCbs.get());
  dataRx->setCallbacks(impl_->dataRxCbs.get());
  impl_->server->start();

  // Split ADV (Flags + 128-bit UUID = 21 bytes) and ScanResponse (Name = 20 bytes)
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData advData;
  advData.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  advData.addServiceUUID(NimBLEUUID(ble::kServiceUuid));
  adv->setAdvertisementData(advData);

  NimBLEAdvertisementData scanResp;
  scanResp.setName(deviceName);
  adv->setScanResponseData(scanResp);
  adv->start();
  return true;
}

void BleLink::poll(BleLinkSnapshot& out) {
  out = BleLinkSnapshot{};
  out.connHandle = BLE_HS_CONN_HANDLE_NONE;
  if (!impl_ || !impl_->st.mutex) return;

  if (xSemaphoreTake(impl_->st.mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    out.connected = impl_->st.connected;
    out.connHandle = impl_->st.connHandle;
    out.peerMtu = impl_->st.mtu;
    out.linkEncrypted = impl_->st.linkEncrypted;
    out.linkAuthenticated = impl_->st.linkAuthenticated;
    out.pendingPasskey = impl_->st.pendingPasskey;
    out.linkEvents.swap(impl_->st.linkEvents);
    if (out.linkEncrypted && out.linkAuthenticated) {
      out.ctrlRxBatch.swap(impl_->st.ctrlRxQueue);
      out.dataRxBatch.swap(impl_->st.dataRxQueue);
    } else {
      impl_->st.ctrlRxQueue.clear();
      impl_->st.dataRxQueue.clear();
    }
    xSemaphoreGive(impl_->st.mutex);
  }
}

void BleLink::sendCtrl(const uint8_t* data, size_t len) {
  if (!impl_ || !impl_->ctrlTx) return;
  impl_->ctrlTx->setValue(data, len);
  impl_->ctrlTx->notify();
}

void BleLink::sendData(const uint8_t* data, size_t len) {
  if (!impl_ || !impl_->dataTx) return;
  impl_->dataTx->setValue(data, len);
  impl_->dataTx->notify();
}

void BleLink::disconnect(uint16_t connHandle) {
  if (!impl_ || !impl_->server || connHandle == BLE_HS_CONN_HANDLE_NONE) return;
  impl_->server->disconnect(connHandle);
}

bool BleLink::hasBonds() const {
  return has_sync_bond_ignoring_hid(impl_->st.hidBondAddr);
}

void BleLink::deleteAllBonds() {
  delete_sync_bonds_ignoring_hid(impl_->st.hidBondAddr);
}

}  // namespace inkbrain

void ble_clear_all_bonds() {
  inkbrain::WifiRadioGuard wifiOff(true);
  wifiOff.teardownNow();
  String hidSaved = load_ble_hid_addr_pref();
  NimBLEDevice::init(inkbrain::ble::kDeviceName);
  inkbrain::delete_sync_bonds_ignoring_hid(hidSaved.c_str());
  NimBLEDevice::deinit(true);
}
