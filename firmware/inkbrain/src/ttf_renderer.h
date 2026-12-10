#pragma once

#include <Arduino.h>
#include <SDCardManager.h>
#include <TtfFont.h>
#include <esp_heap_caps.h>
#include <cstring>

#include "epd_canvas.h"

enum class FontRole : uint8_t {
  REGULAR = 0,
  BOLD = 1,
  MONO = 2,
};

class TtfMarkdownRenderer {
 public:
  static constexpr size_t ARENA_BYTES = 64 * 1024;
  static constexpr size_t MAX_TTF_BYTES = 4 * 1024 * 1024;

  TtfMarkdownRenderer() = default;
  ~TtfMarkdownRenderer() { release(); }
  TtfMarkdownRenderer(const TtfMarkdownRenderer&) = delete;
  TtfMarkdownRenderer& operator=(const TtfMarkdownRenderer&) = delete;
  TtfMarkdownRenderer(TtfMarkdownRenderer&&) = delete;
  TtfMarkdownRenderer& operator=(TtfMarkdownRenderer&&) = delete;

  bool begin() {
    if (ready_) return true;
    auto& sd = SDCardManager::getInstance();
    if (!sd.ready()) return false;

    const char* regCands[] = {"/config/font.ttf", "/fonts/font.ttf"};
    if (!loadFace(sd, regCands, 2, ttfData_, arenaBuf_, arena_, font_)) {
      release();
      return false;
    }

    grayPlane_ = static_cast<uint8_t*>(heap_caps_malloc(EInkDisplay::BUFFER_SIZE, MALLOC_CAP_SPIRAM));
    if (!grayPlane_) {
      release();
      return false;
    }
    memset(grayPlane_, 0, EInkDisplay::BUFFER_SIZE);

    // Optional real Bold & Monospace faces in PSRAM (graceful fallback to Regular if not on SD)
    const char* boldCands[] = {"/config/font_bold.ttf", "/fonts/font_bold.ttf"};
    hasBold_ = loadFace(sd, boldCands, 2, boldData_, boldArenaBuf_, boldArena_, boldFont_);

    const char* monoCands[] = {"/config/font_mono.ttf", "/fonts/font_mono.ttf"};
    hasMono_ = loadFace(sd, monoCands, 2, monoData_, monoArenaBuf_, monoArena_, monoFont_);

    ready_ = true;
    return true;
  }

  void release() {
    ready_ = false;
    hasBold_ = false;
    hasMono_ = false;
    if (ttfData_) { heap_caps_free(ttfData_); ttfData_ = nullptr; }
    if (arenaBuf_) { heap_caps_free(arenaBuf_); arenaBuf_ = nullptr; }
    if (boldData_) { heap_caps_free(boldData_); boldData_ = nullptr; }
    if (boldArenaBuf_) { heap_caps_free(boldArenaBuf_); boldArenaBuf_ = nullptr; }
    if (monoData_) { heap_caps_free(monoData_); monoData_ = nullptr; }
    if (monoArenaBuf_) { heap_caps_free(monoArenaBuf_); monoArenaBuf_ = nullptr; }
    if (grayPlane_) { heap_caps_free(grayPlane_); grayPlane_ = nullptr; }
  }

  bool isReady() const { return ready_; }
  bool hasBoldFace() const { return hasBold_; }
  bool hasMonoFace() const { return hasMono_; }
  uint8_t* grayPlane() const { return grayPlane_; }
  void clearGrayPlane() {
    if (grayPlane_) memset(grayPlane_, 0, EInkDisplay::BUFFER_SIZE);
  }

  int measureTextWidth(const char* s, int sizePx, FontRole role = FontRole::REGULAR) {
    if (!ready_ || !s) return 0;
    bool synthBold = false;
    freeink::font::TtfFont& f = selectFace(role, synthBold);
    int penX = 0;
    const char* p = s;
    const char* end = p + strlen(s);
    while (p < end) {
      uint32_t cp = nextUtf8(p, end);
      if (cp == 13 || cp == 10) continue;
      penX += f.advance(cp, sizePx, freeink::font::StyleNone) + (synthBold ? 1 : 0);
    }
    return penX;
  }

