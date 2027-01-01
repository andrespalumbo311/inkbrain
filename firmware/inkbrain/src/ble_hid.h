#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "core/hid_core.h"

namespace inkbrain {

struct BleHidSnapshot {
  bool running = false;
  bool connected = false;
  bool encrypted = false;
  std::string peerAddr;
};

// Composite BLE HID (HOGP) peripheral: Keyboard (IT scancodes) + Relative Mouse/Scroll + Consumer Vol +/-.
// Uses a dedicated static random BLE address ("InkBrain-Pad") so HID pairing never collides with
// Android Sync GATT caching or bonding on the factory public MAC ("InkBrain-PaperMono").
class BleHid {
 public:
  BleHid();
  ~BleHid();

  BleHid(const BleHid&) = delete;
  BleHid& operator=(const BleHid&) = delete;

  bool begin(uint8_t batteryPct = 100);
  void end();
  bool isRunning() const;

  void poll(BleHidSnapshot& out);
  void setBatteryLevel(uint8_t batteryPct);

  void sendKeyTap(HidKeyCombo combo);
  void sendMouseReport(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel);
  void sendConsumerTap(uint8_t mask);

  // Deletes only the stored HID peer bond (preserving Android Sync bond) and restarts advertising.
  void clearHidBond(const std::string& hidPeerAddr);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace inkbrain
