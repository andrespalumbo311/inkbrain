#pragma once
#include <ft2build.h>
#include FT_FREETYPE_H

#include <cstdint>
#include <cstring>
#include <vector>

namespace freeink {
namespace font {

enum Style : uint8_t { StyleNone = 0 };

class Arena {
 public:
  void init(uint8_t*, size_t) {}
};

struct Glyph {
  int16_t xoff = 0;
  int16_t yoff = 0;
  uint16_t width = 0;
  uint16_t height = 0;
  int16_t advance = 0;
  const uint8_t* pixels = nullptr;
};

class TtfFont {
 public:
  ~TtfFont() {
    if (face_) FT_Done_Face(face_);
    if (ft_) FT_Done_FreeType(ft_);
  }

  bool init(const uint8_t* data, uint32_t size, Arena&) {
    if (FT_Init_FreeType(&ft_) != 0) return false;
    if (FT_New_Memory_Face(ft_, data, static_cast<FT_Long>(size), 0, &face_) != 0) {
      FT_Done_FreeType(ft_);
      ft_ = nullptr;
      return false;
    }
    return true;
  }

  int ascent(int sizePx) {
    setSize(sizePx);
    return face_ ? static_cast<int>(face_->size->metrics.ascender >> 6) : (sizePx * 4) / 5;
  }

  int lineHeight(int sizePx) {
    setSize(sizePx);
    return face_ ? static_cast<int>(face_->size->metrics.height >> 6) : (sizePx + 6);
  }

  int advance(uint32_t cp, int sizePx, Style = StyleNone) {
    if (!face_) return sizePx / 2;
    setSize(sizePx);
    if (FT_Load_Char(face_, cp, FT_LOAD_DEFAULT) != 0) return sizePx / 2;
    return static_cast<int>(face_->glyph->advance.x >> 6);
  }

  const Glyph* rasterize(uint32_t cp, int sizePx) {
    if (!face_) return nullptr;
    setSize(sizePx);
    if (FT_Load_Char(face_, cp, FT_LOAD_RENDER) != 0) return nullptr;
    FT_GlyphSlot slot = face_->glyph;
    const FT_Bitmap& bm = slot->bitmap;
    lastGlyph_.width = static_cast<uint16_t>(bm.width);
    lastGlyph_.height = static_cast<uint16_t>(bm.rows);
    lastGlyph_.xoff = static_cast<int16_t>(slot->bitmap_left);
    lastGlyph_.yoff = static_cast<int16_t>(-slot->bitmap_top);
    lastGlyph_.advance = static_cast<int16_t>(slot->advance.x >> 6);

    pixelBuf_.resize(static_cast<size_t>(bm.width) * static_cast<size_t>(bm.rows));
    for (unsigned int r = 0; r < bm.rows; ++r) {
      std::memcpy(pixelBuf_.data() + r * bm.width, bm.buffer + r * bm.pitch, bm.width);
    }
    lastGlyph_.pixels = pixelBuf_.data();
    return &lastGlyph_;
  }

 private:
  void setSize(int sizePx) {
    if (face_ && curSize_ != sizePx) {
      FT_Set_Pixel_Sizes(face_, 0, static_cast<FT_UInt>(sizePx));
      curSize_ = sizePx;
    }
  }

  FT_Library ft_ = nullptr;
  FT_Face face_ = nullptr;
  int curSize_ = -1;
  Glyph lastGlyph_;
  std::vector<uint8_t> pixelBuf_;
};

}  // namespace font
}  // namespace freeink
