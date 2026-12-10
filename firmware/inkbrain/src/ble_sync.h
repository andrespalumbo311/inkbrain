#pragma once
#include <Arduino.h>
#include <InputManager.h>
#include <Rtc.h>
#include <SDCardManager.h>

#include "core/fsm_core.h"
#include "core/inkbrain_paths.h"

extern InputManager g_input;

enum class BleSyncMode { FULL, ASK };

enum class BleSyncOutcome : uint8_t {
  COMPLETED = 0,
  CANCELLED,
  TIMED_OUT,
  ERROR,
};

struct BleSyncResult {
  BleSyncOutcome outcome = BleSyncOutcome::ERROR;
  int uploaded = 0;
  int failed = 0;
  int askUnreadInc = 0;
  bool vaultOk = false;
  bool bondedAfter = false;
  String summary;
  String askReply;
  String errorMsg;
};

struct BleSyncHooks {
  const char* notesDir = inkbrain::paths::kNotesDir;
  const char* vaultRoot = inkbrain::paths::kVaultRoot;
  const char* dirtyListPath = inkbrain::paths::kDirtyListPath;
  Rtc* rtc = nullptr;
  String apiKey;
  bool (*atomicReplace)(const String& target, const String& tmp) = nullptr;
  bool (*readSdLine)(FsFile& f, String& out) = nullptr;
  inkbrain::PowerButtonFsm* powerBtn = nullptr;
  void (*onDeepSleep)() = nullptr;
  void (*powerOff)() = nullptr;
  void (*onStatus)(const char* msg) = nullptr;
};

void run_ble_sync(BleSyncMode mode, const String& askPath,
                  BleSyncResult& outRes, const BleSyncHooks& hooks);
void ble_clear_all_bonds();
