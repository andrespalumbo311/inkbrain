#include "ota_updater.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <algorithm>
#include <cstdio>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <mbedtls/sha256.h>

#include "radio_power_guard.h"
#include "settings_store.h"
#include "ui_screens.h"

namespace {
inline void emit_status(StatusCallback cb, const char* msg) {
  if (cb) cb(msg);
}
}  // namespace

void load_ota_installed_versions(OtaStatusInfo& info) {
  load_ota_installed_versions_prefs(info.cpInstalled, info.mmInstalled);
}

void save_ota_installed_version(const char* key, const String& ver) {
  save_ota_installed_version_pref(key, ver);
}

SlotUpdateState slot_update_state(const String& latest, const String& installed) {
  return inkbrain::evaluate_slot_update(
      std::string_view(latest.c_str(), latest.length()),
      std::string_view(installed.c_str(), installed.length()));
}

bool fetch_ota_check(const AppConfig& cfg, OtaStatusInfo& info,
                     StatusCallback onStatus, String& outErrorMsg) {
  outErrorMsg = "";
  load_ota_installed_versions(info);
  emit_status(onStatus, "Connecting Wi-Fi for OTA check...");
  if (connect_known_wifi(cfg) != WifiConnectResult::CONNECTED) {
    outErrorMsg = "Wi-Fi not connected";
    return false;
  }
  inkbrain::WifiRadioGuard radioGuard(true);

  emit_status(onStatus, "Checking OTA updates...");
  HTTPClient http;
  WiFiClient plainClient;
  WiFiClientSecure tlsClient;
  String url = cfg.serverUrl + "/api/v1/ota/check";
  if (!http_begin_url(http, plainClient, tlsClient, url)) {
    outErrorMsg = "OTA check URL error";
    return false;
  }
  http.setTimeout(15000);
  if (!cfg.apiKey.isEmpty()) http.addHeader("X-API-Key", cfg.apiKey);

  int code = http.GET();
  bool ok = false;
  if (code == 200) {
    JsonDocument doc;
    if (deserializeJson(doc, http.getString()) == DeserializationError::Ok) {
      info.cpLatest = doc["crosspoint"]["latest"] | "?";
      info.cpSize = doc["crosspoint"]["size"] | 0U;
      info.mmLatest = doc["monomesh"]["latest"] | "?";
      info.mmSize = doc["monomesh"]["size"] | 0U;
      ok = true;
    }
  }
  http.end();
  if (!ok) {
    char msg[48];
    snprintf(msg, sizeof(msg), "OTA check error (HTTP %d)", code);
    outErrorMsg = msg;
  }
  return ok;
}

void draw_ota_screen(const OtaStatusInfo& info) {
  OtaCardView v;
  v.cpInstalled = info.cpInstalled;
  v.cpLatest = info.cpLatest;
  v.cpSize = info.cpSize;
  v.cpUpdateAvail =
      slot_update_state(info.cpLatest, info.cpInstalled) == SlotUpdateState::UPDATE_AVAILABLE;
  v.mmInstalled = info.mmInstalled;
  v.mmLatest = info.mmLatest;
  v.mmSize = info.mmSize;
  v.mmUpdateAvail =
      slot_update_state(info.mmLatest, info.mmInstalled) == SlotUpdateState::UPDATE_AVAILABLE;
  ui_draw_ota_screen(v);
}

namespace {
bool parse_hex_sha256(const String& hex, uint8_t out[32]) {
  if (hex.length() != 64) return false;
  auto nibble = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
  };
  for (int i = 0; i < 32; ++i) {
    int hi = nibble(hex[i * 2]);
    int lo = nibble(hex[i * 2 + 1]);
    if (hi < 0 || lo < 0) return false;
    out[i] = static_cast<uint8_t>((hi << 4) | lo);
  }
  return true;
}
}  // namespace

