#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "core/ble_protocol.h"

namespace inkbrain {

enum class BleLinkEvent : uint8_t {
  SHOW_PASSKEY,
  REJECT_STRANGER,
  AUTH_FAILED,
  DISCONNECTED,
};

struct BleLinkSnapshot {
  bool connected = false;
  uint16_t connHandle = 0xFFFFu;
  uint16_t peerMtu = 23;
  bool linkEncrypted = false;
  bool linkAuthenticated = false;
  uint32_t pendingPasskey = 0;
  std::deque<BleLinkEvent> linkEvents;
  std::deque<std::string> ctrlRxBatch;
  std::deque<std::vector<uint8_t>> dataRxBatch;
};

// Thin RAII wrapper around ESP32-S3 NimBLE GATT server, callbacks, and
// mutex-protected queues. All NimBLE callbacks remain strictly non-blocking.
class BleLink {
 public:
  BleLink();
  ~BleLink();

  BleLink(const BleLink&) = delete;
  BleLink& operator=(const BleLink&) = delete;

  bool begin(const char* deviceName = ble::kDeviceName);
  void poll(BleLinkSnapshot& out);

  void sendCtrl(const uint8_t* data, size_t len);
  void sendData(const uint8_t* data, size_t len);
  void disconnect(uint16_t connHandle);

  bool hasBonds() const;
  void deleteAllBonds();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace inkbrain
