#include "wifi_manager.h"

#include <ArduinoJson.h>
#include <InputManager.h>
#include <SDCardManager.h>
#include <algorithm>
#include <string>
#include <string_view>

#include "inkbrain_core.h"
#include "radio_power_guard.h"
#include "sd_atomic.h"
#include "ui_screens.h"

extern InputManager g_input;

namespace {

// Let's Encrypt ISRG Root X1 (valid through 2035-06-04) — fail-closed TLS pinning.
const char INKBRAIN_ISRG_ROOT_X1_PEM[] PROGMEM = R"PEM(
-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC
jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc
oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq
4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA
mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d
emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=
-----END CERTIFICATE-----
)PEM";

enum class CaCacheState : uint8_t {
  UNLOADED,
  LOADED_CUSTOM,
  USING_BUILTIN,
};

CaCacheState s_caCacheState = CaCacheState::UNLOADED;
String s_customCa;

}  // namespace

void load_app_config(AppConfig& cfg) {
  auto& sd = SDCardManager::getInstance();
  cfg.networks.clear();
  cfg.loaded = false;
  if (!sd.exists(inkbrain::paths::kConfigPath)) return;
  FsFile f = sd.open(inkbrain::paths::kConfigPath, O_RDONLY);
  if (!f) return;

  JsonDocument doc;
  if (deserializeJson(doc, f) == DeserializationError::Ok) {
    cfg.serverUrl = doc["server_url"] | "";
    cfg.apiKey = doc["api_key"] | "";
    if (doc["wifi_networks"].is<JsonArray>()) {
      for (JsonObject obj : doc["wifi_networks"].as<JsonArray>()) {
        String s = obj["ssid"] | "";
        String p = obj["pass"] | "";
        if (s.length() > 0) cfg.networks.push_back({s, p});
      }
    } else if (doc["wifi_ssid"].is<const char*>()) {
      String s = doc["wifi_ssid"] | "";
      if (s.length() > 0) cfg.networks.push_back({s, doc["wifi_pass"] | ""});
    }
    cfg.loaded = cfg.serverUrl.length() > 0 && !cfg.networks.empty();
  }
  f.close();
}

bool save_wifi_cred(AppConfig& cfg, const String& ssid, const String& pass) {
  auto& sd = SDCardManager::getInstance();
  bool updated = false;
  for (auto& n : cfg.networks) {
    if (n.ssid == ssid) {
      n.pass = pass;
      updated = true;
      break;
    }
  }
  if (!updated) cfg.networks.push_back({ssid, pass});

  if (!sd.exists("/config")) sd.mkdir("/config");
  String tmpPath = String(inkbrain::paths::kConfigPath) + ".tmp";
  if (sd.exists(tmpPath.c_str())) sd.remove(tmpPath.c_str());
  FsFile f = sd.open(tmpPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
  if (!f) return false;

  JsonDocument doc;
  doc["server_url"] = cfg.serverUrl;
  doc["api_key"] = cfg.apiKey;
  JsonArray arr = doc["wifi_networks"].to<JsonArray>();
  for (const auto& n : cfg.networks) {
    JsonObject o = arr.add<JsonObject>();
    o["ssid"] = n.ssid;
    o["pass"] = n.pass;
  }
  size_t written = serializeJsonPretty(doc, f);
  f.sync();
  f.close();
  if (written == 0 || !atomic_replace_from_tmp(inkbrain::paths::kConfigPath, tmpPath)) {
    sd.remove(tmpPath.c_str());
    return false;
  }
  cfg.loaded = cfg.serverUrl.length() > 0 && !cfg.networks.empty();
  return true;
}

String url_encode(const String& s) {
  std::string enc = inkbrain::url_encode_std(std::string_view(s.c_str(), s.length()));
  return String(enc.c_str());
}

void invalidate_custom_ca_cache() {
  s_caCacheState = CaCacheState::UNLOADED;
  s_customCa = "";
}

const char* load_custom_ca_pem() {
  if (s_caCacheState == CaCacheState::UNLOADED) {
    s_customCa = "";
    auto& sd = SDCardManager::getInstance();
    if (sd.ready() && sd.exists(inkbrain::paths::kCustomCaPath)) {
      FsFile f = sd.open(inkbrain::paths::kCustomCaPath, O_RDONLY);
      if (f) {
        uint64_t sz = f.fileSize();
        if (sz > 0 && sz <= 16384) {
          s_customCa.reserve(static_cast<unsigned int>(sz));
          while (f.available()) {
            int c = f.read();
            if (c < 0) break;
            s_customCa += static_cast<char>(c);
          }
        }
        f.close();
      }
    }
    s_caCacheState =
        s_customCa.length() > 0 ? CaCacheState::LOADED_CUSTOM : CaCacheState::USING_BUILTIN;
  }
  return (s_caCacheState == CaCacheState::LOADED_CUSTOM)
             ? s_customCa.c_str()
             : INKBRAIN_ISRG_ROOT_X1_PEM;
}

bool http_begin_url(HTTPClient& http, WiFiClient& plainClient, WiFiClientSecure& tlsClient,
                    const String& url) {
  if (url.startsWith("https://")) {
    tlsClient.setCACert(load_custom_ca_pem());
    return http.begin(tlsClient, url);
  }
  return http.begin(plainClient, url);
}

bool check_backend_health(const AppConfig& cfg) {
  if (cfg.serverUrl.isEmpty() || WiFi.status() != WL_CONNECTED) return false;
  std::string baseStd = inkbrain::strip_trailing_slashes(
      std::string_view(cfg.serverUrl.c_str(), cfg.serverUrl.length()));
  String base(baseStd.c_str());

  WiFiClient plainClient;
  WiFiClientSecure tlsClient;
  HTTPClient http;
  http.setTimeout(2500);
  http.setConnectTimeout(2500);
  if (!http_begin_url(http, plainClient, tlsClient, base + "/health")) return false;
  int code = http.GET();
  http.end();
  return code == 200;
}

WifiConnectResult connect_known_wifi(const AppConfig& cfg) {
  if (cfg.networks.empty()) return WifiConnectResult::FAILED;
  inkbrain::WifiRadioGuard radioGuard(true);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(false);

  int n = WiFi.scanNetworks();
  g_input.update();
  if (g_input.wasReleased(InputManager::BTN_UP)) {
    WiFi.scanDelete();
    return WifiConnectResult::CANCELLED;
  }

  std::vector<std::pair<int, size_t>> candidates;
  for (int i = 0; i < n; ++i) {
    String foundSsid = WiFi.SSID(i);
    for (size_t j = 0; j < cfg.networks.size(); ++j) {
      if (foundSsid == cfg.networks[j].ssid) {
        candidates.push_back({WiFi.RSSI(i), j});
        break;
      }
    }
  }
  WiFi.scanDelete();

  std::sort(candidates.begin(), candidates.end(),
            [](const auto& a, const auto& b) { return a.first > b.first; });

  for (const auto& cand : candidates) {
    const auto& net = cfg.networks[cand.second];
    WiFi.begin(net.ssid.c_str(), net.pass.c_str());
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 8000) {
      g_input.update();
      if (g_input.wasReleased(InputManager::BTN_UP)) {
        return WifiConnectResult::CANCELLED;
      }
      delay(200);
    }
    if (WiFi.status() == WL_CONNECTED) {
      radioGuard.release();
      return WifiConnectResult::CONNECTED;
    }
    WiFi.disconnect(false);
  }
  return WifiConnectResult::FAILED;
}

void draw_wifi_scan_list(const std::vector<String>& ssids) {
  ui_draw_wifi_scan_screen(ssids);
}
