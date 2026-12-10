#pragma once

#include <Arduino.h>
#include <cstdint>

#include "app_context.h"

void power_off_device(AppContext& ctx);
void power_off_current_device();
void enter_deep_sleep_current_device();
int64_t rtc_now_epoch(AppContext& ctx);
void load_dismissed_ids(AppContext& ctx);
void save_dismissed_id(AppContext& ctx, const String& id);
void load_reminders_from_sd(AppContext& ctx);
void rebuild_active_notifications(AppContext& ctx);
void enter_deep_sleep_with_reminders(AppContext& ctx);
void load_home_agenda_preview(AppContext& ctx);