bool perform_slot_ota(const AppConfig& cfg, const char* appName,
                      esp_partition_subtype_t subtype, const String& newVer,
                      const char* prefsKey, StatusCallback onStatus,
                      String& outResultMsg) {
  outResultMsg = "";
  const esp_partition_t* part =
      esp_partition_find_first(ESP_PARTITION_TYPE_APP, subtype, nullptr);
  if (!part) {
    outResultMsg = "Target partition not found!";
    return false;
  }

  emit_status(onStatus, "Connecting Wi-Fi for download...");
  if (connect_known_wifi(cfg) != WifiConnectResult::CONNECTED) {
    outResultMsg = "Wi-Fi not connected";
    return false;
  }
  inkbrain::WifiRadioGuard radioGuard(true);

  emit_status(onStatus, "Downloading firmware...\nDo not power off!");
  HTTPClient http;
  WiFiClient plainClient;
  WiFiClientSecure tlsClient;
  String url = cfg.serverUrl + "/api/v1/ota/download/" + String(appName);
  if (!http_begin_url(http, plainClient, tlsClient, url)) {
    outResultMsg = "OTA download URL error";
    return false;
  }
  http.setTimeout(60000);
  if (!cfg.apiKey.isEmpty()) http.addHeader("X-API-Key", cfg.apiKey);
  const char* headerKeys[] = {"X-Firmware-Sha256"};
  http.collectHeaders(headerKeys, 1);

  int code = http.GET();
  int len = http.getSize();
  if (code != 200 || len <= 0 || static_cast<size_t>(len) > part->size) {
    char msg[64];
    snprintf(msg, sizeof(msg), "OTA download error (HTTP %d, %d B)", code, len);
    http.end();
    outResultMsg = msg;
    return false;
  }

  String expectedShaHex = http.header("X-Firmware-Sha256");
  expectedShaHex.trim();
  uint8_t expectedSha[32];
  if (!parse_hex_sha256(expectedShaHex, expectedSha)) {
    http.end();
    outResultMsg = "OTA missing/invalid SHA-256!";
    return false;
  }

  esp_ota_handle_t otaHandle = 0;
  if (esp_ota_begin(part, static_cast<size_t>(len), &otaHandle) != ESP_OK) {
    http.end();
    outResultMsg = "esp_ota_begin failed!";
    return false;
  }

  mbedtls_sha256_context shaCtx;
  mbedtls_sha256_init(&shaCtx);
  mbedtls_sha256_starts(&shaCtx, 0);

  WiFiClient* stream = http.getStreamPtr();
  uint8_t buf[4096];
  int remaining = len;
  bool writeOk = true;
  while (remaining > 0 && http.connected()) {
    size_t avail = stream->available();
    if (avail > 0) {
      size_t toRead = std::min(avail, sizeof(buf));
      int rd = stream->readBytes(buf, toRead);
      if (rd > 0) {
        mbedtls_sha256_update(&shaCtx, buf, static_cast<size_t>(rd));
        if (esp_ota_write(otaHandle, buf, rd) != ESP_OK) {
          writeOk = false;
          break;
        }
        remaining -= rd;
      }
    } else {
      delay(2);
    }
    yield();
  }

  http.end();

  uint8_t actualSha[32];
  mbedtls_sha256_finish(&shaCtx, actualSha);
  mbedtls_sha256_free(&shaCtx);

  if (!writeOk || remaining != 0) {
    esp_ota_abort(otaHandle);
    outResultMsg = "OTA write failed!";
    return false;
  }

  if (memcmp(actualSha, expectedSha, 32) != 0) {
    esp_ota_abort(otaHandle);
    outResultMsg = "OTA checksum mismatch!";
    return false;
  }

  if (esp_ota_end(otaHandle) != ESP_OK) {
    esp_ota_abort(otaHandle);
    outResultMsg = "OTA image validation failed!";
    return false;
  }

  save_ota_installed_version(prefsKey, newVer);
  outResultMsg = "Firmware updated!";
  return true;
}

bool reboot_to_app_partition(esp_partition_subtype_t subtype, void (*onBeforeReboot)()) {
  const esp_partition_t* part =
      esp_partition_find_first(ESP_PARTITION_TYPE_APP, subtype, nullptr);
  if (!part || esp_ota_set_boot_partition(part) != ESP_OK) {
    return false;
  }
  if (onBeforeReboot) onBeforeReboot();
  esp_restart();
  return true;
}
