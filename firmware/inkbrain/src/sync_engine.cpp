#include "sync_engine.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <SDCardManager.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <time.h>
#include <vector>

#include "audio_recorder.h"
#include "ble_sync.h"
#include "inkbrain_core.h"
#include "radio_power_guard.h"
#include "reminders_notif.h"
#include "sd_atomic.h"
#include "settings_store.h"
#include "wifi_manager.h"

void show_sync_status(const char* msg) {
  g_canvas.clear(true);
  g_canvas.drawTextWrapped(20, 320, PortraitCanvas::WIDTH - 20, msg, 2, true);
  g_display.displayBuffer(EInkDisplay::FAST_REFRESH);
}

namespace {

void fetch_reminders_from_server(AppContext& ctx, const String& base,
                                 WiFiClient& plainClient, WiFiClientSecure& tlsClient) {
  auto& sd = SDCardManager::getInstance();
  if (!ctx.sdOk) return;
  HTTPClient rh;
  rh.setTimeout(15000);
  if (http_begin_url(rh, plainClient, tlsClient, base + "/api/v1/reminders")) {
    if (ctx.config.apiKey.length() > 0) rh.addHeader("X-API-Key", ctx.config.apiKey);
    if (rh.GET() == 200) {
      String tmpPath = String(inkbrain::paths::kRemindersPath) + ".tmp";
      FsFile wf = sd.open(tmpPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
      if (wf) {
        rh.writeToStream(&wf);
        wf.sync();
        bool werr = wf.getWriteError() != 0;
        wf.close();
        if (!werr) atomic_replace_from_tmp(inkbrain::paths::kRemindersPath, tmpPath);
        else sd.remove(tmpPath.c_str());
      }
    }
    rh.end();
  }
  load_reminders_from_sd(ctx);
  rebuild_active_notifications(ctx);
}

void sync_ntp_to_rtc(AppContext& ctx) {
  configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.nist.gov");
  struct tm timeinfo{};
  if (getLocalTime(&timeinfo, 4000) && ctx.hw.rtc.present()) {
    Rtc::DateTime dt{};
    dt.year = static_cast<uint16_t>(timeinfo.tm_year + 1900);
    dt.month = static_cast<uint8_t>(timeinfo.tm_mon + 1);
    dt.day = static_cast<uint8_t>(timeinfo.tm_mday);
    dt.hour = static_cast<uint8_t>(timeinfo.tm_hour);
    dt.minute = static_cast<uint8_t>(timeinfo.tm_min);
    dt.second = static_cast<uint8_t>(timeinfo.tm_sec);
    dt.weekday = static_cast<uint8_t>(timeinfo.tm_wday);
    ctx.hw.rtc.set(dt);
  }
}

void upload_pending_wavs(AppContext& ctx, const String& base,
                         WiFiClient& plainClient, WiFiClientSecure& tlsClient,
                         const String& excludePath, bool (*checkCancelled)(), bool& cancelled,
                         int& uploadedCount, int& failedUploads, String& lastSummary) {
  auto& sd = SDCardManager::getInstance();
  FsFile dir = sd.open(inkbrain::paths::kNotesDir, O_RDONLY);
  std::vector<String> wavs;
  std::vector<String> askWavs;
  if (dir && dir.isDir()) {
    FsFile e;
    char nameBuf[128];
    while (e.openNext(&dir, O_RDONLY)) {
      e.getName(nameBuf, sizeof(nameBuf));
      String n = nameBuf;
      String full = n.startsWith("/") ? n : String(inkbrain::paths::kNotesDir) + "/" + n;
      if (!e.isDir() && (n.endsWith(".wav") || n.endsWith(".WAV")) && full != excludePath) {
        if (n.startsWith("ASK_")) askWavs.push_back(full);
        else wavs.push_back(full);
      }
      e.close();
    }
    dir.close();
  }
  if (wavs.empty() && askWavs.empty()) return;

  for (size_t i = 0; i < wavs.size(); ++i) {
    if (checkCancelled && checkCancelled()) {
      cancelled = true;
      break;
    }
    char statusMsg[64];
    snprintf(statusMsg, sizeof(statusMsg), "Uploading note %u/%u...\n(BtnA=Cancel)",
             static_cast<unsigned>(i + 1), static_cast<unsigned>(wavs.size()));
    show_sync_status(statusMsg);

    FsFile f = sd.open(wavs[i].c_str(), O_RDONLY);
    if (!f) {
      failedUploads++;
      continue;
    }
    String marksPath = wavs[i] + ".marks";
    String marksVal;
    if (sd.exists(marksPath.c_str())) {
      FsFile mf = sd.open(marksPath.c_str(), O_RDONLY);
      if (mf) {
        uint64_t msz = mf.fileSize();
        if (msz > 0 && msz <= 4096) marksVal.reserve(static_cast<unsigned int>(msz));
        while (mf.available()) {
          int c = mf.read();
          if (c >= 0) marksVal += static_cast<char>(c);
        }
        mf.close();
      }
      marksVal.trim();
    }

    HTTPClient http;
    http.setTimeout(60000);
    bool ok = false;
    if (http_begin_url(http, plainClient, tlsClient, base + "/api/v1/recordings")) {
      http.addHeader("Content-Type", "audio/wav");
      if (ctx.config.apiKey.length() > 0) http.addHeader("X-API-Key", ctx.config.apiKey);
      if (marksVal.length() > 0) http.addHeader("X-Highlights", marksVal);
      int code = http.sendRequest("POST", &f, f.fileSize());
      String respBody = (code >= 200 && code < 300) ? http.getString() : "";
      http.end();
      if (code >= 200 && code < 300) {
        f.close();
        sd.remove(wavs[i].c_str());
        if (sd.exists(marksPath.c_str())) sd.remove(marksPath.c_str());
        uploadedCount++;
        ok = true;
        JsonDocument respDoc;
        if (deserializeJson(respDoc, respBody) == DeserializationError::Ok) {
          const char* sum = respDoc["summary"];
          if (sum && strlen(sum) > 0) lastSummary = String(sum);
        }
      }
    }
    if (!ok) {
      failedUploads++;
      f.close();
    }
  }

  if (!cancelled && !askWavs.empty()) {
    show_sync_status("Uploading queued questions...");
    for (const auto& ap : askWavs) {
      if (checkCancelled && checkCancelled()) {
        cancelled = true;
        break;
      }
      FsFile f = sd.open(ap.c_str(), O_RDONLY);
      if (!f) {
        failedUploads++;
        continue;
      }
      HTTPClient http;
      http.setTimeout(60000);
      bool ok = false;
      if (http_begin_url(http, plainClient, tlsClient, base + "/api/v1/ask")) {
        http.addHeader("Content-Type", "audio/wav");
        if (ctx.config.apiKey.length() > 0) http.addHeader("X-API-Key", ctx.config.apiKey);
        int code = http.sendRequest("POST", &f, f.fileSize());
        http.end();
        if (code >= 200 && code < 300) {
          f.close();
          sd.remove(ap.c_str());
          uploadedCount++;
          ctx.prefs.unreadRepliesCount++;
          save_unread_replies_pref(ctx.prefs.unreadRepliesCount);
          ok = true;
        }
      }
      if (!ok) {
        failedUploads++;
        f.close();
      }
    }
  }
}

BleSyncHooks make_ble_hooks(AppContext& ctx) {
  BleSyncHooks h;
  h.notesDir = inkbrain::paths::kNotesDir;
  h.vaultRoot = inkbrain::paths::kVaultRoot;
  h.dirtyListPath = inkbrain::paths::kDirtyListPath;
  h.rtc = &ctx.hw.rtc;
  h.apiKey = ctx.config.apiKey;
  h.atomicReplace = atomic_replace_from_tmp;
  h.readSdLine = read_sd_line;
  h.powerBtn = &ctx.powerBtn;
  h.onDeepSleep = enter_deep_sleep_current_device;
  h.powerOff = power_off_current_device;
  h.onStatus = show_sync_status;
  return h;
}

bool try_wifi_with_health(AppContext& ctx, bool& cancelled, const char* statusMsg) {
  cancelled = false;
  if (!ctx.prefs.wifiEnabled || ctx.config.networks.empty() || ctx.config.serverUrl.isEmpty()) {
    return false;
  }
  show_sync_status(statusMsg);
  WifiConnectResult wres = connect_known_wifi(ctx.config);
  if (wres == WifiConnectResult::CANCELLED) {
    cancelled = true;
    return false;
  }
  if (wres != WifiConnectResult::CONNECTED) return false;
  inkbrain::WifiRadioGuard guard(true);
  if (check_backend_health(ctx.config)) {
    guard.release();
    return true;
  }
  return false;
}

bool pull_vault_file(AppContext& ctx, const String& base, const String& rel,
                     WiFiClient& plainClient, WiFiClientSecure& tlsClient) {
  auto& sd = SDCardManager::getInstance();
  String localPath = String(inkbrain::paths::kVaultRoot) + "/" + rel;
  int pos = 1;
  while ((pos = localPath.indexOf('/', pos)) >= 0) {
    String sub = localPath.substring(0, pos);
    if (!sd.exists(sub.c_str())) sd.mkdir(sub.c_str());
    pos++;
  }

  HTTPClient fh;
  fh.setTimeout(30000);
  bool ok = false;
  if (http_begin_url(fh, plainClient, tlsClient,
                     base + "/api/v1/vault/file?path=" + url_encode(rel))) {
    if (ctx.config.apiKey.length() > 0) fh.addHeader("X-API-Key", ctx.config.apiKey);
    if (fh.GET() == 200) {
      String tmpPath = localPath + ".tmp";
      FsFile out = sd.open(tmpPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
      if (out) {
        int written = fh.writeToStream(&out);
        out.sync();
        bool writeErr = out.getWriteError() != 0;
        out.close();
        if (written >= 0 && !writeErr) {
          if (atomic_replace_from_tmp(localPath, tmpPath)) ok = true;
          else sd.remove(tmpPath.c_str());
        } else {
          sd.remove(tmpPath.c_str());
        }
      }
    }
    fh.end();
  }
  return ok;
}

}  // namespace

SyncBannerResult run_full_sync(AppContext& ctx) {
  ctx.setState(AppState::SYNCING);
  ScopedSyncPhase phase(ctx, SyncPhase::WIFI_CONNECT);
  auto& sd = SDCardManager::getInstance();
  if (!ctx.sdOk) {
    return {"Error: MicroSD missing", 1800};
  }

  auto checkCancelled = []() -> bool {
    g_input.update();
    return g_input.wasReleased(InputManager::BTN_UP);
  };

  bool wifiCancelled = false;
  if (!try_wifi_with_health(ctx, wifiCancelled, "Connecting Wi-Fi... (BtnA=Cancel)")) {
    if (wifiCancelled) {
      return {"Sync cancelled", 1500};
    }
    phase.set(SyncPhase::BLE_FALLBACK);
    show_sync_status("Wi-Fi offline: waiting phone BLE...\n(BtnA=Cancel)");
    BleSyncResult bleRes;
    run_ble_sync(BleSyncMode::FULL, "", bleRes, make_ble_hooks(ctx));
    if (bleRes.bondedAfter != ctx.prefs.blePaired) {
      ctx.prefs.blePaired = bleRes.bondedAfter;
      save_ble_paired_pref(ctx.prefs.blePaired);
    }
    if (bleRes.askUnreadInc > 0) {
      ctx.prefs.unreadRepliesCount += bleRes.askUnreadInc;
      save_unread_replies_pref(ctx.prefs.unreadRepliesCount);
    }
    load_reminders_from_sd(ctx);
    rebuild_active_notifications(ctx);
    ctx.pendingWavCount = count_pending_wavs();

    char doneMsg[96];
    switch (bleRes.outcome) {
      case BleSyncOutcome::CANCELLED:
        snprintf(doneMsg, sizeof(doneMsg), "BLE sync cancelled");
        break;
      case BleSyncOutcome::TIMED_OUT:
        snprintf(doneMsg, sizeof(doneMsg), "BLE timeout: no phone found");
        break;
      case BleSyncOutcome::COMPLETED:
        if (bleRes.failed > 0 || !bleRes.vaultOk) {
          snprintf(doneMsg, sizeof(doneMsg), "BLE partial! OK:%d Err:%d Vault:%s",
                   bleRes.uploaded, bleRes.failed, bleRes.vaultOk ? "OK" : "ERR");
        } else {
          snprintf(doneMsg, sizeof(doneMsg), "BLE Sync OK! Sent:%d", bleRes.uploaded);
        }
        break;
      default:
        snprintf(doneMsg, sizeof(doneMsg), "BLE error: %s",
                 bleRes.errorMsg.isEmpty() ? "failed" : bleRes.errorMsg.c_str());
        break;
    }
    if (bleRes.summary.length() > 0) {
      return {String(doneMsg) + "\n\n" + bleRes.summary, 3000};
    }
    return {String(doneMsg), 1800};
  }

  inkbrain::WifiRadioGuard wifiGuard(true);

  phase.set(SyncPhase::NTP_SYNC);
  sync_ntp_to_rtc(ctx);

  WiFiClient plainClient;
  WiFiClientSecure tlsClient;
  std::string baseStd = inkbrain::strip_trailing_slashes(
      std::string_view(ctx.config.serverUrl.c_str(), ctx.config.serverUrl.length()));
  String base(baseStd.c_str());

  bool cancelled = false;
  int uploadedCount = 0;
  String lastSummary;
  int failedUploads = 0;

  phase.set(SyncPhase::UPLOAD_NOTES);
  upload_pending_wavs(ctx, base, plainClient, tlsClient, "", checkCancelled, cancelled,
                      uploadedCount, failedUploads, lastSummary);

  phase.set(SyncPhase::UPLOAD_DIRTY_MD);
  std::vector<String> remainingDirty;
  if (sd.exists(inkbrain::paths::kDirtyListPath)) {
    if (!cancelled) show_sync_status("Uploading Vault edits...");
    FsFile df = sd.open(inkbrain::paths::kDirtyListPath, O_RDONLY);
    String rel;
    while (read_sd_line(df, rel)) {
      rel.trim();
      if (rel.isEmpty()) continue;
      if (cancelled || checkCancelled()) {
        cancelled = true;
        remainingDirty.push_back(rel);
        continue;
      }

      String fullPath = String(inkbrain::paths::kVaultRoot) + "/" + rel;
      FsFile mf = sd.open(fullPath.c_str(), O_RDONLY);
      if (!mf) {
        if (sd.exists(fullPath.c_str())) remainingDirty.push_back(rel);
        continue;
      }

      bool ok = false;
      HTTPClient http;
      http.setTimeout(30000);
      if (http_begin_url(http, plainClient, tlsClient,
                         base + "/api/v1/vault/file?path=" + url_encode(rel))) {
        if (ctx.config.apiKey.length() > 0) http.addHeader("X-API-Key", ctx.config.apiKey);
        int code = http.sendRequest("PUT", &mf, mf.fileSize());
        ok = (code >= 200 && code < 300);
        http.end();
      }
      mf.close();
      if (!ok) remainingDirty.push_back(rel);
    }
    if (df) df.close();

    if (remainingDirty.empty()) {
      sd.remove(inkbrain::paths::kDirtyListPath);
    } else {
      String dirtyTmp = String(inkbrain::paths::kDirtyListPath) + ".tmp";
      FsFile wf = sd.open(dirtyTmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
      if (wf) {
        for (const auto& r : remainingDirty) wf.println(r);
        wf.sync();
        bool writeErr = wf.getWriteError() != 0;
        wf.close();
        if (!writeErr) atomic_replace_from_tmp(inkbrain::paths::kDirtyListPath, dirtyTmp);
        else sd.remove(dirtyTmp.c_str());
      }
    }
  }

  phase.set(SyncPhase::UPLOAD_JSON_QUEUE);
  if (!cancelled && sd.exists(inkbrain::paths::kNotesDir)) {
    std::vector<String> jsonQueue;
    FsFile jdir = sd.open(inkbrain::paths::kNotesDir, O_RDONLY);
    if (jdir && jdir.isDir()) {
      FsFile je;
      char jbuf[128];
      while (je.openNext(&jdir, O_RDONLY)) {
        je.getName(jbuf, sizeof(jbuf));
        String jn = jbuf;
        if (!je.isDir() && (jn.startsWith("EDIT_") || jn.startsWith("VPASS_")) &&
            jn.endsWith(".json")) {
          jsonQueue.push_back(String(inkbrain::paths::kNotesDir) + "/" + jn);
        }
        je.close();
      }
      jdir.close();
    }
    for (const auto& jp : jsonQueue) {
      if (cancelled || checkCancelled()) {
        cancelled = true;
        break;
      }
      FsFile jf = sd.open(jp.c_str(), O_RDONLY);
      if (!jf) continue;
      String bodyStr;
      uint64_t jsz = jf.fileSize();
      if (jsz > 0 && jsz <= 16384) bodyStr.reserve(static_cast<unsigned int>(jsz));
      while (jf.available()) {
        int c = jf.read();
        if (c >= 0) bodyStr += static_cast<char>(c);
      }
      jf.close();
      bool isEdit = jp.indexOf("/EDIT_") >= 0;
      String ep = isEdit ? "/api/v1/vault/edit" : "/api/v1/voiceprints/assign";
      HTTPClient jh;
      jh.setTimeout(30000);
      if (http_begin_url(jh, plainClient, tlsClient, base + ep)) {
        jh.addHeader("Content-Type", "application/json");
        if (ctx.config.apiKey.length() > 0) jh.addHeader("X-API-Key", ctx.config.apiKey);
        int code = jh.POST(bodyStr);
        jh.end();
        if (code >= 200 && code < 300) sd.remove(jp.c_str());
      }
    }
  }

  phase.set(SyncPhase::PULL_VAULT);
  bool vaultTreeOk = false;
  std::vector<String> remotePaths;
  if (!cancelled) {
    show_sync_status("Updating Vault... (BtnA=Cancel)");
    HTTPClient http;
    http.setTimeout(30000);
    if (http_begin_url(http, plainClient, tlsClient, base + "/api/v1/vault/tree")) {
      if (ctx.config.apiKey.length() > 0) http.addHeader("X-API-Key", ctx.config.apiKey);
      if (http.GET() == 200) {
        JsonDocument doc;
        if (deserializeJson(doc, http.getStream()) == DeserializationError::Ok) {
          vaultTreeOk = true;
          for (JsonObject item : doc.as<JsonArray>()) {
            String rel = item["path"] | "";
            if (inkbrain::is_safe_vault_rel_path(std::string_view(rel.c_str(), rel.length()))) {
              remotePaths.push_back(rel);
            }
          }
        }
      }
      http.end();
    }
  }

  for (const auto& rel : remotePaths) {
    if (cancelled || checkCancelled()) {
      cancelled = true;
      break;
    }
    bool isDirty = false;
    for (const auto& d : remainingDirty) {
      if (d == rel) {
        isDirty = true;
        break;
      }
    }
    if (isDirty) continue;
    pull_vault_file(ctx, base, rel, plainClient, tlsClient);
  }

  phase.set(SyncPhase::FETCH_REMINDERS);
  if (!cancelled) {
    fetch_reminders_from_server(ctx, base, plainClient, tlsClient);
  }

  wifiGuard.teardownNow();
  ctx.pendingWavCount = count_pending_wavs();

  char doneMsg[64];
  if (cancelled) {
    snprintf(doneMsg, sizeof(doneMsg), "Sync cancelled! WAVs sent: %d", uploadedCount);
  } else if (failedUploads > 0 || !vaultTreeOk || !remainingDirty.empty()) {
    snprintf(doneMsg, sizeof(doneMsg), "Sync parziale! OK:%d Err:%d Vault:%s",
             uploadedCount, failedUploads, vaultTreeOk ? "OK" : "ERR");
  } else {
    snprintf(doneMsg, sizeof(doneMsg), "Sync OK! WAV inviati: %d", uploadedCount);
  }
  if (lastSummary.length() > 0) {
    return {String(doneMsg) + "\n\n" + lastSummary, 3000};
  }
  return {String(doneMsg), 1800};
}

AskOutcome ask_uploaded_question(AppContext& ctx, const String& wavPath,
                                 String& outReply, SyncBannerResult* outBanner) {
  ctx.setState(AppState::SYNCING);
  ScopedSyncPhase phase(ctx, SyncPhase::WIFI_CONNECT);
  outReply = "";
  auto setBanner = [&](const char* msg, uint32_t ms) {
    if (outBanner) {
      outBanner->message = msg;
      outBanner->durationMs = ms;
    }
  };
  auto& sd = SDCardManager::getInstance();
  auto queueAskOffline = [&](const char* msg) {
    String askPath = wavPath;
    askPath.replace("/REC_", "/ASK_");
    if (askPath != wavPath) sd.rename(wavPath.c_str(), askPath.c_str());
    setBanner(msg, 1500);
  };
  if (!ctx.sdOk) {
    setBanner("Error: MicroSD missing", 1500);
    return AskOutcome::ERROR;
  }

  bool wifiCancelled = false;
  if (!try_wifi_with_health(ctx, wifiCancelled, "Connecting Wi-Fi for ASK...")) {
    if (wifiCancelled) {
      sd.remove(wavPath.c_str());
      setBanner("ASK cancelled", 1200);
      return AskOutcome::CANCELLED;
    }
    phase.set(SyncPhase::BLE_FALLBACK);
    show_sync_status("Wi-Fi offline: waiting phone BLE...\n(BtnA=Cancel)");
    BleSyncResult bleRes;
    run_ble_sync(BleSyncMode::ASK, wavPath, bleRes, make_ble_hooks(ctx));
    if (bleRes.bondedAfter != ctx.prefs.blePaired) {
      ctx.prefs.blePaired = bleRes.bondedAfter;
      save_ble_paired_pref(ctx.prefs.blePaired);
    }
    if (bleRes.outcome == BleSyncOutcome::CANCELLED) {
      sd.remove(wavPath.c_str());
      setBanner("ASK cancelled", 1200);
      return AskOutcome::CANCELLED;
    }
    if (bleRes.outcome == BleSyncOutcome::COMPLETED) {
      load_reminders_from_sd(ctx);
      rebuild_active_notifications(ctx);
      ctx.pendingWavCount = count_pending_wavs();
      outReply = bleRes.askReply.isEmpty() ? "Done." : bleRes.askReply;
      return (outReply.length() <= 200) ? AskOutcome::SHOW_TOAST : AskOutcome::SHOW_REPLY;
    }
    queueAskOffline("Offline: question queued");
    return AskOutcome::OFFLINE_QUEUED;
  }

  inkbrain::WifiRadioGuard wifiGuard(true);

  WiFiClient plainClient;
  WiFiClientSecure tlsClient;
  tlsClient.setCACert(load_custom_ca_pem());
  std::string baseStd = inkbrain::strip_trailing_slashes(
      std::string_view(ctx.config.serverUrl.c_str(), ctx.config.serverUrl.length()));
  String base(baseStd.c_str());

  phase.set(SyncPhase::UPLOAD_NOTES);
  bool askCancelled = false;
  int dummyUp = 0, dummyFail = 0;
  String dummySum;
  upload_pending_wavs(ctx, base, plainClient, tlsClient, wavPath, nullptr, askCancelled,
                      dummyUp, dummyFail, dummySum);

  phase.set(SyncPhase::ASK_UPLOAD);
  show_sync_status("Sending question to Brain...");

  String replyText = "Server response error";
  FsFile f = sd.open(wavPath.c_str(), O_RDONLY);
  if (f) {
    HTTPClient http;
    http.setTimeout(60000);
    if (http_begin_url(http, plainClient, tlsClient, base + "/api/v1/ask")) {
      http.addHeader("Content-Type", "audio/wav");
      if (ctx.config.apiKey.length() > 0) http.addHeader("X-API-Key", ctx.config.apiKey);
      int code = http.sendRequest("POST", &f, f.fileSize());
      if (code >= 200 && code < 300) {
        JsonDocument doc;
        if (deserializeJson(doc, http.getString()) == DeserializationError::Ok) {
          replyText = doc["reply"] | "No reply.";
        }
      } else {
        replyText = "HTTP error " + String(code);
      }
      http.end();
    }
    f.close();
    sd.remove(wavPath.c_str());
  }

  phase.set(SyncPhase::PULL_VAULT);
  show_sync_status("Syncing Vault...");
  HTTPClient th;
  th.setTimeout(30000);
  if (http_begin_url(th, plainClient, tlsClient, base + "/api/v1/vault/tree")) {
    if (ctx.config.apiKey.length() > 0) th.addHeader("X-API-Key", ctx.config.apiKey);
    if (th.GET() == 200) {
      JsonDocument doc;
      if (deserializeJson(doc, th.getStream()) == DeserializationError::Ok) {
        for (JsonObject item : doc.as<JsonArray>()) {
          String rel = item["path"] | "";
          if (!inkbrain::is_safe_vault_rel_path(std::string_view(rel.c_str(), rel.length()))) {
            continue;
          }
          pull_vault_file(ctx, base, rel, plainClient, tlsClient);
        }
      }
    }
    th.end();
  }
  phase.set(SyncPhase::FETCH_REMINDERS);
  fetch_reminders_from_server(ctx, base, plainClient, tlsClient);

  wifiGuard.teardownNow();

  outReply = replyText;
  return (outReply.length() <= 200) ? AskOutcome::SHOW_TOAST : AskOutcome::SHOW_REPLY;
}
