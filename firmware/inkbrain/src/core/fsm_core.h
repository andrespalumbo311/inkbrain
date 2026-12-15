#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace inkbrain {

// ============================================================================
// 1. Power Button Single/Double-Click FSM (sentinel-free, rollover-safe)
// ============================================================================
inline constexpr uint32_t kPowerDoubleClickMs = 650;

enum class PowerButtonState : uint8_t {
  IDLE,
  AWAITING_DOUBLE_CLICK,
};

enum class PowerButtonAction : uint8_t {
  NONE,
  ENTER_SLEEP,
  POWER_OFF,
};

inline constexpr uint32_t kPowerStartupGuardMs = 600;

struct PowerButtonFsm {
  PowerButtonState state = PowerButtonState::IDLE;
  uint32_t firstReleaseMs = 0;
  bool startupGuardActive = false;
  uint32_t startupGuardStartMs = 0;
  uint32_t startupGuardDurationMs = kPowerStartupGuardMs;

  void armStartupGuard(uint32_t nowMs, uint32_t guardMs = kPowerStartupGuardMs) {
    reset();
    startupGuardActive = (guardMs > 0);
    startupGuardStartMs = nowMs;
    startupGuardDurationMs = guardMs;
  }

  bool isStartupGuarded(uint32_t nowMs) {
    if (!startupGuardActive) return false;
    if (static_cast<uint32_t>(nowMs - startupGuardStartMs) >= startupGuardDurationMs) {
      startupGuardActive = false;
      return false;
    }
    return true;
  }

  PowerButtonAction onRelease(uint32_t nowMs, uint32_t windowMs = kPowerDoubleClickMs) {
    if (isStartupGuarded(nowMs)) {
      return PowerButtonAction::NONE;
    }
    if (state == PowerButtonState::AWAITING_DOUBLE_CLICK &&
        static_cast<uint32_t>(nowMs - firstReleaseMs) <= windowMs) {
      state = PowerButtonState::IDLE;
      return PowerButtonAction::POWER_OFF;
    }
    state = PowerButtonState::AWAITING_DOUBLE_CLICK;
    firstReleaseMs = nowMs;
    return PowerButtonAction::NONE;
  }

  PowerButtonAction tick(uint32_t nowMs, uint32_t windowMs = kPowerDoubleClickMs) {
    if (isStartupGuarded(nowMs)) {
      return PowerButtonAction::NONE;
    }
    if (state == PowerButtonState::AWAITING_DOUBLE_CLICK &&
        static_cast<uint32_t>(nowMs - firstReleaseMs) > windowMs) {
      state = PowerButtonState::IDLE;
      return PowerButtonAction::ENTER_SLEEP;
    }
    return PowerButtonAction::NONE;
  }

  void reset() {
    state = PowerButtonState::IDLE;
    firstReleaseMs = 0;
  }
};

// ============================================================================
// 2. IMU Orientation Hysteresis FSM (Schmitt trigger)
// ============================================================================
enum class OrientationState : uint8_t {
  NORMAL_0,
  INVERTED_180,
};

struct OrientationFsm {
  OrientationState state = OrientationState::NORMAL_0;

  bool update(float ay, float threshold = 0.65f) {
    OrientationState next = state;
    if (ay > threshold) {
      next = OrientationState::INVERTED_180;
    } else if (ay < -threshold) {
      next = OrientationState::NORMAL_0;
    }
    if (next == state) return false;
    state = next;
    return true;
  }

  bool isInverted() const { return state == OrientationState::INVERTED_180; }
};

// ============================================================================
// 3. Markdown Paginator (enforces non-empty pageStarts & bounds invariants)
// ============================================================================
struct MdPaginator {
  std::vector<size_t> pageStarts{0};
  size_t currentPageIdx = 0;
  size_t nextPageStart = 0;
  uint32_t drawCycles = 0;

  void reset() {
    pageStarts = {0};
    currentPageIdx = 0;
    nextPageStart = 0;
    drawCycles = 0;
  }

  size_t currentStartLine() const {
    if (pageStarts.empty()) return 0;
    const size_t idx = (currentPageIdx < pageStarts.size()) ? currentPageIdx : (pageStarts.size() - 1);
    return pageStarts[idx];
  }

  bool isFirstPage() const { return currentPageIdx == 0; }
  bool hasNextPage(size_t totalLines) const { return nextPageStart < totalLines; }

  bool stepPrev() {
    if (currentPageIdx == 0) return false;
    --currentPageIdx;
    ++drawCycles;
    return true;
  }

  bool stepNext(size_t totalLines) {
    if (nextPageStart >= totalLines) return false;
    if (currentPageIdx + 1 >= pageStarts.size()) {
      pageStarts.push_back(nextPageStart);
    }
    ++currentPageIdx;
    ++drawCycles;
    return true;
  }

  void reflowAtCurrentLine() {
    const size_t cur = currentStartLine();
    if (cur > 0) {
      pageStarts = {0, cur};
      currentPageIdx = 1;
    } else {
      pageStarts = {0};
      currentPageIdx = 0;
    }
  }