  struct InkBox {
    int minX = 0;
    int maxX = 0;
    int minY = 0;
    int maxY = 0;
    int width() const { return maxX - minX; }
    int height() const { return maxY - minY; }
  };

  // Measure actual rendered ink bounding box [minX..maxX, minY..maxY) relative to drawTextLine's (x, y).
  // Guarantees exact optical centering in BOTH X and Y regardless of font bearings or em-box headroom.
  InkBox measureTextInkBox(const char* s, int sizePx, FontRole role = FontRole::REGULAR) {
    InkBox b;
    if (!ready_ || !s || !*s) {
      b.maxY = sizePx;
      return b;
    }
    bool synthBold = false;
    freeink::font::TtfFont& f = selectFace(role, synthBold);
    const int ascent = f.ascent(sizePx);
    int penX = 0;
    int minX = 10000, maxX = -10000;
    int minY = 10000, maxY = -10000;
    const char* p = s;
    const char* end = p + strlen(s);
    while (p < end) {
      uint32_t cp = nextUtf8(p, end);
      if (cp == '\r' || cp == '\n') continue;
      if (cp <= 0x20) {
        penX += f.advance(cp, sizePx, freeink::font::StyleNone) + (synthBold ? 1 : 0);
        continue;
      }
      if (const auto* g = f.rasterize(cp, sizePx)) {
        if (g->width > 0 && g->height > 0) {
          int x0 = penX + g->xoff;
          int x1 = x0 + static_cast<int>(g->width) + (synthBold ? 1 : 0);
          int y0 = ascent + g->yoff;
          int y1 = y0 + static_cast<int>(g->height);
          if (x0 < minX) minX = x0;
          if (x1 > maxX) maxX = x1;
          if (y0 < minY) minY = y0;
          if (y1 > maxY) maxY = y1;
        }
        penX += g->advance + (synthBold ? 1 : 0);
      } else {
        penX += f.advance(cp, sizePx, freeink::font::StyleNone) + (synthBold ? 1 : 0);
      }
    }
    if (minX < maxX && minY < maxY) {
      b.minX = minX;
      b.maxX = maxX;
      b.minY = minY;
      b.maxY = maxY;
    } else {
      b.minX = 0;
      b.maxX = penX;
      b.minY = ascent / 4;
      b.maxY = ascent;
    }
    return b;
  }

  void measureTextInkY(const char* s, int sizePx, FontRole role, int& outTop, int& outBottom) {
    InkBox b = measureTextInkBox(s, sizePx, role);
    outTop = b.minY;
    outBottom = b.maxY;
  }

  void drawTextLine(PortraitCanvas& canvas, int x, int y, const char* s, int sizePx,
                    bool black = true, bool bold = false, bool mutedGray = false,
                    FontRole role = FontRole::REGULAR) {
    if (!ready_ || !s) return;
    if (bold && role == FontRole::REGULAR) role = FontRole::BOLD;
    bool synthBold = false;
    freeink::font::TtfFont& f = selectFace(role, synthBold);

    const int ascent = f.ascent(sizePx);
    int penX = x;
    int baseline = y + ascent;
    const char* p = s;
    const char* end = p + strlen(s);
    while (p < end) {
      uint32_t cp = nextUtf8(p, end);
      if (cp == '\r' || cp == '\n') continue;
      if (const auto* g = f.rasterize(cp, sizePx)) {
        const int gx = penX + g->xoff;
        const int gy = baseline + g->yoff;
        for (uint16_t row = 0; row < g->height; ++row) {
          for (uint16_t col = 0; col < g->width; ++col) {
            const uint8_t a = g->pixels[row * g->width + col];
            if (mutedGray) {
              if (a >= 108) {
                canvas.setPlaneBit(grayPlane_, gx + col, gy + row, true);
                if (synthBold) canvas.setPlaneBit(grayPlane_, gx + col + 1, gy + row, true);
              }
            } else if (a >= 158) {
              canvas.drawPixel(gx + col, gy + row, black);
              canvas.setPlaneBit(grayPlane_, gx + col, gy + row, false);
              if (synthBold) {
                canvas.drawPixel(gx + col + 1, gy + row, black);
                canvas.setPlaneBit(grayPlane_, gx + col + 1, gy + row, false);
              }
            } else if (a >= 80) {
              canvas.setPlaneBit(grayPlane_, gx + col, gy + row, true);
            }
          }
        }
        penX += g->advance + (synthBold ? 1 : 0);
      } else {
        penX += f.advance(cp, sizePx, freeink::font::StyleNone) + (synthBold ? 1 : 0);
      }
    }
  }

