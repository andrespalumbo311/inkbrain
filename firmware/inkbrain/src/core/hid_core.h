#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace inkbrain {

// USB HID Keyboard modifier bitmask (Report ID 1, byte 0)
constexpr uint8_t kHidModNone   = 0x00;
constexpr uint8_t kHidModLCtrl  = 0x01;
constexpr uint8_t kHidModLShift = 0x02;
constexpr uint8_t kHidModLAlt   = 0x04;
constexpr uint8_t kHidModLGui   = 0x08;
constexpr uint8_t kHidModRCtrl  = 0x10;
constexpr uint8_t kHidModRShift = 0x20;
constexpr uint8_t kHidModRAlt   = 0x40;  // AltGr on ISO keyboards
constexpr uint8_t kHidModRGui   = 0x80;

// Common USB HID Usage Page 0x07 key codes
constexpr uint8_t kHidKeyEnter     = 0x28;
constexpr uint8_t kHidKeyEsc       = 0x29;
constexpr uint8_t kHidKeyBackspace = 0x2A;
constexpr uint8_t kHidKeyTab       = 0x2B;
constexpr uint8_t kHidKeySpace     = 0x2C;

// Mouse button bitmask (Report ID 2, byte 0)
constexpr uint8_t kHidMouseLeft   = 0x01;
constexpr uint8_t kHidMouseRight  = 0x02;
constexpr uint8_t kHidMouseMiddle = 0x04;

// Consumer Control bitmask (Report ID 3, 1 byte)
constexpr uint8_t kHidConsumerVolUp   = 0x01;
constexpr uint8_t kHidConsumerVolDown = 0x02;

struct HidKeyCombo {
  uint8_t mod = 0;
  uint8_t key = 0;
  constexpr bool valid() const { return key != 0; }
};

// Maps an ASCII character to its physical USB HID Usage ID + modifiers for an
// Italian (IT, ISO) host keyboard layout.
inline constexpr HidKeyCombo hid_map_char_it(char c) {
  if (c >= 'a' && c <= 'z') {
    return {kHidModNone, static_cast<uint8_t>(0x04 + (c - 'a'))};
  }
  if (c >= 'A' && c <= 'Z') {
    return {kHidModLShift, static_cast<uint8_t>(0x04 + (c - 'A'))};
  }
  if (c >= '1' && c <= '9') {
    return {kHidModNone, static_cast<uint8_t>(0x1E + (c - '1'))};
  }
  if (c == '0') return {kHidModNone, 0x27};

  switch (c) {
    case ' ':  return {kHidModNone, kHidKeySpace};
    case '\n':
    case '\r': return {kHidModNone, kHidKeyEnter};
    case '\b': return {kHidModNone, kHidKeyBackspace};
    case '\t': return {kHidModNone, kHidKeyTab};

    // Number row shifted (IT layout)
    case '!':  return {kHidModLShift, 0x1E};  // Shift + 1
    case '"':  return {kHidModLShift, 0x1F};  // Shift + 2
    case '$':  return {kHidModLShift, 0x21};  // Shift + 4
    case '%':  return {kHidModLShift, 0x22};  // Shift + 5
    case '&':  return {kHidModLShift, 0x23};  // Shift + 6
    case '/':  return {kHidModLShift, 0x24};  // Shift + 7
    case '(':  return {kHidModLShift, 0x25};  // Shift + 8
    case ')':  return {kHidModLShift, 0x26};  // Shift + 9
    case '=':  return {kHidModLShift, 0x27};  // Shift + 0

    // Top-left ISO key (0x35): \ and |
    case '\\': return {kHidModNone,   0x35};
    case '|':  return {kHidModLShift, 0x35};

    // Keys right of 0: 0x2D (' / ? / `), 0x2E (ì / ^ / ~)
    case '\'': return {kHidModNone,   0x2D};
    case '?':  return {kHidModLShift, 0x2D};
    case '`':  return {kHidModRAlt,   0x2D};  // AltGr + ' (Linux IT)
    case '^':  return {kHidModLShift, 0x2E};  // Shift + ì
    case '~':  return {kHidModRAlt,   0x2E};  // AltGr + ì (Linux IT)

    // Keys right of P: 0x2F (è / [ / {), 0x30 (+ / * / ] / })
    case '[':  return {kHidModRAlt,   0x2F};
    case '{':  return {static_cast<uint8_t>(kHidModRAlt | kHidModLShift), 0x2F};
    case '+':  return {kHidModNone,   0x30};
    case '*':  return {kHidModLShift, 0x30};
    case ']':  return {kHidModRAlt,   0x30};
    case '}':  return {static_cast<uint8_t>(kHidModRAlt | kHidModLShift), 0x30};

    // Keys right of L: 0x33 (ò / @), 0x34 (à / #)
    case '@':  return {kHidModRAlt,   0x33};
    case '#':  return {kHidModRAlt,   0x34};

    // ISO non-US key next to Left Shift (0x64): < and >
    case '<':  return {kHidModNone,   0x64};
    case '>':  return {kHidModLShift, 0x64};

    // Keys right of M: 0x36 (, / ;), 0x37 (. / :), 0x38 (- / _)
    case ',':  return {kHidModNone,   0x36};
    case ';':  return {kHidModLShift, 0x36};
    case '.':  return {kHidModNone,   0x37};
    case ':':  return {kHidModLShift, 0x37};
    case '-':  return {kHidModNone,   0x38};
    case '_':  return {kHidModLShift, 0x38};

    default:   return {kHidModNone, 0};
  }
}

