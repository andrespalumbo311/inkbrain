#pragma once

#include <Arduino.h>
#include <BatteryMonitor.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <FrontlightManager.h>
#include <Imu.h>
#include <InputManager.h>
#include <LedManager.h>
#include <Microphone.h>
#include <Rtc.h>
#include <SDCardManager.h>
#include <UsbMassStorage.h>
#include <esp_partition.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <atomic>
#include <cstdint>
#include <vector>

#include "core/fsm_core.h"
#include "core/inkbrain_paths.h"
#include "epd_canvas.h"
#include "md_viewer.h"
#include "ota_updater.h"
#include "ble_hid.h"
#include "settings_store.h"
#include "text_keyboard.h"
#include "ttf_renderer.h"
#include "ui_screens.h"
#include "wifi_manager.h"

// Shared hardware/UI simulator ABI globals (defined in app_context.cpp)
extern EInkDisplay g_display;
extern PortraitCanvas g_canvas;
extern InputManager g_input;
extern TtfMarkdownRenderer g_ttf;
extern uint8_t g_uiFontOffset;
extern uint8_t g_uiTheme;

// Application runtime constants
inline constexpr uint32_t SAMPLE_RATE = 16000;
inline constexpr uint16_t BITS_PER_SAMPLE = 16;
inline constexpr uint16_t NUM_CHANNELS = 1;
inline constexpr size_t AUDIO_CHUNK_SAMPLES = 4096;       // 8 KB per chunk
inline constexpr size_t RING_SLOTS = 32;                  // 256 KB total in PSRAM (~8.2s)
inline constexpr uint32_t REC_EINK_INTERVAL_MS = 60000;   // Update E-Ink once per minute
inline constexpr uint32_t WAV_FLUSH_INTERVAL_MS = 30000;  // Periodic crash-safe flush
inline constexpr uint32_t INACTIVITY_TIMEOUT_MS = 180000; // Auto-sleep after 3 min idle

enum class AppState : uint8_t {
  HOME,
  HOME_ASK_TOAST,
  ASK_REPLY,
  CONTROL_CENTER,
  STATUS_BANNER,
  RECORDING,
  SYNCING,
  VAULT_BROWSER,
  MD_VIEW,
  WIFI_SCAN,
  TEXT_INPUT,
  USB_MSC,
  BLE_HID,
  OTA_MENU,
};

inline bool state_allows_inactivity_sleep(AppState s) {
  switch (s) {
    case AppState::RECORDING:
    case AppState::SYNCING:
    case AppState::USB_MSC:
    case AppState::BLE_HID:
    case AppState::STATUS_BANNER:
    case AppState::HOME_ASK_TOAST:
    case AppState::ASK_REPLY:
      return false;
    default:
      return true;
  }
}

inline bool state_allows_auto_rotate(AppState s) {
  return s == AppState::HOME || s == AppState::VAULT_BROWSER || s == AppState::MD_VIEW;
}

enum class CpuProfile : uint8_t {
  NORMAL_240,
  LOW_POWER_80,
};

enum class SyncPhase : uint8_t {
  IDLE,
  WIFI_SCAN,
  WIFI_CONNECT,
  BLE_FALLBACK,
  NTP_SYNC,
  UPLOAD_NOTES,
  UPLOAD_DIRTY_MD,
  UPLOAD_JSON_QUEUE,
  PULL_VAULT,
  FETCH_REMINDERS,
  ASK_UPLOAD,
  OTA_CHECK,
  OTA_FLASH,
};

enum class ImuPowerState : uint8_t {
  UNKNOWN,
  AWAKE,
  ASLEEP,
};

enum class KeyboardTarget : uint8_t {
  WIFI_PASS,
  MD_EDIT,
  VOICE_ASSIGN,
};

enum class RecLifecycleState : uint8_t {
  IDLE,
  ACTIVE,
  WRITE_ERROR,
  STOPPING,
};

enum class RecSubState : uint8_t {
  NONE,
  BTN_A_PENDING,
  REC_ACTIVE,
  ASK_TAP_ACTIVE,
  ASK_PTT_ACTIVE,
};

enum class AskOutcome : uint8_t {
  SHOW_TOAST,
  SHOW_REPLY,
  CANCELLED,
  OFFLINE_QUEUED,
  ERROR,
};

enum class NotifGestureState : uint8_t {
  IDLE,
  TRACKING,
};

struct NotifGesture {
  NotifGestureState state = NotifGestureState::IDLE;
  int startX = 0;
  int startY = 0;
  int lastX = 0;
  bool isTracking() const { return state == NotifGestureState::TRACKING; }
  void begin(int x, int y) {
    state = NotifGestureState::TRACKING;
    startX = x;
    startY = y;
    lastX = x;
  }
  void move(int x) {
    if (isTracking()) lastX = x;
  }
  void reset() { state = NotifGestureState::IDLE; }
};

struct BannerState {
  uint32_t startMs = 0;
  uint32_t durationMs = 1500;
  AppState returnState = AppState::HOME;
};

struct AskToastState {
  uint32_t startMs = 0;
  uint32_t durationMs = 10000;
};

struct AskReplyState {
  String text;
  uint32_t openedMs = 0;
};

