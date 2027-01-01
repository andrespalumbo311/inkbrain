#pragma once

#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <M5Pm1.h>
#include <PowerManager.h>

#include <algorithm>
#include <cstring>

// Compact 5x7 ASCII font (0x20..0x7E)
static const uint8_t FONT5X7[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, // ' '
    {0x00, 0x00, 0x5F, 0x00, 0x00}, // '!'
    {0x00, 0x07, 0x00, 0x07, 0x00}, // '"'
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, // '#'
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, // '$'
    {0x23, 0x13, 0x08, 0x64, 0x62}, // '%'
    {0x36, 0x49, 0x55, 0x22, 0x50}, // '&'
    {0x00, 0x05, 0x03, 0x00, 0x00}, // '''
    {0x00, 0x1C, 0x22, 0x41, 0x00}, // '('
    {0x00, 0x41, 0x22, 0x1C, 0x00}, // ')'
    {0x08, 0x2A, 0x1C, 0x2A, 0x08}, // '*'
    {0x08, 0x08, 0x3E, 0x08, 0x08}, // '+'
    {0x00, 0x50, 0x30, 0x00, 0x00}, // ','
    {0x08, 0x08, 0x08, 0x08, 0x08}, // '-'
    {0x00, 0x60, 0x60, 0x00, 0x00}, // '.'
    {0x20, 0x10, 0x08, 0x04, 0x02}, // '/'
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // '0'
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // '1'
    {0x42, 0x61, 0x51, 0x49, 0x46}, // '2'
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // '3'
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // '4'
    {0x27, 0x45, 0x45, 0x45, 0x39}, // '5'
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // '6'
    {0x01, 0x71, 0x09, 0x05, 0x03}, // '7'
    {0x36, 0x49, 0x49, 0x49, 0x36}, // '8'
    {0x06, 0x49, 0x49, 0x29, 0x1E}, // '9'
    {0x00, 0x36, 0x36, 0x00, 0x00}, // ':'
    {0x00, 0x56, 0x36, 0x00, 0x00}, // ';'
    {0x00, 0x08, 0x14, 0x22, 0x41}, // '<'
    {0x14, 0x14, 0x14, 0x14, 0x14}, // '='
    {0x41, 0x22, 0x14, 0x08, 0x00}, // '>'
    {0x02, 0x01, 0x51, 0x09, 0x06}, // '?'
    {0x32, 0x49, 0x79, 0x41, 0x3E}, // '@'
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, // 'A'
    {0x7F, 0x49, 0x49, 0x49, 0x36}, // 'B'
    {0x3E, 0x41, 0x41, 0x41, 0x22}, // 'C'
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, // 'D'
    {0x7F, 0x49, 0x49, 0x49, 0x41}, // 'E'
    {0x7F, 0x09, 0x09, 0x01, 0x01}, // 'F'
    {0x3E, 0x41, 0x41, 0x51, 0x32}, // 'G'
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, // 'H'
    {0x00, 0x41, 0x7F, 0x41, 0x00}, // 'I'
    {0x20, 0x40, 0x41, 0x3F, 0x01}, // 'J'
    {0x7F, 0x08, 0x14, 0x22, 0x41}, // 'K'
    {0x7F, 0x40, 0x40, 0x40, 0x40}, // 'L'
    {0x7F, 0x02, 0x04, 0x02, 0x7F}, // 'M'
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, // 'N'
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, // 'O'
    {0x7F, 0x09, 0x09, 0x09, 0x06}, // 'P'
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, // 'Q'
    {0x7F, 0x09, 0x19, 0x29, 0x46}, // 'R'
    {0x46, 0x49, 0x49, 0x49, 0x31}, // 'S'
    {0x01, 0x01, 0x7F, 0x01, 0x01}, // 'T'
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, // 'U'
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, // 'V'
    {0x7F, 0x20, 0x18, 0x20, 0x7F}, // 'W'
    {0x63, 0x14, 0x08, 0x14, 0x63}, // 'X'
    {0x03, 0x04, 0x78, 0x04, 0x03}, // 'Y'
    {0x61, 0x51, 0x49, 0x45, 0x43}, // 'Z'
    {0x00, 0x00, 0x7F, 0x41, 0x41}, // '['
    {0x02, 0x04, 0x08, 0x10, 0x20}, // '\'
    {0x41, 0x41, 0x7F, 0x00, 0x00}, // ']'
    {0x04, 0x02, 0x01, 0x02, 0x04}, // '^'
    {0x40, 0x40, 0x40, 0x40, 0x40}, // '_'
    {0x00, 0x01, 0x02, 0x04, 0x00}, // '`'
    {0x20, 0x54, 0x54, 0x54, 0x78}, // 'a'
    {0x7F, 0x48, 0x44, 0x44, 0x38}, // 'b'
    {0x38, 0x44, 0x44, 0x44, 0x20}, // 'c'
    {0x38, 0x44, 0x44, 0x48, 0x7F}, // 'd'
    {0x38, 0x54, 0x54, 0x54, 0x18}, // 'e'
    {0x08, 0x7E, 0x09, 0x01, 0x02}, // 'f'
    {0x08, 0x14, 0x54, 0x54, 0x3C}, // 'g'
    {0x7F, 0x08, 0x04, 0x04, 0x78}, // 'h'
    {0x00, 0x44, 0x7D, 0x40, 0x00}, // 'i'
    {0x20, 0x40, 0x44, 0x3D, 0x00}, // 'j'
    {0x00, 0x7F, 0x10, 0x28, 0x44}, // 'k'
    {0x00, 0x41, 0x7F, 0x40, 0x00}, // 'l'
    {0x7C, 0x04, 0x18, 0x04, 0x78}, // 'm'
    {0x7C, 0x08, 0x04, 0x04, 0x78}, // 'n'
    {0x38, 0x44, 0x44, 0x44, 0x38}, // 'o'
    {0x7C, 0x14, 0x14, 0x14, 0x08}, // 'p'
    {0x08, 0x14, 0x14, 0x18, 0x7C}, // 'q'
    {0x7C, 0x08, 0x04, 0x04, 0x08}, // 'r'
    {0x48, 0x54, 0x54, 0x54, 0x20}, // 's'
    {0x04, 0x3F, 0x44, 0x40, 0x20}, // 't'
    {0x3C, 0x40, 0x40, 0x20, 0x7C}, // 'u'
    {0x1C, 0x20, 0x40, 0x20, 0x1C}, // 'v'
    {0x3C, 0x40, 0x30, 0x40, 0x3C}, // 'w'
    {0x44, 0x28, 0x10, 0x28, 0x44}, // 'x'
    {0x0C, 0x50, 0x50, 0x50, 0x3C}, // 'y'
    {0x44, 0x64, 0x54, 0x4C, 0x44}, // 'z'
    {0x00, 0x08, 0x36, 0x41, 0x00}, // '{'
    {0x00, 0x00, 0x7F, 0x00, 0x00}, // '|'
    {0x00, 0x41, 0x36, 0x08, 0x00}, // '}'
    {0x08, 0x04, 0x08, 0x10, 0x08}, // '~'
};