struct TouchpadOutput {
  int8_t dx = 0;
  int8_t dy = 0;
  int8_t wheel = 0;
  bool leftClick = false;
  bool rightClick = false;
  bool leftDown = false;

  bool hasReport() const {
    return dx != 0 || dy != 0 || wheel != 0 || leftClick || rightClick;
  }
};

// Pure C++20 touchpad state machine supporting:
//  - 1-finger relative cursor with smooth pointer acceleration & fractional carry
//  - 1-finger tap -> left click
//  - double-tap & hold -> left-button drag lock
//  - stationary long-press (>= 450 ms) -> right click
//  - right-edge scroll strip -> vertical scroll wheel
//  - optional 2-finger tap (right click) and 2-finger drag (scroll) when hardware provides 2 contacts
class TouchpadFsm {
 public:
  static constexpr int kTapSlopPx = 8;
  static constexpr int kScrollStepPx = 22;
  static constexpr uint32_t kTapMaxMs = 320;
  static constexpr uint32_t kDoubleTapWindowMs = 280;
  static constexpr int kDoubleTapMaxDistPx = 36;
  static constexpr uint32_t kLongPressMs = 450;

  void reset() {
    mode_ = Mode::IDLE;
    moved_ = false;
    dragLock_ = false;
    longPressFired_ = false;
    accX_ = 0.0f;
    accY_ = 0.0f;
    scrollAccY_ = 0.0f;
  }

