#include "settings_store.h"

#include <Preferences.h>
#include <cstdio>

namespace {
constexpr const char* kUiNamespace = "inkbrain_ui";
constexpr const char* kOtaNamespace = "inkbrain_ota";
}  // namespace

void load_ui_prefs(UiPrefs& out) {
  Preferences prefs;
  if (!prefs.begin(kUiNamespace, true)) return;
  out.autoRotate = prefs.getBool("auto_rot", true);
  out.wifiEnabled = prefs.getBool("wifi_en", true);
  out.frontlightPct = prefs.getUChar("fl_pct", 0);
  out.uiFontOffset = prefs.getUChar("font_off", 2);
  if (out.uiFontOffset > 4) out.uiFontOffset = 2;
  out.uiTheme = prefs.getUChar("ui_theme", 0);
  if (out.uiTheme > 1) out.uiTheme = 0;
  out.blePaired = prefs.getBool("ble_pair", false);
  out.bleHidAddr = prefs.getString("ble_haddr", "");
  out.unreadRepliesCount = prefs.getInt("ask_unread", 0);
  prefs.end();
}

void save_frontlight_pref(uint8_t pct) {
  Preferences prefs;
  if (prefs.begin(kUiNamespace, false)) {
    prefs.putUChar("fl_pct", pct);
    prefs.end();
  }
}

void save_wifi_enabled_pref(bool enabled) {
  Preferences prefs;
  if (prefs.begin(kUiNamespace, false)) {
    prefs.putBool("wifi_en", enabled);
    prefs.end();
  }
}

void save_ble_paired_pref(bool paired) {
  Preferences prefs;
  if (prefs.begin(kUiNamespace, false)) {
    prefs.putBool("ble_pair", paired);
    prefs.end();
  }
}

void save_ble_hid_addr_pref(const String& addr) {
  Preferences prefs;
  if (prefs.begin(kUiNamespace, false)) {
    prefs.putString("ble_haddr", addr);
    prefs.end();
  }
}

String load_ble_hid_addr_pref() {
  Preferences prefs;
  if (!prefs.begin(kUiNamespace, true)) return "";
  String out = prefs.getString("ble_haddr", "");
  prefs.end();
  return out;
}

void save_auto_rotate_pref(bool enabled) {
  Preferences prefs;
  if (prefs.begin(kUiNamespace, false)) {
    prefs.putBool("auto_rot", enabled);
    prefs.end();
  }
}

void save_font_offset_pref(uint8_t offset) {
  Preferences prefs;
  if (prefs.begin(kUiNamespace, false)) {
    prefs.putUChar("font_off", offset);
    prefs.end();
  }
}

void save_theme_pref(uint8_t theme) {
  Preferences prefs;
  if (prefs.begin(kUiNamespace, false)) {
    prefs.putUChar("ui_theme", theme);
    prefs.end();
  }
}

void save_unread_replies_pref(int count) {
  Preferences prefs;
  if (prefs.begin(kUiNamespace, false)) {
    prefs.putInt("ask_unread", count);
    prefs.end();
  }
}

void load_ota_installed_versions_prefs(String& cpInstalled, String& mmInstalled) {
  Preferences prefs;
  if (prefs.begin(kOtaNamespace, true)) {
    cpInstalled = prefs.getString("cp_ver", "v2.0.0");
    mmInstalled = prefs.getString("mm_ver", "de50aac");
    prefs.end();
  }
}

void save_ota_installed_version_pref(const char* key, const String& ver) {
  Preferences prefs;
  if (prefs.begin(kOtaNamespace, false)) {
    prefs.putString(key, ver);
    prefs.end();
  }
}

String load_ota_slot_name_pref(int slotIdx, const char* fallback) {
  Preferences prefs;
  if (!prefs.begin(kOtaNamespace, true)) return String(fallback);
  char key[16];
  snprintf(key, sizeof(key), "name_ota_%d", slotIdx);
  String out = prefs.getString(key, fallback);
  prefs.end();
  return out;
}