class PortraitCanvas {
 public:
  static constexpr int WIDTH = 480;
  static constexpr int HEIGHT = 800;
  static constexpr int PANEL_W = EInkDisplay::DISPLAY_WIDTH;   // 800
  static constexpr int PANEL_H = EInkDisplay::DISPLAY_HEIGHT;  // 480
  static constexpr int PANEL_W_BYTES = PANEL_W / 8;            // 100

  using TextHook = void (*)(int x, int y, const char* s, int scale, bool black);

  explicit PortraitCanvas(EInkDisplay& display) : disp_(display) {}

  void setInverted180(bool inv) { inverted180_ = inv; }
  bool isInverted180() const { return inverted180_; }

  void setTextHook(TextHook hook) { textHook_ = hook; }

  void setClipRect(int x, int y, int w, int h) {
    clipActive_ = true;
    clipX0_ = x;
    clipY0_ = y;
    clipX1_ = x + w;
    clipY1_ = y + h;
  }

  void clearClipRect() { clipActive_ = false; }

  void clear(bool white = true) { disp_.clearScreen(white ? 0xFF : 0x00); }

  void drawPixel(int lx, int ly, bool black = true) {
    if (lx < 0 || lx >= WIDTH || ly < 0 || ly >= HEIGHT) return;
    if (clipActive_ && (lx < clipX0_ || lx >= clipX1_ || ly < clipY0_ || ly >= clipY1_)) return;
    const int phyX = inverted180_ ? (PANEL_W - 1 - ly) : ly;
    const int phyY = inverted180_ ? lx : (PANEL_H - 1 - lx);
    uint8_t* fb = disp_.getFrameBuffer();
    if (!fb) return;
    const uint32_t idx = static_cast<uint32_t>(phyY) * PANEL_W_BYTES + (phyX >> 3);
    const uint8_t mask = static_cast<uint8_t>(0x80u >> (phyX & 7));
    if (black) {
      fb[idx] &= ~mask;
    } else {
      fb[idx] |= mask;
    }
  }