  int drawTextWrapped(PortraitCanvas& canvas, int x, int y, int maxX, const String& s,
                      int sizePx, bool bold = false, bool mutedGray = false,
                      FontRole role = FontRole::REGULAR) {
    if (!ready_) return canvas.drawTextWrapped(x, y, maxX, s, sizePx >= 24 ? 3 : 2, true);
    if (bold && role == FontRole::REGULAR) role = FontRole::BOLD;
    bool synthBold = false;
    freeink::font::TtfFont& f = selectFace(role, synthBold);

    const int lineH = f.lineHeight(sizePx);
    const int ascent = f.ascent(sizePx);
    int penX = x;
    int baseline = y + ascent;

    auto rasterCp = [&](uint32_t cp) {
      int adv = f.advance(cp, sizePx, freeink::font::StyleNone) + (synthBold ? 1 : 0);
      if (penX + adv > maxX && penX > x) {
        penX = x;
        baseline += lineH;
      }
      if (const auto* g = f.rasterize(cp, sizePx)) {
        const int gx = penX + g->xoff;
        const int gy = baseline + g->yoff;
        for (uint16_t row = 0; row < g->height; ++row) {
          for (uint16_t col = 0; col < g->width; ++col) {
            uint8_t a = g->pixels[row * g->width + col];
            if (mutedGray) {
              if (a >= 108) {
                canvas.setPlaneBit(grayPlane_, gx + col, gy + row, true);
              }
            } else if (a >= 158) {
              canvas.drawPixel(gx + col, gy + row, true);
              canvas.setPlaneBit(grayPlane_, gx + col, gy + row, false);
              if (synthBold) {
                canvas.drawPixel(gx + col + 1, gy + row, true);
                canvas.setPlaneBit(grayPlane_, gx + col + 1, gy + row, false);
              }
            } else if (a >= 80) {
              canvas.setPlaneBit(grayPlane_, gx + col, gy + row, true);
            }
          }
        }
        penX += g->advance + (synthBold ? 1 : 0);
      } else {
        penX += adv;
      }
    };

    const char* p = s.c_str();
    const char* end = p + s.length();
    while (p < end) {
      if (*p == '\r') { ++p; continue; }
      if (*p == '\n') {
        penX = x;
        baseline += lineH;
        ++p;
        continue;
      }
      if (*p == ' ') {
        if (penX > x) {
          int spAdv = f.advance(' ', sizePx, freeink::font::StyleNone);
          if (penX + spAdv <= maxX) penX += spAdv;
        }
        ++p;
        continue;
      }

      const char* wStart = p;
      int wordW = 0;
      const char* scan = p;
      while (scan < end && *scan != ' ' && *scan != '\n' && *scan != '\r') {
        uint32_t cp = nextUtf8(scan, end);
        wordW += f.advance(cp, sizePx, freeink::font::StyleNone) + (synthBold ? 1 : 0);
      }
      const char* wEnd = scan;

      if (penX > x && penX + wordW > maxX) {
        penX = x;
        baseline += lineH;
      }

      const char* drawP = wStart;
      while (drawP < wEnd) {
        uint32_t cp = nextUtf8(drawP, wEnd);
        rasterCp(cp);
      }
      p = wEnd;
    }
    return baseline - ascent + lineH;
  }

 private:
  freeink::font::TtfFont& selectFace(FontRole role, bool& outSynthBold) {
    outSynthBold = false;
    if (role == FontRole::BOLD) {
      if (hasBold_) return boldFont_;
      outSynthBold = true;
      return font_;
    }
    if (role == FontRole::MONO && hasMono_) {
      return monoFont_;
    }
    return font_;
  }

