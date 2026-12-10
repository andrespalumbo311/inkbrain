#pragma once

#include <Arduino.h>
#include <M5Pm1.h>
#include <WiFi.h>
#include <Wire.h>

namespace inkbrain {

// Deterministically powers down peripheral radios that InkBrain does not use
// (LoRa SX1262 via M5PM1 GPIO2 + ST25R3916 NFC frontend over I2C).
// Must be called on every boot so stale PMIC/I2C state left by sibling firmware
// slots (e.g., MonoMesh) or USB reflashes cannot drain battery.
inline void power_down_unused_radios() {
#if defined(FREEINK_DEVICE_PAPERMONO)
  // 1. Cut SX1262 LoRa rail via M5PM1 GPIO2 (LoRa_EN = LOW, push-pull output).
  constexpr uint8_t M5PM1_GPIO2_LORA_EN = 1u << 2;
  freeink::m5pm1::beginBus();
  freeink::m5pm1::updateReg(freeink::m5pm1::REG_GPIO_FUNC0, M5PM1_GPIO2_LORA_EN, 0);
  freeink::m5pm1::updateReg(freeink::m5pm1::REG_GPIO_MODE, 0, M5PM1_GPIO2_LORA_EN);
  freeink::m5pm1::updateReg(freeink::m5pm1::REG_GPIO_DRV, M5PM1_GPIO2_LORA_EN, 0);
  freeink::m5pm1::updateReg(freeink::m5pm1::REG_GPIO_OUT, 0, M5PM1_GPIO2_LORA_EN);

  // 2. Put ST25R3916 NFC frontend (I2C 0x50) into Power-Down if present.
  //    Safe no-op on PaperMono-Lite (NACKs 0x50).
  constexpr uint8_t ST25R3916_I2C_ADDR = 0x50;
  constexpr uint8_t ST25R3916_REG_OP_CONTROL = 0x02;
  Wire.beginTransmission(ST25R3916_I2C_ADDR);
  if (Wire.endTransmission() == 0) {
    Wire.beginTransmission(ST25R3916_I2C_ADDR);
    Wire.write(ST25R3916_REG_OP_CONTROL);
    Wire.write(0x00);  // en=0, rx_en=0, tx_en=0 -> Power-Down mode
    Wire.endTransmission();
  }
#endif
}

// RAII guard enforcing deterministic Wi-Fi teardown on every exit path
// (critical for ESP32-S3 Wi-Fi/BLE radio exclusivity and battery life).
class WifiRadioGuard {
 public:
  explicit WifiRadioGuard(bool active = true) : active_(active) {}
  WifiRadioGuard(const WifiRadioGuard&) = delete;
  WifiRadioGuard& operator=(const WifiRadioGuard&) = delete;

  void arm() { active_ = true; }
  void release() { active_ = false; }

  void teardownNow() {
    if (!active_) return;
    active_ = false;
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }

  ~WifiRadioGuard() { teardownNow(); }

 private:
  bool active_ = false;
};

}  // namespace inkbrain