  // Write a pixel into an external 1-bpp plane (e.g. grayscale overlay plane where 1 = gray).
  void setPlaneBit(uint8_t* plane, int lx, int ly, bool set) const {
    if (!plane || lx < 0 || lx >= WIDTH || ly < 0 || ly >= HEIGHT) return;
    if (clipActive_ && (lx < clipX0_ || lx >= clipX1_ || ly < clipY0_ || ly >= clipY1_)) return;
    const int phyX = inverted180_ ? (PANEL_W - 1 - ly) : ly;
    const int phyY = inverted180_ ? lx : (PANEL_H - 1 - lx);
    const uint32_t idx = static_cast<uint32_t>(phyY) * PANEL_W_BYTES + (phyX >> 3);
    const uint8_t mask = static_cast<uint8_t>(0x80u >> (phyX & 7));
    if (set) {
      plane[idx] |= mask;
    } else {
      plane[idx] &= ~mask;
    }
  }

  // Fused 1-bit framebuffer write + optional grayscale-plane clear (single bounds/clip/rotation pass).
  void drawPixelClearGray(uint8_t* grayPlane, int lx, int ly, bool black = true) {
    if (lx < 0 || lx >= WIDTH || ly < 0 || ly >= HEIGHT) return;
    if (clipActive_ && (lx < clipX0_ || lx >= clipX1_ || ly < clipY0_ || ly >= clipY1_)) return;
    uint8_t* fb = disp_.getFrameBuffer();
    if (!fb) return;
    const int phyX = inverted180_ ? (PANEL_W - 1 - ly) : ly;
    const int phyY = inverted180_ ? lx : (PANEL_H - 1 - lx);
    const uint32_t idx = static_cast<uint32_t>(phyY) * PANEL_W_BYTES + (phyX >> 3);
    const uint8_t mask = static_cast<uint8_t>(0x80u >> (phyX & 7));
    if (black) {
      fb[idx] &= ~mask;
    } else {
      fb[idx] |= mask;
    }
    if (grayPlane) {
      grayPlane[idx] &= ~mask;
    }
  }

  // Byte-level clipped rectangle fill on any 1-bpp physical framebuffer plane.
  // Portrait vertical spans (ly) map to contiguous physical X bytes, allowing memset on full bytes.
  void fillPlaneRect(uint8_t* plane, int x, int y, int w, int h, bool setBit) const {
    if (!plane || w <= 0 || h <= 0) return;
    int x0 = x;
    int y0 = y;
    int x1 = x + w;
    int y1 = y + h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > WIDTH) x1 = WIDTH;
    if (y1 > HEIGHT) y1 = HEIGHT;
    if (clipActive_) {
      if (x0 < clipX0_) x0 = clipX0_;
      if (y0 < clipY0_) y0 = clipY0_;
      if (x1 > clipX1_) x1 = clipX1_;
      if (y1 > clipY1_) y1 = clipY1_;
    }
    if (x0 >= x1 || y0 >= y1) return;

    const int px0 = inverted180_ ? (PANEL_W - y1) : y0;
    const int px1 = inverted180_ ? (PANEL_W - y0) : y1;
    const int py0 = inverted180_ ? x0 : (PANEL_H - x1);
    const int py1 = inverted180_ ? x1 : (PANEL_H - x0);

    const int firstByte = px0 >> 3;
    const int lastByte = (px1 - 1) >> 3;
    const uint8_t leadMask = static_cast<uint8_t>(0xFFu >> (px0 & 7));
    const uint8_t trailMask = static_cast<uint8_t>(0xFFu << (7 - ((px1 - 1) & 7)));

    if (firstByte == lastByte) {
      const uint8_t mask = static_cast<uint8_t>(leadMask & trailMask);
      if (setBit) {
        for (int py = py0; py < py1; ++py) {
          plane[static_cast<uint32_t>(py) * PANEL_W_BYTES + firstByte] |= mask;
        }
      } else {
        const uint8_t invMask = static_cast<uint8_t>(~mask);
        for (int py = py0; py < py1; ++py) {
          plane[static_cast<uint32_t>(py) * PANEL_W_BYTES + firstByte] &= invMask;
        }
      }
      return;
    }

