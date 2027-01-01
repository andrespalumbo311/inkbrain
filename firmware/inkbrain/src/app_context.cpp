#include "app_context.h"

#include <cstdio>
#include <cstring>
#include <esp_ota_ops.h>

EInkDisplay g_display(BoardConfig::PAPER_MONO.display.sclk,
                      BoardConfig::PAPER_MONO.display.mosi,
                      BoardConfig::PAPER_MONO.display.cs,
                      BoardConfig::PAPER_MONO.display.dc,
                      BoardConfig::PAPER_MONO.display.rst,
                      BoardConfig::PAPER_MONO.display.busy);
PortraitCanvas g_canvas(g_display);
InputManager g_input;
TtfMarkdownRenderer g_ttf;
uint8_t g_uiFontOffset = 2;
uint8_t g_uiTheme = 0;

namespace {
std::atomic<uint8_t> s_cpuProfile{static_cast<uint8_t>(CpuProfile::NORMAL_240)};
}  // namespace

void AppContext::setState(AppState next) {
  if (state == next) return;
  if (state == AppState::HOME) rem.notifGesture.reset();
  if (state == AppState::CONTROL_CENTER) sliderGesture.reset();
  if (state == AppState::BLE_HID && next != AppState::BLE_HID) {
    bleHid.touchpad.reset();
    bleHid.touchInPad = false;
  }
  if (state == AppState::RECORDING && next != AppState::RECORDING) {
    rec.subState = RecSubState::NONE;
  }
  state = next;
}

AppContext& app_ctx() {
  static AppContext s_ctx;
  return s_ctx;
}

void set_cpu_profile(CpuProfile profile) {
  s_cpuProfile.store(static_cast<uint8_t>(profile));
  apply_current_cpu_profile();
}

void apply_current_cpu_profile() {
  const auto p = static_cast<CpuProfile>(s_cpuProfile.load());
  setCpuFrequencyMhz(p == CpuProfile::LOW_POWER_80 ? 80 : 240);
}

void init_ttf_renderer() {
  if (g_ttf.begin()) {
    g_canvas.setTextHook([](int x, int y, const char* s, int scale, bool black) {
      int px = ui_scale_px(scale);
      g_ttf.drawTextLine(g_canvas, x, y, s, px, black);
    });
  }
}

void sync_imu_power(AppContext& ctx) {
  if (!ctx.hw.imu.present()) return;
  const ImuPowerState desired =
      ctx.prefs.autoRotate ? ImuPowerState::AWAKE : ImuPowerState::ASLEEP;
  if (ctx.imuPower == desired) return;
  if (desired == ImuPowerState::AWAKE) {
    ctx.hw.imu.wake();
  } else {
    ctx.hw.imu.sleep();
  }
  ctx.imuPower = desired;
}

void discover_installed_apps(AppContext& ctx) {
  ctx.installedApps.clear();
  const esp_partition_subtype_t subtypes[] = {
      ESP_PARTITION_SUBTYPE_APP_OTA_0,
      ESP_PARTITION_SUBTYPE_APP_OTA_1,
      ESP_PARTITION_SUBTYPE_APP_OTA_2,
      ESP_PARTITION_SUBTYPE_APP_OTA_3,
  };
  const char* defaults[] = {"APP 0", "APP 1", "APP 2", "APP 3"};

  for (int i = 0; i < 4; ++i) {
    const esp_partition_t* part =
        esp_partition_find_first(ESP_PARTITION_TYPE_APP, subtypes[i], nullptr);
    if (!part) continue;
    esp_app_desc_t desc{};
    if (esp_ota_get_partition_description(part, &desc) != ESP_OK) continue;

    String lbl;
    if (desc.project_name[0] != 0 && strcmp(desc.project_name, "arduino-lib-builder") != 0) {
      lbl = String(desc.project_name);
      lbl.toUpperCase();
    } else {
      lbl = load_ota_slot_name_pref(i, defaults[i]);
    }
    if (lbl.length() > 10) lbl = lbl.substring(0, 10);
    ctx.installedApps.push_back({subtypes[i], lbl});
  }
}

void format_clock_hhmm(AppContext& ctx, char* out, size_t n) {
  Rtc::DateTime dt{};
  if (ctx.hw.rtc.present() && ctx.hw.rtc.now(dt) && dt.year >= 2024) {
    snprintf(out, n, "%02u:%02u", static_cast<unsigned>(dt.hour),
             static_cast<unsigned>(dt.minute));
  } else {
    snprintf(out, n, "--:--");
  }
}
