#pragma once
#include <cstdint>
#include <cstring>

class EInkDisplay {
 public:
  static constexpr int DISPLAY_WIDTH = 800;
  static constexpr int DISPLAY_HEIGHT = 480;
  static constexpr size_t BUFFER_SIZE = (DISPLAY_WIDTH * DISPLAY_HEIGHT) / 8;

  enum RefreshMode { FULL_REFRESH = 0, FAST_REFRESH = 1 };

  EInkDisplay() {
    std::memset(fb_, 0xFF, sizeof(fb_));
    std::memset(gray_, 0x00, sizeof(gray_));
  }

  uint8_t* getFrameBuffer() { return fb_; }
  const uint8_t* getFrameBuffer() const { return fb_; }
  const uint8_t* getGrayBuffer() const { return gray_; }
  bool hasGrayOverlay() const { return hasGray_; }

  void clearScreen(uint8_t val = 0xFF) {
    std::memset(fb_, val, sizeof(fb_));
    std::memset(gray_, 0x00, sizeof(gray_));
    hasGray_ = false;
  }

  void displayBuffer(RefreshMode = FAST_REFRESH) { hasGray_ = false; }
  void displayGrayscaleBase(RefreshMode = FAST_REFRESH) { hasGray_ = false; }
  void copyGrayscaleLsbBuffers(const uint8_t* plane) {
    if (plane) std::memcpy(gray_, plane, sizeof(gray_));
  }
  void copyGrayscaleMsbBuffers(const uint8_t* plane) {
    if (plane) std::memcpy(gray_, plane, sizeof(gray_));
  }
  void displayGrayBuffer() { hasGray_ = true; }
  void displayWindow(int, int, int, int, RefreshMode = FAST_REFRESH) {}
  void controllerIdle() {}
  void deepSleep() {}
  template <typename F1, typename F2>
  void setBusyWaitHooks(F1, F2) {}

 private:
  uint8_t fb_[BUFFER_SIZE];
  uint8_t gray_[BUFFER_SIZE];
  bool hasGray_ = false;
};
