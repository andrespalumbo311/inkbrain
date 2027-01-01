#include "screens.h"

#include <ArduinoJson.h>
#include <SDCardManager.h>
#include <WiFi.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "audio_recorder.h"
#include "ble_sync.h"
#include "inkbrain_core.h"
#include "md_viewer.h"
#include "ota_updater.h"
#include "radio_power_guard.h"
#include "reminders_notif.h"
#include "settings_store.h"
#include "sync_engine.h"
#include "text_keyboard.h"
#include "ui_icons.h"
#include "ui_screens.h"
#include "vault_storage.h"
#include "wifi_manager.h"

namespace {

void apply_frontlight_pct(AppContext& ctx, uint8_t pct, bool updateSliderWindow) {
  if (pct > 100) pct = 100;
  ctx.prefs.frontlightPct = pct;
  ctx.hw.frontlight.setBrightness(ctx.prefs.frontlightPct);
  save_frontlight_pref(ctx.prefs.frontlightPct);
  if (updateSliderWindow && ctx.state == AppState::CONTROL_CENTER) {
    ui_draw_cc_frontlight_slider(CcLayout::compute().sliderArea, ctx.prefs.frontlightPct, true);
  }
}

void draw_home_upper_deck(AppContext& ctx, bool partialWindow) {
  char clockBuf[12];
  format_clock_hhmm(ctx, clockBuf, sizeof(clockBuf));
  HomeUpperView v;
  v.clockStr = clockBuf;
  v.batteryPct = ctx.hw.battery.readPercentage();
  v.pendingWavs = ctx.pendingWavCount;
  v.unreadReplies = ctx.prefs.unreadRepliesCount;
  v.sdOk = ctx.sdOk;
  v.blePaired = ctx.prefs.blePaired;
  v.wifiEnabled = ctx.prefs.wifiEnabled;
  v.isRecording = (ctx.state == AppState::RECORDING);
  v.isAskRec = v.isRecording && ctx.rec.isAskSubstate();
  uint32_t elapsedSec = v.isRecording ? ((millis() - ctx.rec.recStartMs) / 1000) : 0;
  v.recMinutes = elapsedSec / 60;
  v.recSeconds = elapsedSec % 60;
  v.droppedChunks = ctx.rec.droppedAudioChunks.load();
  v.highlightCount = ctx.rec.highlightCount;
  ui_draw_home_upper_deck(v, partialWindow);
}

void draw_home_agenda_area(AppContext& ctx, bool partialWindow) {
  const bool rec = (ctx.state == AppState::RECORDING);
  ui_draw_home_agenda_area(rec, ctx.rem.activeNotifs, ctx.rem.notifIdx,
                           ctx.rem.agendaPreview, partialWindow, rec && ctx.rec.isAskSubstate());
}

void draw_home_footer(AppContext& ctx) {
  if (ctx.state != AppState::RECORDING) ui_draw_home_footer();
}

void draw_left_btn_hints(AppContext& ctx, bool partialWindow) {
  draw_home_upper_deck(ctx, partialWindow);
  if (partialWindow && ctx.state == AppState::RECORDING) draw_home_agenda_area(ctx, true);
}

void draw_control_center(AppContext& ctx) {
  char clockBuf[12];
  format_clock_hhmm(ctx, clockBuf, sizeof(clockBuf));
  ControlCenterView v;
  v.clockStr = clockBuf;
  v.wifiEnabled = ctx.prefs.wifiEnabled;
  v.blePaired = ctx.prefs.blePaired;
  v.autoRotate = ctx.prefs.autoRotate;
  v.frontlightPct = ctx.prefs.frontlightPct;
  for (const auto& app : ctx.installedApps) v.appLabels.push_back(app.label);
  ui_draw_control_center_screen(v);
}

void draw_ask_reply(AppContext& ctx) {
  ui_draw_ask_reply_screen(ctx.askReply.text);
}

void enter_ask_toast(AppContext& ctx, const String& replyText) {
  ctx.setState(AppState::HOME_ASK_TOAST);
  draw_home(ctx);
  ui_draw_ask_toast_overlay(replyText);
  ctx.askToast.startMs = millis();
}

void enter_ask_reply(AppContext& ctx, const String& replyText) {
  ctx.askReply.text = replyText;
  ctx.askReply.openedMs = millis();
  ctx.setState(AppState::ASK_REPLY);
  draw_ask_reply(ctx);
  ctx.lastActivityMs = millis();
}

void boot_app_partition(AppContext& ctx, esp_partition_subtype_t subtype, const char* label) {
  reboot_to_app_partition(subtype, []() {
    SDCardManager::getInstance().shutdown();
    g_display.deepSleep();
  });
  char msg[64];
  snprintf(msg, sizeof(msg), "Partition %s not found!", label);
  discover_installed_apps(ctx);
  show_banner_and_return_home(ctx, msg, 1800);
}

void vault_navigate_up_or_home(AppContext& ctx) {
  if (ctx.vault.vaultDir != VAULT_ROOT) {
    int slash = ctx.vault.vaultDir.lastIndexOf('/');
    String parent = (slash > 0) ? ctx.vault.vaultDir.substring(0, slash) : String(VAULT_ROOT);
    enter_vault_browser(ctx, parent);
  } else {
    enter_home(ctx);
  }
}

void draw_current_md_page(AppContext& ctx, bool fullQuality) {
  draw_markdown_page(ctx.vault.openMdPath, ctx.vault.mdLines,
                     ctx.vault.paginator.currentStartLine(),
                     ctx.vault.paginator.nextPageStart,
                     ctx.vault.renderedCheckboxes, fullQuality);
}

void md_page_prev(AppContext& ctx) {
  if (ctx.vault.paginator.stepPrev()) {
    draw_current_md_page(ctx, ctx.vault.paginator.shouldFullRefresh());
  }
}

void md_page_next(AppContext& ctx) {
  if (ctx.vault.paginator.stepNext(ctx.vault.mdLines.size())) {
    draw_current_md_page(ctx, ctx.vault.paginator.shouldFullRefresh());
  }
}

void enter_wifi_pass(AppContext& ctx, const String& ssid) {
  ctx.kb = KeyboardSession{};
  ctx.kb.target = KeyboardTarget::WIFI_PASS;
  ctx.kb.targetSsid = ssid;
  ctx.kb.title = "Wi-Fi: " + ssid;
  ctx.kb.mode = KbMode::LETTERS;
  ctx.kb.shift = ShiftState::OFF;
  ctx.setState(AppState::TEXT_INPUT);
  draw_text_keyboard(ctx.kb.title, ctx.kb.text, ctx.kb.mode, ctx.kb.shift,
                     ctx.kb.isMultiLine(), ctx.kb.saveLabel());
}

void enter_note_edit(AppContext& ctx, const String& fullPath) {
  int slash = fullPath.lastIndexOf('/');
  String fname = (slash >= 0) ? fullPath.substring(slash + 1) : fullPath;
  ctx.kb = KeyboardSession{};
  ctx.kb.target = KeyboardTarget::MD_EDIT;
  ctx.kb.title = "Edit: " + fname;
  ctx.kb.mode = KbMode::LETTERS;
  ctx.kb.shift = ShiftState::ONESHOT;
  ctx.setState(AppState::TEXT_INPUT);
  draw_text_keyboard(ctx.kb.title, ctx.kb.text, ctx.kb.mode, ctx.kb.shift,
                     ctx.kb.isMultiLine(), ctx.kb.saveLabel());
}

void enter_voice_assign(AppContext& ctx, const String& candId) {
  ctx.kb = KeyboardSession{};
  ctx.kb.target = KeyboardTarget::VOICE_ASSIGN;
  ctx.kb.candId = candId;
  ctx.kb.title = "Speaker: " + candId;
  ctx.kb.mode = KbMode::LETTERS;
  ctx.kb.shift = ShiftState::ONESHOT;
  ctx.setState(AppState::TEXT_INPUT);
  draw_text_keyboard(ctx.kb.title, ctx.kb.text, ctx.kb.mode, ctx.kb.shift,
                     ctx.kb.isMultiLine(), ctx.kb.saveLabel());
}

void open_agenda_or_vault(AppContext& ctx) {
  if (ctx.sdOk && SDCardManager::getInstance().exists(inkbrain::paths::kAgendaTodayPath)) {
    enter_md_view(ctx, inkbrain::paths::kAgendaTodayPath);
  } else {
    enter_vault_browser(ctx, VAULT_ROOT);
  }
}

void restore_screen_for_state(AppContext& ctx, AppState target) {
  switch (target) {
    case AppState::MD_VIEW:
      ctx.setState(AppState::MD_VIEW);
      ctx.lastActivityMs = millis();
      draw_current_md_page(ctx, false);
      break;
    case AppState::CONTROL_CENTER:
      enter_control_center(ctx);
      break;
    case AppState::VAULT_BROWSER:
      ctx.setState(AppState::VAULT_BROWSER);
      ctx.lastActivityMs = millis();
      draw_vault_browser(ctx.vault.vaultDir, ctx.vault.vaultEntries,
                         ctx.vault.vaultScroll, false);
      break;
    case AppState::OTA_MENU:
      ctx.setState(AppState::OTA_MENU);
      ctx.lastActivityMs = millis();
      draw_ota_screen(ctx.otaInfo);
      break;
    case AppState::WIFI_SCAN:
      ctx.setState(AppState::WIFI_SCAN);
      ctx.lastActivityMs = millis();
      draw_wifi_scan_list(ctx.scannedSsids);
      break;
    default:
      enter_home(ctx);
      break;
  }
}

// ============================================================================
// Dedicated Per-Screen Tick & Input Handlers
// ============================================================================

uint32_t tick_ble_hid(AppContext& ctx) {
  const BlePadLayout L = BlePadLayout::compute();
  auto& bh = ctx.bleHid;

  inkbrain::BleHidSnapshot snap;
  bh.hid.poll(snap);

  if (snap.connected != bh.connected) {
    bh.connected = snap.connected;
    bh.mouseButtons = 0;
    bh.hwButtons = 0;
    bh.touchpad.reset();
    ui_draw_ble_pad_bar(bh.connected, true);
  }
  if (snap.connected && !snap.peerAddr.empty() &&
      ctx.prefs.bleHidAddr != snap.peerAddr.c_str()) {
    ctx.prefs.bleHidAddr = snap.peerAddr.c_str();
    save_ble_hid_addr_pref(ctx.prefs.bleHidAddr);
  }
  if (bh.connected && millis() - bh.lastBattNotifyMs >= 60000) {
    bh.lastBattNotifyMs = millis();
    bh.hid.setBatteryLevel(static_cast<uint8_t>(std::clamp<int>(ctx.hw.battery.readPercentage(), 0, 100)));
  }

  // Tactile side buttons: BtnA = Left Mouse, BtnB = Right Mouse (or Unpair HID when disconnected)
  uint8_t newHwBtns = bh.hwButtons;
  if (g_input.wasPressed(InputManager::BTN_UP)) newHwBtns |= inkbrain::kHidMouseLeft;
  if (g_input.wasReleased(InputManager::BTN_UP)) newHwBtns &= static_cast<uint8_t>(~inkbrain::kHidMouseLeft);

  if (bh.connected) {
    if (g_input.wasPressed(InputManager::BTN_DOWN)) newHwBtns |= inkbrain::kHidMouseRight;
    if (g_input.wasReleased(InputManager::BTN_DOWN)) newHwBtns &= static_cast<uint8_t>(~inkbrain::kHidMouseRight);
  } else {
    newHwBtns &= static_cast<uint8_t>(~inkbrain::kHidMouseRight);
    if (g_input.wasReleased(InputManager::BTN_DOWN) && !ctx.prefs.bleHidAddr.isEmpty()) {
      bh.hid.clearHidBond(ctx.prefs.bleHidAddr.c_str());
      ctx.prefs.bleHidAddr = "";
      save_ble_hid_addr_pref("");
      ui_draw_ble_pad_bar(false, true);
    }
  }
  const bool hwBtnChanged = (newHwBtns != bh.hwButtons);
  bh.hwButtons = newHwBtns;

  // Press edge: route to Top Bar (Exit / Vol -/+), Keyboard, or Touchpad
  float nx = 0.0f, ny = 0.0f;
  if (g_input.wasTouchPressedAt(nx, ny)) {
    ctx.lastActivityMs = millis();
    int tx = 0, ty = 0;
    g_canvas.tapToPortrait(nx, ny, tx, ty);

    if (ty < L.BAR_H) {
      bh.touchInPad = false;
      if (L.exitBtn.contains(tx, ty)) {
        exit_ble_hid(ctx);
        return 20;
      }
      if (bh.connected) {
        if (L.volDownBtn.contains(tx, ty)) {
          bh.hid.sendConsumerTap(inkbrain::kHidConsumerVolDown);
        } else if (L.volUpBtn.contains(tx, ty)) {
          bh.hid.sendConsumerTap(inkbrain::kHidConsumerVolUp);
        }
      }
      return 10;
    }

    if (ty >= L.DIV_Y) {
      bh.touchInPad = false;
      const BlePadKeyHit hit = ble_pad_hit_test_keyboard(tx, ty, bh.kbMode, bh.shift);
      switch (hit.kind) {
        case BlePadKeyKind::CHAR:
          if (bh.connected) bh.hid.sendKeyTap(inkbrain::hid_map_char_it(hit.ch));
          if (inkbrain::kb_on_char_committed(bh.kbMode, bh.shift)) {
            ui_draw_ble_pad_keyboard(bh.kbMode, bh.shift, true);
          }
          break;
        case BlePadKeyKind::BACKSPACE:
          if (bh.connected) bh.hid.sendKeyTap({inkbrain::kHidModNone, inkbrain::kHidKeyBackspace});
          break;
        case BlePadKeyKind::ENTER:
          if (bh.connected) bh.hid.sendKeyTap({inkbrain::kHidModNone, inkbrain::kHidKeyEnter});
          break;
        case BlePadKeyKind::SPACE:
          if (bh.connected) bh.hid.sendKeyTap({inkbrain::kHidModNone, inkbrain::kHidKeySpace});
          break;
        case BlePadKeyKind::SHIFT_TOGGLED:
        case BlePadKeyKind::MODE_TOGGLED:
          ui_draw_ble_pad_keyboard(bh.kbMode, bh.shift, true);
          break;
        case BlePadKeyKind::NONE:
          break;
      }
      return 10;
    }

    // Touch down inside Touchpad zone
    bh.touchInPad = true;
  }

  // Continuous Touchpad polling (~100 Hz)
  inkbrain::TouchpadOutput padOut{};
  if (bh.touchInPad) {
    uint8_t contactCount = 0;
    int px0 = 0, py0 = 0, px1 = 0, py1 = 0;

    const auto snapTouch = g_input.getTouchSnapshot();
    if (snapTouch.count >= 2 && snapTouch.points[0].point.valid && snapTouch.points[1].point.valid) {
      const auto& tc = BoardConfig::ACTIVE.touch;
      const float rw = (tc.rawMaxX > tc.rawMinX) ? static_cast<float>(tc.rawMaxX - tc.rawMinX) : 1.0f;
      const float rh = (tc.rawMaxY > tc.rawMinY) ? static_cast<float>(tc.rawMaxY - tc.rawMinY) : 1.0f;
      g_canvas.tapToPortrait(std::clamp(snapTouch.points[0].point.x / rw, 0.0f, 1.0f),
                             std::clamp(snapTouch.points[0].point.y / rh, 0.0f, 1.0f), px0, py0);
      g_canvas.tapToPortrait(std::clamp(snapTouch.points[1].point.x / rw, 0.0f, 1.0f),
                             std::clamp(snapTouch.points[1].point.y / rh, 0.0f, 1.0f), px1, py1);
      contactCount = 2;
    } else if (g_input.isTouchHeldAt(nx, ny)) {
      g_canvas.tapToPortrait(nx, ny, px0, py0);
      contactCount = 1;
    }

    if (contactCount > 0) {
      ctx.lastActivityMs = millis();
    } else {
      bh.touchInPad = false;
    }
    padOut = bh.touchpad.update(contactCount, px0, py0, px1, py1, L.SCROLL_STRIP_X, millis());
  }

  if (bh.connected) {
    const uint8_t effBtns = static_cast<uint8_t>(bh.hwButtons | (padOut.leftDown ? inkbrain::kHidMouseLeft : 0));
    const bool btnsChanged = (effBtns != bh.mouseButtons) || hwBtnChanged;
    if (padOut.dx != 0 || padOut.dy != 0 || padOut.wheel != 0 || btnsChanged) {
      bh.mouseButtons = effBtns;
      bh.hid.sendMouseReport(effBtns, padOut.dx, padOut.dy, padOut.wheel);
    }
    if (padOut.leftClick) {
      bh.hid.sendMouseReport(static_cast<uint8_t>(effBtns | inkbrain::kHidMouseLeft), 0, 0, 0);
      delay(8);
      bh.hid.sendMouseReport(effBtns, 0, 0, 0);
    }
    if (padOut.rightClick) {
      bh.hid.sendMouseReport(static_cast<uint8_t>(effBtns | inkbrain::kHidMouseRight), 0, 0, 0);
      delay(8);
      bh.hid.sendMouseReport(effBtns, 0, 0, 0);
    }
  }

  return 10;
}

uint32_t tick_usb_msc(AppContext& ctx) {
  const UsbMscLayout L = UsbMscLayout::compute();
  float unx = 0.0f, uny = 0.0f;
  bool exitTap = false;
  if (g_input.wasTouchPressedAt(unx, uny)) {
    int utx = 0, uty = 0;
    g_canvas.tapToPortrait(unx, uny, utx, uty);
    if (L.exitHitZone.contains(utx, uty)) exitTap = true;
  }
  if (g_input.wasReleased(InputManager::BTN_UP) || exitTap ||
      ctx.hw.usbMsc.state() == freeink::UsbMassStorageState::Ejected) {
    exit_usb_msc(ctx);
  }
  return 20;
}

uint32_t tick_status_banner(AppContext& ctx) {
  float bnx = 0.0f, bny = 0.0f;
  if (millis() - ctx.banner.startMs >= ctx.banner.durationMs ||
      g_input.wasTouchPressedAt(bnx, bny) || g_input.wasAnyReleased()) {
    restore_screen_for_state(ctx, ctx.banner.returnState);
  }
  return 20;
}

uint32_t tick_home_ask_toast(AppContext& ctx) {
  float tnx = 0.0f, tny = 0.0f;
  if (millis() - ctx.askToast.startMs >= ctx.askToast.durationMs ||
      g_input.wasTouchPressedAt(tnx, tny) || g_input.wasAnyReleased()) {
    ctx.setState(AppState::HOME);
    ctx.lastActivityMs = millis();
    draw_home_upper_deck(ctx, true);
  }
  return 20;
}

uint32_t tick_ask_reply(AppContext& ctx) {
  const AskReplyLayout L = AskReplyLayout::compute();
  float rnx = 0.0f, rny = 0.0f;
  if (g_input.wasTouchPressedAt(rnx, rny)) {
    ctx.lastActivityMs = millis();
    int rtx = 0, rty = 0;
    g_canvas.tapToPortrait(rnx, rny, rtx, rty);
    if (L.fontMinus.contains(rtx, rty) || L.fontPlus.contains(rtx, rty)) {
      uint8_t nextOff = L.fontMinus.contains(rtx, rty)
          ? ((g_uiFontOffset >= 2) ? (g_uiFontOffset - 2) : 0)
          : ((g_uiFontOffset <= 2) ? (g_uiFontOffset + 2) : 4);
      if (nextOff != g_uiFontOffset) {
        g_uiFontOffset = nextOff;
        ctx.prefs.uiFontOffset = nextOff;
        save_font_offset_pref(nextOff);
        draw_ask_reply(ctx);
      }
      ctx.askReply.openedMs = millis();
    } else {
      enter_home(ctx);
    }
  } else if (g_input.wasReleased(InputManager::BTN_UP) ||
             g_input.wasReleased(InputManager::BTN_DOWN) ||
             millis() - ctx.askReply.openedMs >= 60000) {
    enter_home(ctx);
  }
  return 20;
}

uint32_t tick_recording(AppContext& ctx) {
  if (ctx.rec.subState == RecSubState::BTN_A_PENDING) {
    flush_ring_to_sd(ctx);
    if (g_input.isPressed(InputManager::BTN_UP) && (millis() - ctx.rec.btnAPressMs >= 450)) {
      ctx.rec.subState = RecSubState::ASK_PTT_ACTIVE;
      draw_left_btn_hints(ctx, true);
      draw_home_upper_deck(ctx, true);
    } else if (!g_input.isPressed(InputManager::BTN_UP) || g_input.wasReleased(InputManager::BTN_UP)) {
      ctx.rec.subState = RecSubState::REC_ACTIVE;
      draw_left_btn_hints(ctx, true);
      draw_home_upper_deck(ctx, true);
    }
    return 20;
  }

  flush_ring_to_sd(ctx);
  if (ctx.rec.lifecycle == RecLifecycleState::WRITE_ERROR || ctx.rec.sdWriteError.load()) {
    stop_recording(ctx);
    ctx.pendingWavCount = count_pending_wavs();
    show_banner_and_return_home(ctx, "MicroSD write error!", 2000);
    return 20;
  }
  if (millis() - ctx.rec.lastWavFlushMs >= WAV_FLUSH_INTERVAL_MS) {
    ctx.rec.lastWavFlushMs = millis();
    uint64_t endPos = ctx.rec.wavFile.curPosition();
    write_wav_header(ctx.rec.wavFile, ctx.rec.recordedBytes);
    ctx.rec.wavFile.seekSet(endPos);
    ctx.rec.wavFile.sync();
    if (millis() - ctx.rec.lastRecDrawMs >= REC_EINK_INTERVAL_MS) {
      ctx.rec.lastRecDrawMs = millis();
      ctx.rec.recDrawCycles++;
      draw_home_upper_deck(ctx, true);
    }
  }

  if (!ctx.rec.isAskSubstate() && g_input.wasReleased(InputManager::BTN_DOWN)) {
    uint32_t secs = (millis() - ctx.rec.recStartMs) / 1000;
    char ts[12];
    snprintf(ts, sizeof(ts), "%02lu:%02lu",
             static_cast<unsigned long>(secs / 60),
             static_cast<unsigned long>(secs % 60));
    if (ctx.rec.highlights.length() > 0) ctx.rec.highlights += ",";
    ctx.rec.highlights += ts;
    ctx.rec.highlightCount++;
    draw_home_upper_deck(ctx, true);
  }

  bool stopPressed = (ctx.rec.subState == RecSubState::ASK_PTT_ACTIVE)
      ? (!g_input.isPressed(InputManager::BTN_UP) || g_input.wasReleased(InputManager::BTN_UP))
      : g_input.wasReleased(InputManager::BTN_UP);
  if (stopPressed) {
    bool wasAsk = ctx.rec.isAskSubstate();
    stop_recording(ctx);
    if (wasAsk) {
      // Promote REC_ -> ASK_ immediately before any network I/O so Ask never degrades to REC on crash.
      promote_recording_to_ask(ctx);
      String askReply;
      SyncBannerResult banner;
      AskOutcome outcome = ask_uploaded_question(ctx, ctx.rec.currentWavPath, askReply, &banner);
      ctx.pendingWavCount = count_pending_wavs();
      if (outcome == AskOutcome::SHOW_TOAST) {
        enter_ask_toast(ctx, askReply);
      } else if (outcome == AskOutcome::SHOW_REPLY) {
        enter_ask_reply(ctx, askReply);
      } else if (banner.hasMessage()) {
        show_banner_and_return_home(ctx, banner.message.c_str(), banner.durationMs);
      } else {
        enter_home(ctx);
      }
      return 20;
    }
    if (ctx.rec.highlights.length() > 0) {
      auto& sd = SDCardManager::getInstance();
      String mp = ctx.rec.currentWavPath + ".marks";
      FsFile mf = sd.open(mp.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
      if (mf) {
        mf.print(ctx.rec.highlights);
        mf.close();
      }
    }
    ctx.pendingWavCount = count_pending_wavs();
    uint32_t drops = ctx.rec.droppedAudioChunks.load();
    if (drops > 0) {
      char msg[48];
      snprintf(msg, sizeof(msg), "Warning: %lu audio buffers dropped",
               static_cast<unsigned long>(drops));
      show_banner_and_return_home(ctx, msg, 1800);
    } else {
      ctx.setState(AppState::HOME);
      ctx.lastActivityMs = millis();
      draw_left_btn_hints(ctx, true);
      draw_home_upper_deck(ctx, true);
    }
  }
  return 50;
}

void handle_home_touch(AppContext& ctx, int tx, int ty) {
  const HomeLayout L = HomeLayout::compute();
  if (L.statusBar.contains(tx, ty)) {
    enter_control_center(ctx);
  } else if (L.recSlot.contains(tx, ty)) {
    enter_recording(ctx, RecSubState::REC_ACTIVE);
  } else if (L.syncSlot.contains(tx, ty)) {
    SyncBannerResult b = run_full_sync(ctx);
    if (b.hasMessage()) show_banner_and_return_home(ctx, b.message.c_str(), b.durationMs);
    else enter_home(ctx);
  } else if (L.askCard.contains(tx, ty)) {
    enter_recording(ctx, RecSubState::ASK_TAP_ACTIVE);
  } else if (L.agendaZone.contains(tx, ty)) {
    if (!ctx.rem.activeNotifs.empty() && L.notifZone.contains(tx, ty)) {
      ctx.rem.notifGesture.begin(tx, ty);
    } else {
      open_agenda_or_vault(ctx);
    }
  } else if (L.notesFooter.contains(tx, ty)) {
    enter_vault_browser(ctx, VAULT_ROOT);
  }
}

void handle_control_center_touch(AppContext& ctx, int tx, int ty) {
  const CcLayout L = CcLayout::compute();
  if (ty <= ui::Tok::BAR_H + 4 || ty >= L.drawerBottomY) {
    enter_home(ctx);
  } else if (L.wifiTile.contains(tx, ty)) {
    ctx.prefs.wifiEnabled = !ctx.prefs.wifiEnabled;
    save_wifi_enabled_pref(ctx.prefs.wifiEnabled);
    if (!ctx.prefs.wifiEnabled) {
      inkbrain::WifiRadioGuard wifiOff(true);
      wifiOff.teardownNow();
    }
    draw_control_center(ctx);
  } else if (L.bleTile.contains(tx, ty)) {
    if (ctx.prefs.blePaired) {
      ble_clear_all_bonds();
      ctx.prefs.blePaired = false;
      save_ble_paired_pref(false);
      draw_control_center(ctx);
    }
  } else if (L.rotateTile.contains(tx, ty)) {
    ctx.prefs.autoRotate = !ctx.prefs.autoRotate;
    save_auto_rotate_pref(ctx.prefs.autoRotate);
    sync_imu_power(ctx);
    draw_control_center(ctx);
  } else if (L.textSizeTile.contains(tx, ty)) {
    g_uiFontOffset = (g_uiFontOffset + 2) % 6;
    ctx.prefs.uiFontOffset = g_uiFontOffset;
    save_font_offset_pref(g_uiFontOffset);
    draw_control_center(ctx);
  } else if (L.themeTile.contains(tx, ty)) {
    g_uiTheme = (g_uiTheme == 0) ? 1 : 0;
    ctx.prefs.uiTheme = g_uiTheme;
    save_theme_pref(g_uiTheme);
    draw_control_center(ctx);
  } else if (L.sliderArea.contains(tx, ty)) {
    if (ty < L.sliderArea.y + 26 && tx >= L.sliderArea.right() - 125 &&
        tx <= L.sliderArea.right() - 60) {
      apply_frontlight_pct(ctx, ctx.prefs.frontlightPct >= 10 ? ctx.prefs.frontlightPct - 10 : 0, true);
    } else if (ty < L.sliderArea.y + 26 && tx > L.sliderArea.right() - 60) {
      apply_frontlight_pct(ctx, ctx.prefs.frontlightPct <= 90 ? ctx.prefs.frontlightPct + 10 : 100, true);
    } else if (ty >= L.sliderArea.y + 22) {
      int pct = ((tx - L.sliderArea.x) * 100) / L.sliderArea.w;
      uint8_t clamped = static_cast<uint8_t>(std::clamp(pct, 0, 100));
      ctx.sliderGesture.begin(clamped);
      apply_frontlight_pct(ctx, clamped, true);
    }
  } else if (L.wifiScanTile.contains(tx, ty)) {
    enter_wifi_scan(ctx);
  } else if (L.usbSdTile.contains(tx, ty)) {
    enter_usb_msc(ctx);
  } else if (L.blePadTile.contains(tx, ty)) {
    enter_ble_hid(ctx);
  } else if (L.otaTile.contains(tx, ty)) {
    enter_ota_menu(ctx);
  } else if (L.appRow.contains(tx, ty)) {
    const int nApps = static_cast<int>(ctx.installedApps.size());
    if (nApps > 0) {
      auto slots = ui::hsplit(L.appRow, nApps, 12);
      for (int i = 0; i < nApps; ++i) {
        if (slots[i].contains(tx, ty)) {
          boot_app_partition(ctx, ctx.installedApps[i].subtype,
                             ctx.installedApps[i].label.c_str());
          break;
        }
      }
    }
  }
}

void handle_vault_touch(AppContext& ctx, int tx, int ty) {
  const VaultLayout L = VaultLayout::compute();
  if (L.statusBar.contains(tx, ty)) {
    enter_control_center(ctx);
  } else if (L.deckUpSlot.contains(tx, ty)) {
    if (ctx.vault.vaultScroll > 0) {
      ctx.vault.vaultScroll = max(0, ctx.vault.vaultScroll - L.rowsPerPage);
      draw_vault_browser(ctx.vault.vaultDir, ctx.vault.vaultEntries, ctx.vault.vaultScroll, false);
    } else {
      vault_navigate_up_or_home(ctx);
    }
  } else if (L.deckDownSlot.contains(tx, ty)) {
    if (ctx.vault.vaultScroll + L.rowsPerPage < static_cast<int>(ctx.vault.vaultEntries.size())) {
      ctx.vault.vaultScroll += L.rowsPerPage;
      draw_vault_browser(ctx.vault.vaultDir, ctx.vault.vaultEntries, ctx.vault.vaultScroll, false);
    }
  } else if (L.footerPrev.contains(tx, ty)) {
    if (ctx.vault.vaultScroll > 0) {
      ctx.vault.vaultScroll = max(0, ctx.vault.vaultScroll - L.rowsPerPage);
      draw_vault_browser(ctx.vault.vaultDir, ctx.vault.vaultEntries, ctx.vault.vaultScroll, false);
    }
  } else if (L.footerCenter.contains(tx, ty)) {
    vault_navigate_up_or_home(ctx);
  } else if (L.footerNext.contains(tx, ty)) {
    if (ctx.vault.vaultScroll + L.rowsPerPage < static_cast<int>(ctx.vault.vaultEntries.size())) {
      ctx.vault.vaultScroll += L.rowsPerPage;
      draw_vault_browser(ctx.vault.vaultDir, ctx.vault.vaultEntries, ctx.vault.vaultScroll, false);
    }
  } else {
    int relIdx = L.rowIndexAt(ty);
    if (relIdx >= 0) {
      int idx = ctx.vault.vaultScroll + relIdx;
      if (idx < static_cast<int>(ctx.vault.vaultEntries.size())) {
        const VaultEntry& ent = ctx.vault.vaultEntries[idx];
        if (ent.isDir) enter_vault_browser(ctx, ent.fullPath);
        else enter_md_view(ctx, ent.fullPath);
      }
    }
  }
}

void handle_md_view_touch(AppContext& ctx, int tx, int ty) {
  const MdViewLayout L = MdViewLayout::compute();
  if (L.editBtn.contains(tx, ty)) {
    enter_note_edit(ctx, ctx.vault.openMdPath);
  } else if (L.fontMinus.contains(tx, ty) || L.fontPlus.contains(tx, ty)) {
    uint8_t nextOff = L.fontMinus.contains(tx, ty)
        ? ((g_uiFontOffset >= 2) ? (g_uiFontOffset - 2) : 0)
        : ((g_uiFontOffset <= 2) ? (g_uiFontOffset + 2) : 4);
    if (nextOff != g_uiFontOffset) {
      g_uiFontOffset = nextOff;
      ctx.prefs.uiFontOffset = nextOff;
      save_font_offset_pref(nextOff);
      ctx.vault.paginator.reflowAtCurrentLine();
      draw_current_md_page(ctx, false);
    }
  } else if (L.footerPrev.contains(tx, ty)) {
    md_page_prev(ctx);
  } else if (L.footerBack.contains(tx, ty)) {
    ctx.setState(AppState::VAULT_BROWSER);
    draw_vault_browser(ctx.vault.vaultDir, ctx.vault.vaultEntries, ctx.vault.vaultScroll, false);
  } else if (L.footerNext.contains(tx, ty)) {
    md_page_next(ctx);
  } else {
    for (auto& cb : ctx.vault.renderedCheckboxes) {
      if (ty >= cb.yTop && ty <= cb.yBottom) {
        if (!cb.candId.isEmpty() && tx > 56) {
          enter_voice_assign(ctx, cb.candId);
        } else if (toggle_checkbox_line(ctx.vault.openMdPath, cb.lineIndex)) {
          ctx.vault.mdLines = load_md_lines(ctx.vault.openMdPath);
          redraw_checkbox_only(cb);
        }
        break;
      }
    }
  }
}

void handle_ota_touch(AppContext& ctx, int tx, int ty) {
  const OtaLayout L = OtaLayout::compute();
  if (L.topBar.contains(tx, ty) || L.footerHome.contains(tx, ty)) {
    enter_home(ctx);
  } else if (L.cpCard.contains(tx, ty)) {
    ctx.setState(AppState::SYNCING);
    ScopedSyncPhase phase(ctx, SyncPhase::OTA_FLASH);
    String resMsg;
    if (perform_slot_ota(ctx.config, "crosspoint", ESP_PARTITION_SUBTYPE_APP_OTA_0,
                         ctx.otaInfo.cpLatest, "cp_ver", show_sync_status, resMsg)) {
      load_ota_installed_versions(ctx.otaInfo);
      discover_installed_apps(ctx);
    }
    if (!resMsg.isEmpty()) show_banner_and_return(ctx, resMsg.c_str(), 1600, AppState::OTA_MENU);
    else restore_screen_for_state(ctx, AppState::OTA_MENU);
  } else if (L.mmCard.contains(tx, ty)) {
    ctx.setState(AppState::SYNCING);
    ScopedSyncPhase phase(ctx, SyncPhase::OTA_FLASH);
    String resMsg;
    if (perform_slot_ota(ctx.config, "monomesh", ESP_PARTITION_SUBTYPE_APP_OTA_1,
                         ctx.otaInfo.mmLatest, "mm_ver", show_sync_status, resMsg)) {
      load_ota_installed_versions(ctx.otaInfo);
      discover_installed_apps(ctx);
    }
    if (!resMsg.isEmpty()) show_banner_and_return(ctx, resMsg.c_str(), 1600, AppState::OTA_MENU);
    else restore_screen_for_state(ctx, AppState::OTA_MENU);
  }
}

void handle_wifi_scan_touch(AppContext& ctx, int tx, int ty) {
  const WifiScanLayout L = WifiScanLayout::compute();
  if (L.topBar.contains(tx, ty)) {
    enter_home(ctx);
  } else if (L.footerRescan.contains(tx, ty)) {
    enter_wifi_scan(ctx);
  } else {
    int idx = L.rowIndexAt(ty);
    if (idx >= 0 && idx < static_cast<int>(ctx.scannedSsids.size())) {
      enter_wifi_pass(ctx, ctx.scannedSsids[idx]);
    }
  }
}

void handle_text_input_touch(AppContext& ctx, int tx, int ty) {
  KbAction act = handle_text_keyboard_tap(tx, ty, ctx.kb.text, ctx.kb.mode, ctx.kb.shift);
  if (act == KbAction::REDRAW_TEXT) {
    draw_text_keyboard_box_only(ctx.kb.text, ctx.kb.isMultiLine());
  } else if (act == KbAction::REDRAW_FULL) {
    draw_text_keyboard(ctx.kb.title, ctx.kb.text, ctx.kb.mode, ctx.kb.shift,
                       ctx.kb.isMultiLine(), ctx.kb.saveLabel());
  } else if (act == KbAction::SAVE) {
    switch (ctx.kb.target) {
      case KeyboardTarget::WIFI_PASS:
        save_wifi_cred(ctx.config, ctx.kb.targetSsid, ctx.kb.text);
        enter_home(ctx);
        break;
      case KeyboardTarget::MD_EDIT:
      case KeyboardTarget::VOICE_ASSIGN: {
        String trimmed = ctx.kb.text;
        trimmed.trim();
        if (!trimmed.isEmpty() && ctx.sdOk) {
          auto& sd = SDCardManager::getInstance();
          const bool isEdit = (ctx.kb.target == KeyboardTarget::MD_EDIT);
          char jpath[96];
          snprintf(jpath, sizeof(jpath), "%s/%s_%08lu.json", inkbrain::paths::kNotesDir,
                   isEdit ? "EDIT" : "VPASS",
                   static_cast<unsigned long>(millis()));
          JsonDocument doc;
          if (isEdit) {
            std::string relStd = inkbrain::strip_vault_prefix(
                std::string_view(ctx.vault.openMdPath.c_str(), ctx.vault.openMdPath.length()),
                inkbrain::paths::kVaultRoot);
            doc["path"] = relStd.c_str();
            doc["instruction"] = trimmed;
          } else {
            doc["cand_id"] = ctx.kb.candId;
            doc["person_name"] = trimmed;
          }
          FsFile jf = sd.open(jpath, O_WRONLY | O_CREAT | O_TRUNC);
          if (jf) {
            serializeJson(doc, jf);
            jf.close();
          }
          ctx.pendingWavCount = count_pending_wavs();
          show_banner_and_return(
              ctx,
              isEdit ? "Edit queued for SYNC" : "Speaker queued for SYNC",
              1400, AppState::MD_VIEW);
        } else {
          restore_screen_for_state(ctx, AppState::MD_VIEW);
        }
        break;
      }
    }
  } else if (act == KbAction::CANCEL) {
    restore_screen_for_state(ctx, ctx.kb.cancelState());
  }
}

void handle_buttons(AppContext& ctx, bool btnA, bool btnB) {
  if (!btnA && !btnB) return;
  ctx.lastActivityMs = millis();

  switch (ctx.state) {
    case AppState::HOME:
      if (btnB) {
        SyncBannerResult b = run_full_sync(ctx);
        if (b.hasMessage()) show_banner_and_return_home(ctx, b.message.c_str(), b.durationMs);
        else enter_home(ctx);
      }
      break;
    case AppState::CONTROL_CENTER:
      enter_home(ctx);
      break;
    case AppState::VAULT_BROWSER:
      if (btnB) {
        if (ctx.vault.vaultScroll + NOTES_ROWS_PER_PAGE <
            static_cast<int>(ctx.vault.vaultEntries.size())) {
          ctx.vault.vaultScroll += NOTES_ROWS_PER_PAGE;
          draw_vault_browser(ctx.vault.vaultDir, ctx.vault.vaultEntries,
                             ctx.vault.vaultScroll, false);
        }
      } else if (btnA) {
        if (ctx.vault.vaultScroll > 0) {
          ctx.vault.vaultScroll = max(0, ctx.vault.vaultScroll - NOTES_ROWS_PER_PAGE);
          draw_vault_browser(ctx.vault.vaultDir, ctx.vault.vaultEntries,
                             ctx.vault.vaultScroll, false);
        } else {
          vault_navigate_up_or_home(ctx);
        }
      }
      break;
    case AppState::MD_VIEW:
      if (btnB) {
        md_page_next(ctx);
      } else if (btnA) {
        if (!ctx.vault.paginator.isFirstPage()) {
          md_page_prev(ctx);
        } else {
          ctx.setState(AppState::VAULT_BROWSER);
          draw_vault_browser(ctx.vault.vaultDir, ctx.vault.vaultEntries,
                             ctx.vault.vaultScroll, false);
        }
      }
      break;
    default:
      break;
  }
}

void handle_touch_hold_and_gestures(AppContext& ctx) {
  float nx = 0.0f, ny = 0.0f;
  if ((ctx.state == AppState::HOME || ctx.state == AppState::CONTROL_CENTER) &&
      g_input.isTouchHeldAt(nx, ny)) {
    int htx = 0, hty = 0;
    g_canvas.tapToPortrait(nx, ny, htx, hty);
    if (ctx.state == AppState::HOME && ctx.rem.notifGesture.isTracking()) {
      ctx.rem.notifGesture.move(htx);
      ctx.lastActivityMs = millis();
    }
    if (ctx.state == AppState::CONTROL_CENTER && ctx.sliderGesture.isDragging()) {
      const ui::Rect sl = CcLayout::compute().sliderArea;
      int pct = ((htx - sl.x) * 100) / sl.w;
      uint8_t newPct = static_cast<uint8_t>(std::clamp(pct, 0, 100));
      if (ctx.sliderGesture.update(newPct)) {
        ctx.lastActivityMs = millis();
        apply_frontlight_pct(ctx, newPct, true);
      }
    }
  } else {
    if (ctx.sliderGesture.isDragging()) {
      ctx.sliderGesture.reset();
    }
    if (ctx.rem.notifGesture.isTracking()) {
      const HomeLayout L = HomeLayout::compute();
      int startX = ctx.rem.notifGesture.startX;
      int startY = ctx.rem.notifGesture.startY;
      int dx = ctx.rem.notifGesture.lastX - startX;
      ctx.rem.notifGesture.reset();
      ctx.lastActivityMs = millis();
      if (ctx.state == AppState::HOME) {
        if (abs(dx) >= 45 && ctx.rem.activeNotifs.size() > 1) {
          int n = static_cast<int>(ctx.rem.activeNotifs.size());
          ctx.rem.notifIdx = (dx < 0) ? ((ctx.rem.notifIdx + 1) % n)
                                      : ((ctx.rem.notifIdx - 1 + n) % n);
          draw_home_agenda_area(ctx, true);
        } else if (!ctx.rem.activeNotifs.empty() && L.notifDismissBtn.contains(startX, startY)) {
          NotifItem cur = ctx.rem.activeNotifs[ctx.rem.notifIdx];
          if (cur.isReplies) {
            ctx.prefs.unreadRepliesCount = 0;
            save_unread_replies_pref(0);
          } else {
            save_dismissed_id(ctx, cur.id);
          }
          rebuild_active_notifications(ctx);
          draw_home_agenda_area(ctx, true);
        } else if (!ctx.rem.activeNotifs.empty() &&
                   ctx.rem.activeNotifs[ctx.rem.notifIdx].isReplies) {
          ctx.prefs.unreadRepliesCount = 0;
          save_unread_replies_pref(0);
          rebuild_active_notifications(ctx);
          enter_vault_browser(ctx, inkbrain::paths::kRepliesDir);
        } else {
          open_agenda_or_vault(ctx);
        }
      }
    }
  }
}

}  // namespace

// ============================================================================
// Public Screen Transitions & Tick Dispatcher
// ============================================================================
void draw_home(AppContext& ctx) {
  ui_clear_canvas(true);
  draw_home_upper_deck(ctx, false);
  draw_home_agenda_area(ctx, false);
  draw_home_footer(ctx);
  ui_present_frame(true);
}

void enter_home(AppContext& ctx) {
  load_home_agenda_preview(ctx);
  ctx.setState(AppState::HOME);
  draw_home(ctx);
  ctx.lastActivityMs = millis();
}

void enter_control_center(AppContext& ctx) {
  ctx.setState(AppState::CONTROL_CENTER);
  draw_control_center(ctx);
  ctx.lastActivityMs = millis();
}

void enter_recording(AppContext& ctx, RecSubState subState) {
  const bool isAsk =
      (subState == RecSubState::ASK_TAP_ACTIVE || subState == RecSubState::ASK_PTT_ACTIVE);
  if (start_recording(ctx, isAsk)) {
    ctx.rec.subState = subState;
    ctx.setState(AppState::RECORDING);
    draw_left_btn_hints(ctx, true);
    draw_home_upper_deck(ctx, true);
  } else {
    ctx.rec.subState = RecSubState::NONE;
    show_banner_and_return_home(ctx, "Error: MicroSD or Mic not ready!", 1500);
  }
}

void enter_vault_browser(AppContext& ctx, const String& dir) {
  ctx.vault.vaultDir = dir;
  ctx.vault.vaultScroll = 0;
  ctx.vault.vaultEntries = list_vault_dir(ctx.vault.vaultDir);
  ctx.setState(AppState::VAULT_BROWSER);
  draw_vault_browser(ctx.vault.vaultDir, ctx.vault.vaultEntries, ctx.vault.vaultScroll, true);
}

void enter_md_view(AppContext& ctx, const String& path) {
  ctx.vault.openMdPath = path;
  ctx.vault.mdLines = load_md_lines(ctx.vault.openMdPath);
  ctx.vault.paginator.reset();
  ctx.setState(AppState::MD_VIEW);
  draw_current_md_page(ctx, true);
}

void enter_wifi_scan(AppContext& ctx) {
  ctx.setState(AppState::SYNCING);
  ScopedSyncPhase phase(ctx, SyncPhase::WIFI_SCAN);
  show_sync_status("Scanning Wi-Fi...");
  {
    inkbrain::WifiRadioGuard wifiGuard(true);
    WiFi.mode(WIFI_STA);
    int n = WiFi.scanNetworks();
    ctx.scannedSsids.clear();
    for (int i = 0; i < n; ++i) {
      String ssid = WiFi.SSID(i);
      if (ssid.isEmpty()) continue;
      bool dup = false;
      for (const auto& existing : ctx.scannedSsids) {
        if (existing == ssid) {
          dup = true;
          break;
        }
      }
      if (!dup) ctx.scannedSsids.push_back(ssid);
    }
    WiFi.scanDelete();
  }
  ctx.setState(AppState::WIFI_SCAN);
  draw_wifi_scan_list(ctx.scannedSsids);
  ctx.lastActivityMs = millis();
}

void enter_ota_menu(AppContext& ctx) {
  if (!ctx.prefs.wifiEnabled) {
    show_banner_and_return_home(ctx, "Wi-Fi is OFF! Enable in Control Center.", 1400);
    return;
  }
  if (!ctx.config.loaded) {
    show_banner_and_return_home(ctx, "Config missing (/config/inkbrain.json)", 1600);
    return;
  }
  ctx.setState(AppState::SYNCING);
  ScopedSyncPhase phase(ctx, SyncPhase::OTA_CHECK);
  String errMsg;
  if (fetch_ota_check(ctx.config, ctx.otaInfo, show_sync_status, errMsg)) {
    ctx.setState(AppState::OTA_MENU);
    draw_ota_screen(ctx.otaInfo);
  } else if (!errMsg.isEmpty()) {
    show_banner_and_return_home(ctx, errMsg.c_str(), 1600);
  } else {
    enter_home(ctx);
  }
}

void enter_usb_msc(AppContext& ctx) {
  if (!ctx.sdOk) {
    show_banner_and_return_home(ctx, "Error: MicroSD missing", 1500);
    return;
  }
  auto* blockDev = SDCardManager::getInstance().detachFilesystemForRawAccess();
  if (!blockDev || !ctx.hw.usbMsc.begin(blockDev)) {
    SDCardManager::getInstance().begin();
    show_banner_and_return_home(ctx, "USB MSC start failed!", 1500);
    return;
  }
  const UsbMscLayout L = UsbMscLayout::compute();
  ctx.setState(AppState::USB_MSC);
  g_canvas.clear(true);
  g_canvas.drawText(20, 40, "USB SD Mode", 3, true);
  g_canvas.drawFastHLine(20, 88, PortraitCanvas::WIDTH - 40, true);
  g_canvas.drawTextWrapped(20, 140, PortraitCanvas::WIDTH - 20,
                           "MicroSD exposed via USB-C.\n\nEject from PC before exiting.", 2, true);
  g_canvas.fillRoundRect(L.exitBtn.x, L.exitBtn.y, L.exitBtn.w, L.exitBtn.h, 12, true);
  g_canvas.drawText(155, L.exitBtn.y + 28, "EXIT USB", 3, false);
  g_display.displayBuffer(EInkDisplay::FULL_REFRESH);
  g_display.controllerIdle();
}


void enter_ble_hid(AppContext& ctx) {
  auto& bh = ctx.bleHid;
  bh.touchpad.reset();
  bh.kbMode = inkbrain::KbMode::LETTERS;
  bh.shift = inkbrain::ShiftState::OFF;
  bh.connected = false;
  bh.touchInPad = false;
  bh.mouseButtons = 0;
  bh.hwButtons = 0;
  bh.lastBattNotifyMs = millis();

  const uint8_t batt = static_cast<uint8_t>(std::clamp<int>(ctx.hw.battery.readPercentage(), 0, 100));
  if (!bh.hid.begin(batt)) {
    show_banner_and_return_home(ctx, "BLE Pad start failed!", 1500);
    return;
  }

  ctx.setState(AppState::BLE_HID);
  BlePadView v;
  v.connected = false;
  v.kbMode = bh.kbMode;
  v.shift = bh.shift;
  ui_draw_ble_pad_screen(v);
}

void stop_ble_hid(AppContext& ctx) {
  auto& bh = ctx.bleHid;
  if (bh.connected && bh.mouseButtons != 0) {
    bh.hid.sendMouseReport(0, 0, 0, 0);
  }
  bh.hid.end();
  bh.touchpad.reset();
  bh.connected = false;
  bh.touchInPad = false;
  bh.mouseButtons = 0;
  bh.hwButtons = 0;
}

void exit_ble_hid(AppContext& ctx) {
  stop_ble_hid(ctx);
  enter_home(ctx);
}

void exit_usb_msc(AppContext& ctx) {
  ctx.hw.usbMsc.end();
  ctx.sdOk = SDCardManager::getInstance().begin();
  invalidate_custom_ca_cache();
  load_app_config(ctx.config);
  ctx.pendingWavCount = count_pending_wavs();
  init_ttf_renderer();
  enter_home(ctx);
}

void show_banner_and_return(AppContext& ctx, const char* msg, uint32_t durationMs,
                            AppState returnState) {
  show_sync_status(msg);
  ctx.banner.startMs = millis();
  ctx.banner.durationMs = durationMs;
  ctx.banner.returnState = returnState;
  ctx.setState(AppState::STATUS_BANNER);
}

void show_banner_and_return_home(AppContext& ctx, const char* msg, uint32_t durationMs) {
  show_banner_and_return(ctx, msg, durationMs, AppState::HOME);
}

void redraw_for_orientation_change(AppContext& ctx) {
  if (ctx.state == AppState::HOME) {
    draw_home(ctx);
  } else if (ctx.state == AppState::VAULT_BROWSER) {
    draw_vault_browser(ctx.vault.vaultDir, ctx.vault.vaultEntries, ctx.vault.vaultScroll, false);
  } else if (ctx.state == AppState::MD_VIEW) {
    draw_current_md_page(ctx, false);
  }
}

uint32_t screen_tick(AppContext& ctx) {
  switch (ctx.state) {
    case AppState::USB_MSC:
      return tick_usb_msc(ctx);
    case AppState::BLE_HID:
      return tick_ble_hid(ctx);
    case AppState::STATUS_BANNER:
      return tick_status_banner(ctx);
    case AppState::HOME_ASK_TOAST:
      return tick_home_ask_toast(ctx);
    case AppState::ASK_REPLY:
      return tick_ask_reply(ctx);
    case AppState::RECORDING:
      return tick_recording(ctx);
    default:
      break;
  }

  // Instant capture on BtnA press in HOME: start recording at t=0 so zero audio is lost
  if (ctx.state == AppState::HOME && g_input.wasPressed(InputManager::BTN_UP)) {
    ctx.rec.btnAPressMs = millis();
    ctx.lastActivityMs = ctx.rec.btnAPressMs;
    if (start_recording(ctx, false)) {
      ctx.rec.subState = RecSubState::BTN_A_PENDING;
      ctx.setState(AppState::RECORDING);
    } else {
      ctx.rec.subState = RecSubState::NONE;
      show_banner_and_return_home(ctx, "Error: MicroSD or Mic not ready!", 1500);
    }
    return 20;
  }

  handle_buttons(ctx,
                 g_input.wasReleased(InputManager::BTN_UP),
                 g_input.wasReleased(InputManager::BTN_DOWN));

  float nx = 0.0f, ny = 0.0f;
  if (g_input.wasTouchPressedAt(nx, ny)) {
    ctx.lastActivityMs = millis();
    int tx = 0, ty = 0;
    g_canvas.tapToPortrait(nx, ny, tx, ty);
    switch (ctx.state) {
      case AppState::HOME:
        handle_home_touch(ctx, tx, ty);
        break;
      case AppState::CONTROL_CENTER:
        handle_control_center_touch(ctx, tx, ty);
        break;
      case AppState::VAULT_BROWSER:
        handle_vault_touch(ctx, tx, ty);
        break;
      case AppState::MD_VIEW:
        handle_md_view_touch(ctx, tx, ty);
        break;
      case AppState::OTA_MENU:
        handle_ota_touch(ctx, tx, ty);
        break;
      case AppState::WIFI_SCAN:
        handle_wifi_scan_touch(ctx, tx, ty);
        break;
      case AppState::TEXT_INPUT:
        handle_text_input_touch(ctx, tx, ty);
        break;
      default:
        break;
    }
  }

  handle_touch_hold_and_gestures(ctx);

  if (ctx.state == AppState::HOME && ctx.rem.nextReminderTriggerTs > 0) {
    int64_t nowTs = rtc_now_epoch(ctx);
    if (nowTs > 0 && nowTs >= ctx.rem.nextReminderTriggerTs) {
      rebuild_active_notifications(ctx);
      draw_home_agenda_area(ctx, true);
    }
  }

  return 20;
}
