#pragma once

#include <Arduino.h>
#include <cstdint>

struct UiPrefs {
  bool autoRotate = true;
  bool wifiEnabled = true;
  uint8_t frontlightPct = 0;
  uint8_t uiFontOffset = 2;
  uint8_t uiTheme = 0;  // 0 = Classic, 1 = Astro Diner
  bool blePaired = false;
  String bleHidAddr;
  int unreadRepliesCount = 0;
};

void load_ui_prefs(UiPrefs& out);
void save_frontlight_pref(uint8_t pct);
void save_wifi_enabled_pref(bool enabled);
void save_ble_paired_pref(bool paired);
void save_ble_hid_addr_pref(const String& addr);
String load_ble_hid_addr_pref();
void save_auto_rotate_pref(bool enabled);
void save_font_offset_pref(uint8_t offset);
void save_theme_pref(uint8_t theme);
void save_unread_replies_pref(int count);

void load_ota_installed_versions_prefs(String& cpInstalled, String& mmInstalled);
void save_ota_installed_version_pref(const char* key, const String& ver);
String load_ota_slot_name_pref(int slotIdx, const char* fallback);