  TouchpadOutput update(uint8_t count, int x0, int y0, int x1, int y1,
                        int scrollStripX, uint32_t nowMs) {
    TouchpadOutput out{};

    if (count == 0) {
      if (mode_ == Mode::ONE_FINGER) {
        if (!moved_ && !longPressFired_ && (nowMs - downMs_) <= kTapMaxMs) {
          out.leftClick = true;
          lastTapValid_ = true;
          lastTapMs_ = nowMs;
          lastTapX_ = startX_;
          lastTapY_ = startY_;
        }
      } else if (mode_ == Mode::TWO_FINGER) {
        if (!moved_ && (nowMs - downMs_) <= 350) {
          out.rightClick = true;
        }
      }
      reset();
      out.leftDown = false;
      return out;
    }

    if (count >= 2) {
      const int cx = (x0 + x1) / 2;
      const int cy = (y0 + y1) / 2;
      if (mode_ != Mode::TWO_FINGER) {
        mode_ = Mode::TWO_FINGER;
        downMs_ = nowMs;
        startX_ = lastX_ = cx;
        startY_ = lastY_ = cy;
        moved_ = false;
        dragLock_ = false;
        scrollAccY_ = 0.0f;
        return out;
      }
      const int ddy = cy - lastY_;
      lastX_ = cx;
      lastY_ = cy;
      if (std::abs(cx - startX_) > 14 || std::abs(cy - startY_) > 14) {
        moved_ = true;
      }
      if (moved_ && ddy != 0) {
        scrollAccY_ += static_cast<float>(ddy);
        out.wheel = consumeScrollSteps(scrollAccY_);
      }
      return out;
    }

    if (mode_ == Mode::TWO_FINGER) {
      return out;
    }

    if (mode_ == Mode::IDLE) {
      downMs_ = nowMs;
      startX_ = lastX_ = x0;
      startY_ = lastY_ = y0;
      moved_ = false;
      longPressFired_ = false;
      accX_ = 0.0f;
      accY_ = 0.0f;
      scrollAccY_ = 0.0f;

      if (scrollStripX > 0 && x0 >= scrollStripX) {
        mode_ = Mode::SCROLL_STRIP;
        dragLock_ = false;
      } else {
        mode_ = Mode::ONE_FINGER;
        dragLock_ = false;
        if (lastTapValid_ && (nowMs - lastTapMs_) <= kDoubleTapWindowMs &&
            std::abs(x0 - lastTapX_) <= kDoubleTapMaxDistPx &&
            std::abs(y0 - lastTapY_) <= kDoubleTapMaxDistPx) {
          dragLock_ = true;
          lastTapValid_ = false;
        }
      }
      out.leftDown = dragLock_;
      return out;
    }

    if (mode_ == Mode::SCROLL_STRIP) {
      const int ddy = y0 - lastY_;
      lastX_ = x0;
      lastY_ = y0;
      if (ddy != 0) {
        scrollAccY_ += static_cast<float>(ddy);
        out.wheel = consumeScrollSteps(scrollAccY_);
      }
      return out;
    }

    // mode_ == Mode::ONE_FINGER
    const int ddx = x0 - lastX_;
    const int ddy = y0 - lastY_;
    lastX_ = x0;
    lastY_ = y0;

    if (!moved_) {
      const int totalDx = x0 - startX_;
      const int totalDy = y0 - startY_;
      if (totalDx * totalDx + totalDy * totalDy > kTapSlopPx * kTapSlopPx) {
        moved_ = true;
      } else if (!dragLock_ && !longPressFired_ && (nowMs - downMs_) >= kLongPressMs) {
        longPressFired_ = true;
        out.rightClick = true;
        lastTapValid_ = false;
      }
    }

    if (moved_ && (ddx != 0 || ddy != 0)) {
      const float speed = std::sqrt(static_cast<float>(ddx * ddx + ddy * ddy));
      const float gain = 1.35f + std::min(speed * 0.045f, 2.25f);
      accX_ += static_cast<float>(ddx) * gain;
      accY_ += static_cast<float>(ddy) * gain;
      const int emitX = std::clamp(static_cast<int>(accX_), -127, 127);
      const int emitY = std::clamp(static_cast<int>(accY_), -127, 127);
      accX_ -= static_cast<float>(emitX);
      accY_ -= static_cast<float>(emitY);
      out.dx = static_cast<int8_t>(emitX);
      out.dy = static_cast<int8_t>(emitY);
    }

    out.leftDown = dragLock_;
    return out;
  }

  bool isDragLocked() const { return dragLock_; }

 private:
  enum class Mode : uint8_t { IDLE, ONE_FINGER, SCROLL_STRIP, TWO_FINGER };

  static int8_t consumeScrollSteps(float& acc) {
    int steps = 0;
    while (acc >= static_cast<float>(kScrollStepPx)) {
      acc -= static_cast<float>(kScrollStepPx);
      ++steps;
    }
    while (acc <= -static_cast<float>(kScrollStepPx)) {
      acc += static_cast<float>(kScrollStepPx);
      --steps;
    }
    return static_cast<int8_t>(std::clamp(steps, -12, 12));
  }

  Mode mode_ = Mode::IDLE;
  uint32_t downMs_ = 0;
  int startX_ = 0;
  int startY_ = 0;
  int lastX_ = 0;
  int lastY_ = 0;
  bool moved_ = false;
  bool dragLock_ = false;
  bool longPressFired_ = false;
  float accX_ = 0.0f;
  float accY_ = 0.0f;
  float scrollAccY_ = 0.0f;

  bool lastTapValid_ = false;
  uint32_t lastTapMs_ = 0;
  int lastTapX_ = 0;
  int lastTapY_ = 0;
};

}  // namespace inkbrain
