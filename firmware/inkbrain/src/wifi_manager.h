#pragma once

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <vector>

#include "core/inkbrain_paths.h"

struct WifiCred {
  String ssid;
  String pass;
};

struct AppConfig {
  std::vector<WifiCred> networks;
  String serverUrl;
  String apiKey;
  bool loaded = false;
};

enum class WifiConnectResult : uint8_t {
  CONNECTED,
  FAILED,
  CANCELLED,
};

void load_app_config(AppConfig& cfg);
bool save_wifi_cred(AppConfig& cfg, const String& ssid, const String& pass);
String url_encode(const String& s);
const char* load_custom_ca_pem();
void invalidate_custom_ca_cache();
bool http_begin_url(HTTPClient& http, WiFiClient& plainClient, WiFiClientSecure& tlsClient,
                    const String& url);
bool check_backend_health(const AppConfig& cfg);
WifiConnectResult connect_known_wifi(const AppConfig& cfg);
void draw_wifi_scan_list(const std::vector<String>& ssids);
