#include <Arduino.h>
#include <BoardConfig.h>
#include <esp_sleep.h>

#include "app_context.h"
#include "audio_recorder.h"
#include "epd_canvas.h"
#include "radio_power_guard.h"
#include "reminders_notif.h"
#include "screens.h"
#include "settings_store.h"
#include "ui_icons.h"
#include "wifi_manager.h"

namespace {

void execute_power_action(AppContext& ctx, inkbrain::PowerButtonAction action) {
  if (action == inkbrain::PowerButtonAction::NONE) return;
  if (ctx.state == AppState::RECORDING || ctx.rec.isActive()) {
    stop_recording(ctx);
    ctx.setState(AppState::HOME);
  }
  if (ctx.state == AppState::USB_MSC) {
    ctx.hw.usbMsc.end();
    ctx.setState(AppState::HOME);
  }
  if (ctx.state == AppState::BLE_HID) {
    stop_ble_hid(ctx);
    ctx.setState(AppState::HOME);
  }
  if (action == inkbrain::PowerButtonAction::POWER_OFF) {
    power_off_device(ctx);
  } else {
    enter_deep_sleep_with_reminders(ctx);
  }
  ctx.lastActivityMs = millis();
}

void handle_global_power_button(AppContext& ctx) {
  const uint32_t nowMs = millis();
  if (g_input.wasReleased(InputManager::BTN_POWER)) {
    const auto action = ctx.powerBtn.onRelease(nowMs);
    ctx.lastActivityMs = nowMs;
    execute_power_action(ctx, action);
  }
  const auto timeoutAction = ctx.powerBtn.tick(millis());
  execute_power_action(ctx, timeoutAction);
}

void poll_imu_auto_rotate(AppContext& ctx) {
  if (!ctx.prefs.autoRotate || !ctx.hw.imu.present()) return;
  if (!state_allows_auto_rotate(ctx.state)) return;
  if (millis() - ctx.lastImuPollMs < 1000) return;

  ctx.lastImuPollMs = millis();
  Imu::Sample s{};
  if (!ctx.hw.imu.read(s)) return;

  if (ctx.orientation.update(s.ay)) {
    g_canvas.setInverted180(ctx.orientation.isInverted());
    redraw_for_orientation_change(ctx);
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  BoardConfig::holdPowerRails();

  auto& ctx = app_ctx();
  g_display.begin();
  inkbrain::power_down_unused_radios();
  g_display.requestResync();
  set_cpu_profile(CpuProfile::NORMAL_240);
  registerBusyCpuThrottle(g_display, apply_current_cpu_profile);
  g_input.begin();
  ctx.hw.led.begin();
  ctx.hw.rtc.begin();
  ctx.hw.frontlight.begin();
  ctx.hw.imu.begin();

  load_ui_prefs(ctx.prefs);
  g_uiFontOffset = ctx.prefs.uiFontOffset;
  g_uiTheme = ctx.prefs.uiTheme;

  if (ctx.prefs.frontlightPct > 0) ctx.hw.frontlight.setBrightness(ctx.prefs.frontlightPct);
  sync_imu_power(ctx);

  ensure_sd_dirs(ctx);
  load_app_config(ctx.config);
  discover_installed_apps(ctx);
  load_dismissed_ids(ctx);
  load_reminders_from_sd(ctx);
  rebuild_active_notifications(ctx);
  load_home_agenda_preview(ctx);
  ctx.pendingWavCount = count_pending_wavs();

  init_ttf_renderer();

  draw_home(ctx);
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER) {
    enter_deep_sleep_with_reminders(ctx);
  }
  ctx.powerBtn.armStartupGuard(millis());
  ctx.lastActivityMs = millis();
}

void loop() {
  auto& ctx = app_ctx();
  g_input.update();

  handle_global_power_button(ctx);
  poll_imu_auto_rotate(ctx);

  const uint32_t sleepMs = screen_tick(ctx);

  if (state_allows_inactivity_sleep(ctx.state) &&
      millis() - ctx.lastActivityMs >= INACTIVITY_TIMEOUT_MS) {
    enter_deep_sleep_with_reminders(ctx);
    ctx.lastActivityMs = millis();
  }
  delay(sleepMs);
}