  bool shouldFullRefresh() const { return (drawCycles % 10) == 0; }
};

// ============================================================================
// 4. Atomic SD File Recovery Decision Table (all 8 (orig, tmp, bak) states)
// ============================================================================
enum class AtomicRecoveryAction : uint8_t {
  NONE,
  REMOVE_BAK,
  REMOVE_TMP,
  REMOVE_BAK_AND_TMP,
  PROMOTE_TMP_AND_REMOVE_BAK,
  RESTORE_BAK,
};

inline AtomicRecoveryAction decide_atomic_recovery(bool hasOrig, bool hasTmp, bool hasBak) {
  if (hasBak) {
    if (hasOrig) {
      return hasTmp ? AtomicRecoveryAction::REMOVE_BAK_AND_TMP
                    : AtomicRecoveryAction::REMOVE_BAK;
    }
    return hasTmp ? AtomicRecoveryAction::PROMOTE_TMP_AND_REMOVE_BAK
                  : AtomicRecoveryAction::RESTORE_BAK;
  }
  if (hasTmp) {
    // No .bak means atomic_replace_from_tmp never started; .tmp is an aborted write
    // regardless of whether orig exists yet.
    return AtomicRecoveryAction::REMOVE_TMP;
  }
  return AtomicRecoveryAction::NONE;
}

// ============================================================================
// 5. Keyboard Mode & Shift FSM (eliminates hidden SYMBOLS+ONESHOT/LOCK states)
// ============================================================================
enum class KbMode : uint8_t { LETTERS = 0, SYMBOLS = 1 };
enum class ShiftState : uint8_t { OFF = 0, ONESHOT = 1, LOCK = 2 };

inline void kb_press_shift(KbMode& mode, ShiftState& shift) {
  if (mode == KbMode::SYMBOLS) {
    mode = KbMode::LETTERS;
    shift = ShiftState::ONESHOT;
    return;
  }
  shift = static_cast<ShiftState>((static_cast<uint8_t>(shift) + 1) % 3);
}

inline void kb_toggle_mode(KbMode& mode, ShiftState& shift) {
  mode = (mode == KbMode::LETTERS) ? KbMode::SYMBOLS : KbMode::LETTERS;
  shift = ShiftState::OFF;
}

inline bool kb_on_char_committed(KbMode mode, ShiftState& shift) {
  if (mode == KbMode::LETTERS && shift == ShiftState::ONESHOT) {
    shift = ShiftState::OFF;
    return true;
  }
  return false;
}

// ============================================================================
// 6. Control Center Frontlight Slider Drag FSM
// ============================================================================
enum class SliderGestureState : uint8_t { IDLE, DRAGGING };

struct SliderGestureFsm {
  SliderGestureState state = SliderGestureState::IDLE;
  uint8_t lastPct = 0;

  bool isDragging() const { return state == SliderGestureState::DRAGGING; }

  void begin(uint8_t initialPct) {
    state = SliderGestureState::DRAGGING;
    lastPct = (initialPct > 100) ? 100 : initialPct;
  }

  bool update(uint8_t candidatePct, uint8_t minStep = 4) {
    if (!isDragging()) return false;
    if (candidatePct > 100) candidatePct = 100;
    const int diff = static_cast<int>(candidatePct) - static_cast<int>(lastPct);
    const bool hitEndpoint =
        (candidatePct == 0 || candidatePct == 100) && (candidatePct != lastPct);
    if (hitEndpoint || diff >= static_cast<int>(minStep) || diff <= -static_cast<int>(minStep)) {
      lastPct = candidatePct;
      return true;
    }
    return false;
  }

  void reset() { state = SliderGestureState::IDLE; }
};

// ============================================================================
// 7. BLE Session State Machine (adds explicit CONNECTED_UNENCRYPTED state)
// ============================================================================
enum class BleSessionState : uint8_t {
  ADVERTISING,
  CONNECTED_UNENCRYPTED,
  PAIRING_PIN,
  CONNECTED_WAIT_HELLO,
  AUTHENTICATED,
};

inline bool ble_allows_unpair(BleSessionState st) {
  return st == BleSessionState::ADVERTISING;
}

inline bool ble_uses_adv_timeout(BleSessionState st) {
  return st == BleSessionState::ADVERTISING;
}

inline BleSessionState ble_advance_link_state(BleSessionState current,
                                              bool connected,
                                              bool encrypted,
                                              bool authenticated) {
  if (!connected) return current;
  if (encrypted && authenticated) {
    if (current == BleSessionState::ADVERTISING ||
        current == BleSessionState::CONNECTED_UNENCRYPTED ||
        current == BleSessionState::PAIRING_PIN) {
      return BleSessionState::CONNECTED_WAIT_HELLO;
    }
    return current;
  }
  if (current == BleSessionState::ADVERTISING) {
    return BleSessionState::CONNECTED_UNENCRYPTED;
  }
  return current;
}

}  // namespace inkbrain
