#include "reminders_notif.h"

#include <ArduinoJson.h>
#include <M5Pm1.h>
#include <PowerManager.h>
#include <SDCardManager.h>
#include <esp_sleep.h>
#include <time.h>

#include <string>
#include <vector>

#include "inkbrain_core.h"
#include "sd_atomic.h"
#include "vault_storage.h"

void power_off_device(AppContext& ctx) {
  SDCardManager::getInstance().shutdown();
  ctx.hw.frontlight.prepareForDeepSleep();
  g_display.deepSleep();
  freeink::PowerManager::powerDownRailsForSleep();
  if (freeink::m5pm1::requestShutdown()) {
    delay(1000);
  }
  freeink::PowerManager::deepSleepUntilPowerButton();
}

void power_off_current_device() {
  power_off_device(app_ctx());
}

void enter_deep_sleep_current_device() {
  enter_deep_sleep_with_reminders(app_ctx());
}

int64_t rtc_now_epoch(AppContext& ctx) {
  Rtc::DateTime dt{};
  if (!ctx.hw.rtc.present() || !ctx.hw.rtc.now(dt) || dt.year < 2024) return 0;
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
  tzset();
  struct tm t = {};
  t.tm_year = static_cast<int>(dt.year) - 1900;
  t.tm_mon = static_cast<int>(dt.month) - 1;
  t.tm_mday = static_cast<int>(dt.day);
  t.tm_hour = static_cast<int>(dt.hour);
  t.tm_min = static_cast<int>(dt.minute);
  t.tm_sec = static_cast<int>(dt.second);
  t.tm_isdst = -1;
  time_t ep = mktime(&t);
  return ep > 0 ? static_cast<int64_t>(ep) : 0;
}

void load_dismissed_ids(AppContext& ctx) {
  ctx.rem.dismissedIds.clear();
  auto& sd = SDCardManager::getInstance();
  if (!ctx.sdOk || !sd.exists(inkbrain::paths::kDismissedPath)) return;
  FsFile f = sd.open(inkbrain::paths::kDismissedPath, O_RDONLY);
  if (!f) return;
  std::vector<std::string> ids;
  String line;
  while (read_sd_line(f, line)) {
    line.trim();
    if (!line.isEmpty()) ids.emplace_back(line.c_str(), line.length());
  }
  f.close();
  inkbrain::prune_dismissed_ids(ids);
  ctx.rem.dismissedIds.reserve(ids.size());
  for (const auto& s : ids) ctx.rem.dismissedIds.push_back(String(s.c_str()));
}

void save_dismissed_id(AppContext& ctx, const String& id) {
  if (id.isEmpty()) return;
  std::vector<std::string> ids;
  ids.reserve(ctx.rem.dismissedIds.size() + 1);
  for (const auto& d : ctx.rem.dismissedIds) ids.emplace_back(d.c_str(), d.length());
  if (!inkbrain::add_dismissed_id(ids, std::string_view(id.c_str(), id.length()))) return;

  ctx.rem.dismissedIds.clear();
  ctx.rem.dismissedIds.reserve(ids.size());
  for (const auto& d : ids) ctx.rem.dismissedIds.push_back(String(d.c_str()));

  auto& sd = SDCardManager::getInstance();
  if (!ctx.sdOk) return;
  String tmp = String(inkbrain::paths::kDismissedPath) + ".tmp";
  FsFile wf = sd.open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
  if (!wf) return;
  for (const auto& d : ctx.rem.dismissedIds) wf.println(d);
  wf.sync();
  bool werr = wf.getWriteError() != 0;
  wf.close();
  if (!werr) atomic_replace_from_tmp(inkbrain::paths::kDismissedPath, tmp);
  else sd.remove(tmp.c_str());
}