  static bool loadFace(SDCardManager& sd, const char* const* candidates, size_t nCand,
                       uint8_t*& dataOut, uint8_t*& arenaBufOut,
                       freeink::font::Arena& arena, freeink::font::TtfFont& font) {
    const char* foundPath = nullptr;
    for (size_t i = 0; i < nCand; ++i) {
      if (sd.exists(candidates[i])) {
        foundPath = candidates[i];
        break;
      }
    }
    if (!foundPath) return false;
    FsFile f = sd.open(foundPath, O_RDONLY);
    if (!f) return false;
    uint64_t fsz = f.fileSize();
    if (fsz == 0 || fsz > MAX_TTF_BYTES) {
      f.close();
      return false;
    }
    dataOut = static_cast<uint8_t*>(heap_caps_malloc(static_cast<size_t>(fsz), MALLOC_CAP_SPIRAM));
    arenaBufOut = static_cast<uint8_t*>(heap_caps_malloc(ARENA_BYTES, MALLOC_CAP_SPIRAM));
    if (!dataOut || !arenaBufOut) {
      f.close();
      if (dataOut) { heap_caps_free(dataOut); dataOut = nullptr; }
      if (arenaBufOut) { heap_caps_free(arenaBufOut); arenaBufOut = nullptr; }
      return false;
    }
    size_t totalRead = 0;
    while (totalRead < static_cast<size_t>(fsz)) {
      int n = f.read(dataOut + totalRead, static_cast<size_t>(fsz) - totalRead);
      if (n <= 0) break;
      totalRead += static_cast<size_t>(n);
    }
    f.close();
    if (totalRead != static_cast<size_t>(fsz)) {
      heap_caps_free(dataOut); dataOut = nullptr;
      heap_caps_free(arenaBufOut); arenaBufOut = nullptr;
      return false;
    }
    arena.init(arenaBufOut, ARENA_BYTES);
    if (!font.init(dataOut, static_cast<uint32_t>(fsz), arena)) {
      heap_caps_free(dataOut); dataOut = nullptr;
      heap_caps_free(arenaBufOut); arenaBufOut = nullptr;
      return false;
    }
    return true;
  }

  static uint32_t nextUtf8(const char*& p, const char* end) {
    uint8_t c = static_cast<uint8_t>(*p++);
    if (c < 0x80) return c;
    if ((c & 0xE0) == 0xC0 && p < end) {
      uint32_t cp = (c & 0x1F) << 6;
      cp |= (static_cast<uint8_t>(*p++) & 0x3F);
      return cp;
    }
    if ((c & 0xF0) == 0xE0 && p + 1 < end) {
      uint32_t cp = (c & 0x0F) << 12;
      cp |= (static_cast<uint8_t>(*p++) & 0x3F) << 6;
      cp |= (static_cast<uint8_t>(*p++) & 0x3F);
      return cp;
    }
    if ((c & 0xF8) == 0xF0 && p + 2 < end) {
      uint32_t cp = (c & 0x07) << 18;
      cp |= (static_cast<uint8_t>(*p++) & 0x3F) << 12;
      cp |= (static_cast<uint8_t>(*p++) & 0x3F) << 6;
      cp |= (static_cast<uint8_t>(*p++) & 0x3F);
      return cp;
    }
    return '?';
  }

  bool ready_ = false;
  bool hasBold_ = false;
  bool hasMono_ = false;
  uint8_t* ttfData_ = nullptr;
  uint8_t* arenaBuf_ = nullptr;
  uint8_t* boldData_ = nullptr;
  uint8_t* boldArenaBuf_ = nullptr;
  uint8_t* monoData_ = nullptr;
  uint8_t* monoArenaBuf_ = nullptr;
  uint8_t* grayPlane_ = nullptr;
  freeink::font::Arena arena_;
  freeink::font::TtfFont font_;
  freeink::font::Arena boldArena_;
  freeink::font::TtfFont boldFont_;
  freeink::font::Arena monoArena_;
  freeink::font::TtfFont monoFont_;
};
