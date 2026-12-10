#pragma once

#include <Arduino.h>
#include <esp_partition.h>

#include "core/sync_core.h"
#include "wifi_manager.h"

using SlotUpdateState = inkbrain::SlotUpdateState;
using StatusCallback = void (*)(const char* msg);

struct OtaStatusInfo {
  String cpInstalled = "v2.0.0";
  String cpLatest = "?";
  uint32_t cpSize = 0;
  String mmInstalled = "de50aac";
  String mmLatest = "?";
  uint32_t mmSize = 0;
};

void load_ota_installed_versions(OtaStatusInfo& info);
void save_ota_installed_version(const char* key, const String& ver);
SlotUpdateState slot_update_state(const String& latest, const String& installed);
bool fetch_ota_check(const AppConfig& cfg, OtaStatusInfo& info,
                     StatusCallback onStatus, String& outErrorMsg);
void draw_ota_screen(const OtaStatusInfo& info);
bool perform_slot_ota(const AppConfig& cfg, const char* appName,
                      esp_partition_subtype_t subtype, const String& newVer,
                      const char* prefsKey, StatusCallback onStatus,
                      String& outResultMsg);
bool reboot_to_app_partition(esp_partition_subtype_t subtype, void (*onBeforeReboot)() = nullptr);