struct KeyboardSession {
  KeyboardTarget target = KeyboardTarget::WIFI_PASS;
  String title;
  String text;
  String targetSsid;
  String candId;
  KbMode mode = KbMode::LETTERS;
  ShiftState shift = ShiftState::OFF;
  bool isMultiLine() const { return target == KeyboardTarget::MD_EDIT; }
  const char* saveLabel() const { return (target == KeyboardTarget::WIFI_PASS) ? "SAVE" : "QUEUE"; }
  AppState cancelState() const {
    return (target == KeyboardTarget::WIFI_PASS) ? AppState::WIFI_SCAN : AppState::MD_VIEW;
  }
};

struct AudioChunk {
  int16_t* data = nullptr;
  size_t samples = 0;
};

struct ReminderItem {
  String id;
  String title;
  int64_t eventTs = 0;
  int leadMin = 60;
};

struct InstalledAppSlot {
  esp_partition_subtype_t subtype;
  String label;
};

struct HardwareServices {
  freeink::UsbMassStorage usbMsc;
  BatteryMonitor battery;
  Microphone mic;
  Rtc rtc;
  LedManager led;
  FrontlightManager frontlight;
  Imu imu;
};

struct ReminderState {
  std::vector<ReminderItem> reminders;
  std::vector<String> dismissedIds;
  std::vector<NotifItem> activeNotifs;
  int notifIdx = 0;
  int64_t nextReminderTriggerTs = 0;
  NotifGesture notifGesture;
  std::vector<AgendaPreviewItem> agendaPreview;
};

struct RecordingState {
  RecLifecycleState lifecycle = RecLifecycleState::IDLE;
  std::atomic<bool> stopRequested{false};
  std::atomic<bool> taskRunning{false};
  RecSubState subState = RecSubState::NONE;
  uint32_t btnAPressMs = 0;
  String highlights;
  int highlightCount = 0;
  std::atomic<bool> sdWriteError{false};
  std::atomic<uint32_t> droppedAudioChunks{0};
  SemaphoreHandle_t recDoneSem = nullptr;
  FsFile wavFile;
  String currentWavPath;
  uint32_t recordedBytes = 0;
  uint32_t recStartMs = 0;
  uint32_t lastRecDrawMs = 0;
  uint32_t lastWavFlushMs = 0;
  uint32_t recDrawCycles = 0;
  int16_t* ringBuf[RING_SLOTS] = {nullptr};
  QueueHandle_t freeQueue = nullptr;
  QueueHandle_t readyQueue = nullptr;
  TaskHandle_t recTaskHandle = nullptr;

  bool isActive() const {
    return lifecycle == RecLifecycleState::ACTIVE || lifecycle == RecLifecycleState::WRITE_ERROR;
  }
  bool isAskSubstate() const {
    return subState == RecSubState::ASK_TAP_ACTIVE || subState == RecSubState::ASK_PTT_ACTIVE;
  }
};

struct BleHidState {
  inkbrain::BleHid hid;
  inkbrain::TouchpadFsm touchpad;
  inkbrain::KbMode kbMode = inkbrain::KbMode::LETTERS;
  inkbrain::ShiftState shift = inkbrain::ShiftState::OFF;
  bool connected = false;
  bool touchInPad = false;
  uint8_t mouseButtons = 0;
  uint8_t hwButtons = 0;
  uint32_t lastBattNotifyMs = 0;
};

struct VaultViewState {
  String vaultDir = inkbrain::paths::kVaultRoot;
  std::vector<VaultEntry> vaultEntries;
  int vaultScroll = 0;
  String openMdPath;
  std::vector<String> mdLines;
  inkbrain::MdPaginator paginator;
  std::vector<RenderedCheckbox> renderedCheckboxes;
};

struct AppContext {
  HardwareServices hw;
  UiPrefs prefs;
  AppState state = AppState::HOME;
  SyncPhase syncPhase = SyncPhase::IDLE;
  AppConfig config;
  OtaStatusInfo otaInfo;
  std::vector<InstalledAppSlot> installedApps;
  bool sdOk = false;
  int pendingWavCount = 0;
  BannerState banner;
  AskToastState askToast;
  AskReplyState askReply;
  RecordingState rec;
  ReminderState rem;
  VaultViewState vault;
  std::vector<String> scannedSsids;
  KeyboardSession kb;
  BleHidState bleHid;
  inkbrain::PowerButtonFsm powerBtn;
  inkbrain::OrientationFsm orientation;
  ImuPowerState imuPower = ImuPowerState::UNKNOWN;
  inkbrain::SliderGestureFsm sliderGesture;
  uint32_t lastActivityMs = 0;
  uint32_t lastImuPollMs = 0;

  void setState(AppState next);
};

struct ScopedSyncPhase {
  AppContext& ctx;
  ScopedSyncPhase(AppContext& c, SyncPhase p) : ctx(c) { ctx.syncPhase = p; }
  void set(SyncPhase p) { ctx.syncPhase = p; }
  ~ScopedSyncPhase() { ctx.syncPhase = SyncPhase::IDLE; }
};

AppContext& app_ctx();
void set_cpu_profile(CpuProfile profile);
void apply_current_cpu_profile();
void init_ttf_renderer();
void sync_imu_power(AppContext& ctx);
void discover_installed_apps(AppContext& ctx);
void format_clock_hhmm(AppContext& ctx, char* out, size_t n);
