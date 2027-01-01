#pragma once

#include <Arduino.h>
#include <cstdint>

#include "app_context.h"

void draw_home(AppContext& ctx);
void enter_home(AppContext& ctx);
void enter_control_center(AppContext& ctx);
void enter_recording(AppContext& ctx, RecSubState subState);
void enter_vault_browser(AppContext& ctx, const String& dir);
void enter_md_view(AppContext& ctx, const String& path);
void enter_wifi_scan(AppContext& ctx);
void enter_ota_menu(AppContext& ctx);
void enter_usb_msc(AppContext& ctx);
void exit_usb_msc(AppContext& ctx);
void enter_ble_hid(AppContext& ctx);
void stop_ble_hid(AppContext& ctx);
void exit_ble_hid(AppContext& ctx);
void show_banner_and_return(AppContext& ctx, const char* msg, uint32_t durationMs = 1500,
                            AppState returnState = AppState::HOME);
void show_banner_and_return_home(AppContext& ctx, const char* msg, uint32_t durationMs = 1500);
void redraw_for_orientation_change(AppContext& ctx);

// Runs one tick of the active screen (buttons, touch, timers).
// Returns the recommended loop sleep duration in milliseconds.
uint32_t screen_tick(AppContext& ctx);