    const int midCount = lastByte - firstByte - 1;
    if (setBit) {
      for (int py = py0; py < py1; ++py) {
        uint8_t* row = plane + static_cast<uint32_t>(py) * PANEL_W_BYTES;
        row[firstByte] |= leadMask;
        if (midCount > 0) std::memset(row + firstByte + 1, 0xFF, static_cast<size_t>(midCount));
        row[lastByte] |= trailMask;
      }
    } else {
      const uint8_t invLead = static_cast<uint8_t>(~leadMask);
      const uint8_t invTrail = static_cast<uint8_t>(~trailMask);
      for (int py = py0; py < py1; ++py) {
        uint8_t* row = plane + static_cast<uint32_t>(py) * PANEL_W_BYTES;
        row[firstByte] &= invLead;
        if (midCount > 0) std::memset(row + firstByte + 1, 0x00, static_cast<size_t>(midCount));
        row[lastByte] &= invTrail;
      }
    }
  }

  void fillRect(int x, int y, int w, int h, bool black = true) {
    fillPlaneRect(disp_.getFrameBuffer(), x, y, w, h, !black);
  }

  void drawFastHLine(int x, int y, int w, bool black = true) { fillRect(x, y, w, 1, black); }
  void drawFastVLine(int x, int y, int h, bool black = true) { fillRect(x, y, 1, h, black); }

  void drawRect(int x, int y, int w, int h, bool black = true) {
    if (w <= 0 || h <= 0) return;
    drawFastHLine(x, y, w, black);
    drawFastHLine(x, y + h - 1, w, black);
    drawFastVLine(x, y, h, black);
    drawFastVLine(x + w - 1, y, h, black);
  }

  void drawCircleHelper(int x0, int y0, int r, uint8_t cornername, bool black) {
    int f = 1 - r;
    int ddF_x = 1;
    int ddF_y = -2 * r;
    int x = 0;
    int y = r;
    while (x < y) {
      if (f >= 0) {
        y--;
        ddF_y += 2;
        f += ddF_y;
      }
      x++;
      ddF_x += 2;
      f += ddF_x;
      if (cornername & 0x4) {
        drawPixel(x0 + x, y0 + y, black);
        drawPixel(x0 + y, y0 + x, black);
      }
      if (cornername & 0x2) {
        drawPixel(x0 + x, y0 - y, black);
        drawPixel(x0 + y, y0 - x, black);
      }
      if (cornername & 0x8) {
        drawPixel(x0 - y, y0 + x, black);
        drawPixel(x0 - x, y0 + y, black);
      }
      if (cornername & 0x1) {
        drawPixel(x0 - y, y0 - x, black);
        drawPixel(x0 - x, y0 - y, black);
      }
    }
  }

  void drawRoundRect(int x, int y, int w, int h, int r, bool black = true) {
    if (w <= 0 || h <= 0) return;
    int maxR = ((w < h) ? w : h) / 2;
    if (r > maxR) r = maxR;
    drawFastHLine(x + r, y, w - 2 * r, black);
    drawFastHLine(x + r, y + h - 1, w - 2 * r, black);
    drawFastVLine(x, y + r, h - 2 * r, black);
    drawFastVLine(x + w - 1, y + r, h - 2 * r, black);
    drawCircleHelper(x + r, y + r, r, 1, black);
    drawCircleHelper(x + w - r - 1, y + r, r, 2, black);
    drawCircleHelper(x + w - r - 1, y + h - r - 1, r, 4, black);
    drawCircleHelper(x + r, y + h - r - 1, r, 8, black);
  }

  void fillCircleHelper(int x0, int y0, int r, uint8_t corners, int delta, bool black) {
    int f = 1 - r;
    int ddF_x = 1;
    int ddF_y = -2 * r;
    int x = 0;
    int y = r;
    int px = x;
    int py = y;
    delta++;
    while (x < y) {
      if (f >= 0) {
        y--;
        ddF_y += 2;
        f += ddF_y;
      }
      x++;
      ddF_x += 2;
      f += ddF_x;
      if (x < (y + 1)) {
        if (corners & 1) drawFastVLine(x0 + x, y0 - y, 2 * y + delta, black);
        if (corners & 2) drawFastVLine(x0 - x, y0 - y, 2 * y + delta, black);
      }
      if (y != py) {
        if (corners & 1) drawFastVLine(x0 + py, y0 - px, 2 * px + delta, black);
        if (corners & 2) drawFastVLine(x0 - py, y0 - px, 2 * px + delta, black);
        py = y;
      }
      px = x;
    }
  }

  void fillRoundRect(int x, int y, int w, int h, int r, bool black = true) {
    if (w <= 0 || h <= 0) return;
    int maxR = ((w < h) ? w : h) / 2;
    if (r > maxR) r = maxR;
    fillRect(x + r, y, w - 2 * r, h, black);
    fillCircleHelper(x + w - r - 1, y + r, r, 1, h - 2 * r - 1, black);
    fillCircleHelper(x + r, y + r, r, 2, h - 2 * r - 1, black);
  }

  void drawChar(int x, int y, char c, int scale, bool black = true) {
    if (c < 0x20 || c > 0x7E) c = '?';
    const uint8_t* glyph = FONT5X7[c - 0x20];
    for (int col = 0; col < 5; ++col) {
      uint8_t bits = glyph[col];
      for (int row = 0; row < 7; ++row) {
        if (bits & (1u << row)) {
          fillRect(x + col * scale, y + row * scale, scale, scale, black);
        }
      }
    }
  }

  void drawText(int x, int y, const char* s, int scale = 2, bool black = true) {
    if (!s) return;
    if (textHook_) {
      textHook_(x, y, s, scale, black);
      return;
    }
    drawTextBitmap(x, y, s, scale, black);
  }

  void drawTextBitmap(int x, int y, const char* s, int scale = 2, bool black = true) {
    if (!s) return;
    int cx = x;
    while (*s) {
      if (*s == '\n') {
        cx = x;
        y += 8 * scale;
      } else {
        drawChar(cx, y, *s, scale, black);
        cx += 6 * scale;
      }
      ++s;
    }
  }

  int drawTextWrapped(int x, int y, int maxX, const String& s, int scale = 2, bool black = true) {
    int cx = x;
    int cy = y;
    const int charW = 6 * scale;
    const int lineH = 8 * scale;
    for (size_t i = 0; i < s.length(); ++i) {
      char c = s[i];
      if (c == '\r') continue;
      if (c == '\n') {
        cx = x;
        cy += lineH;
        continue;
      }
      if (cx + charW > maxX) {
        cx = x;
        cy += lineH;
      }
      drawChar(cx, cy, c, scale, black);
      cx += charW;
    }
    return cy + lineH;
  }

  void displayWindowPortrait(int lx, int ly, int lw, int lh) {
    if (lw <= 0 || lh <= 0) return;
    int x0 = inverted180_ ? (PANEL_W - (ly + lh)) : ly;
    int x1 = inverted180_ ? (PANEL_W - ly) : (ly + lh);
    int y0 = inverted180_ ? lx : (PANEL_H - (lx + lw));
    int y1 = inverted180_ ? (lx + lw) : (PANEL_H - lx);
    x0 = std::max(0, x0) & ~7;
    x1 = (std::min(static_cast<int>(PANEL_W), x1) + 7) & ~7;
    y0 = std::max(0, y0);
    y1 = std::min(static_cast<int>(PANEL_H), y1);
    if (x1 > x0 && y1 > y0) {
      disp_.displayWindow(static_cast<uint16_t>(x0), static_cast<uint16_t>(y0),
                          static_cast<uint16_t>(x1 - x0), static_cast<uint16_t>(y1 - y0));
    }
  }

  void tapToPortrait(float nx, float ny, int& outX, int& outY) const {
    int phyX = static_cast<int>(nx * PANEL_W);
    int phyY = static_cast<int>(ny * PANEL_H);
    phyX = std::clamp(phyX, 0, PANEL_W - 1);
    phyY = std::clamp(phyY, 0, PANEL_H - 1);
    if (inverted180_) {
      outX = phyY;
      outY = PANEL_W - 1 - phyX;
    } else {
      outX = PANEL_H - 1 - phyY;
      outY = phyX;
    }
  }

 private:
  EInkDisplay& disp_;
  bool inverted180_ = false;
  TextHook textHook_ = nullptr;
  bool clipActive_ = false;
  int clipX0_ = 0, clipY0_ = 0, clipX1_ = 0, clipY1_ = 0;
};

inline void registerBusyCpuThrottle(EInkDisplay& disp, void (*restoreHook)() = nullptr) {
  disp.setBusyWaitHooks(
      []() { setCpuFrequencyMhz(80); },
      restoreHook ? restoreHook : []() { setCpuFrequencyMhz(240); });
}

inline void powerOffPaperMono(EInkDisplay& disp) {
  disp.deepSleep();
  freeink::PowerManager::powerDownRailsForSleep();
  if (freeink::m5pm1::requestShutdown()) {
    delay(1000);
  }
  freeink::PowerManager::deepSleepUntilPowerButton();
}