void load_reminders_from_sd(AppContext& ctx) {
  ctx.rem.reminders.clear();
  auto& sd = SDCardManager::getInstance();
  if (!ctx.sdOk || !sd.exists(inkbrain::paths::kRemindersPath)) return;
  FsFile f = sd.open(inkbrain::paths::kRemindersPath, O_RDONLY);
  if (!f) return;
  JsonDocument doc;
  if (deserializeJson(doc, f) == DeserializationError::Ok) {
    for (JsonObject obj : doc.as<JsonArray>()) {
      ReminderItem r;
      r.id = obj["id"] | "";
      r.title = obj["title"] | "";
      r.eventTs = obj["event_ts"] | static_cast<int64_t>(0);
      r.leadMin = obj["lead_min"] | 60;
      if (!r.id.isEmpty() && !r.title.isEmpty() && r.eventTs > 0) {
        ctx.rem.reminders.push_back(r);
      }
    }
  }
  f.close();
}

void rebuild_active_notifications(AppContext& ctx) {
  std::vector<inkbrain::ReminderRecord> recs;
  recs.reserve(ctx.rem.reminders.size());
  for (const auto& r : ctx.rem.reminders) {
    recs.push_back({std::string(r.id.c_str(), r.id.length()),
                    std::string(r.title.c_str(), r.title.length()),
                    r.eventTs, r.leadMin});
  }
  std::vector<std::string> dismissed;
  dismissed.reserve(ctx.rem.dismissedIds.size());
  for (const auto& d : ctx.rem.dismissedIds) {
    dismissed.emplace_back(d.c_str(), d.length());
  }

  auto eval = inkbrain::evaluate_reminders(
      recs, dismissed, rtc_now_epoch(ctx), ctx.prefs.unreadRepliesCount);
  ctx.rem.activeNotifs.clear();
  ctx.rem.activeNotifs.reserve(eval.active.size());
  for (const auto& a : eval.active) {
    ctx.rem.activeNotifs.push_back({a.isReplies, String(a.id.c_str()), String(a.text.c_str())});
  }
  ctx.rem.nextReminderTriggerTs = eval.nextTriggerTs;
  ctx.rem.notifIdx = inkbrain::clamp_notif_index(ctx.rem.notifIdx, ctx.rem.activeNotifs.size());
}

void enter_deep_sleep_with_reminders(AppContext& ctx) {
  uint64_t wakeSec =
      inkbrain::compute_reminder_wakeup_sec(rtc_now_epoch(ctx), ctx.rem.nextReminderTriggerTs);
  if (wakeSec > 0) {
    esp_sleep_enable_timer_wakeup(wakeSec * 1000000ULL);
  }
  SDCardManager::getInstance().shutdown();
  ctx.hw.frontlight.prepareForDeepSleep();
  g_display.deepSleep();
  freeink::PowerManager::powerDownRailsForSleep();
  freeink::m5pm1::updateReg(freeink::m5pm1::REG_BTN_CFG_1,
                            freeink::m5pm1::BTN_SINGLE_RESET_DISABLE, 0);
  freeink::PowerManager::deepSleepUntilPowerButton();
}

void load_home_agenda_preview(AppContext& ctx) {
  ctx.rem.agendaPreview.clear();
  if (!ctx.sdOk) return;
  if (!SDCardManager::getInstance().exists(inkbrain::paths::kAgendaTodayPath)) return;

  auto rawLines = load_md_lines(inkbrain::paths::kAgendaTodayPath);
  std::vector<std::string> stdLines;
  stdLines.reserve(rawLines.size());
  for (const auto& l : rawLines) stdLines.emplace_back(l.c_str(), l.length());

  auto parsed = inkbrain::parse_agenda_preview(stdLines, 5);
  ctx.rem.agendaPreview.reserve(parsed.size());
  for (const auto& item : parsed) {
    ctx.rem.agendaPreview.push_back(
        {String(item.timeStr.c_str()), String(item.text.c_str()), item.isTask, item.checked});
  }
}
