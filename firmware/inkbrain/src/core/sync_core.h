#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace inkbrain {

struct __attribute__((packed)) WavHeader {
  char riff[4] = {'R', 'I', 'F', 'F'};
  uint32_t chunkSize = 0;
  char wave[4] = {'W', 'A', 'V', 'E'};
  char fmt[4] = {'f', 'm', 't', ' '};
  uint32_t subchunk1Size = 16;
  uint16_t audioFormat = 1;
  uint16_t numChannels = 1;
  uint32_t sampleRate = 16000;
  uint32_t byteRate = 32000;
  uint16_t blockAlign = 2;
  uint16_t bitsPerSample = 16;
  char data[4] = {'d', 'a', 't', 'a'};
  uint32_t subchunk2Size = 0;
};

static_assert(sizeof(WavHeader) == 44, "Standard PCM WAV header must be 44 bytes");

inline WavHeader make_wav_header(uint32_t dataBytes,
                                 uint32_t sampleRate = 16000,
                                 uint16_t bitsPerSample = 16,
                                 uint16_t numChannels = 1) {
  WavHeader h;
  h.numChannels = numChannels;
  h.sampleRate = sampleRate;
  h.bitsPerSample = bitsPerSample;
  h.blockAlign = static_cast<uint16_t>(numChannels * (bitsPerSample / 8));
  h.byteRate = sampleRate * h.blockAlign;
  h.subchunk2Size = dataBytes;
  h.chunkSize = 36 + dataBytes;
  return h;
}

inline std::string url_encode_std(std::string_view s) {
  std::string out;
  out.reserve(s.size() * 3);
  static constexpr char kHexDigits[] = "0123456789ABCDEF";
  for (unsigned char c : s) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~' || c == '/') {
      out.push_back(static_cast<char>(c));
    } else {
      out.push_back('%');
      out.push_back(kHexDigits[(c >> 4) & 0x0F]);
      out.push_back(kHexDigits[c & 0x0F]);
    }
  }
  return out;
}

inline uint32_t decode_utf8_next(const char*& p, const char* end) {
  if (p >= end) return 0;
  uint8_t c = static_cast<uint8_t>(*p++);
  if (c < 0x80) return c;
  if ((c & 0xE0) == 0xC0 && p < end) {
    uint8_t b1 = static_cast<uint8_t>(*p++);
    if ((b1 & 0xC0) != 0x80) return '?';
    uint32_t cp = ((c & 0x1F) << 6) | (b1 & 0x3F);
    return (cp >= 0x80) ? cp : '?';
  }
  if ((c & 0xF0) == 0xE0 && p + 1 < end) {
    uint8_t b1 = static_cast<uint8_t>(*p++);
    uint8_t b2 = static_cast<uint8_t>(*p++);
    if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80) return '?';
    uint32_t cp = ((c & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
    return (cp >= 0x800 && !(cp >= 0xD800 && cp <= 0xDFFF)) ? cp : '?';
  }
  if ((c & 0xF8) == 0xF0 && p + 2 < end) {
    uint8_t b1 = static_cast<uint8_t>(*p++);
    uint8_t b2 = static_cast<uint8_t>(*p++);
    uint8_t b3 = static_cast<uint8_t>(*p++);
    if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80 || (b3 & 0xC0) != 0x80) return '?';
    uint32_t cp = ((c & 0x07) << 18) | ((b1 & 0x3F) << 12) | ((b2 & 0x3F) << 6) | (b3 & 0x3F);
    return (cp >= 0x10000 && cp <= 0x10FFFF) ? cp : '?';
  }
  return '?';
}

inline std::string strip_trailing_slashes(std::string_view url) {
  while (!url.empty() && url.back() == '/') url.remove_suffix(1);
  return std::string(url);
}

inline bool is_safe_vault_rel_path(std::string_view rel) {
  if (rel.empty() || rel.front() == '/') return false;
  if (rel.find('\\') != std::string_view::npos) return false;
  size_t pos = 0;
  while (pos < rel.size()) {
    size_t slash = rel.find('/', pos);
    std::string_view seg = (slash == std::string_view::npos)
                               ? rel.substr(pos)
                               : rel.substr(pos, slash - pos);
    if (seg.empty() || seg == "." || seg == "..") return false;
    if (slash == std::string_view::npos) break;
    pos = slash + 1;
  }
  return true;
}

inline bool append_unique_dirty_path(std::vector<std::string>& dirty, std::string_view rel) {
  if (rel.empty()) return false;
  for (const auto& item : dirty) {
    if (item == rel) return false;
  }
  dirty.emplace_back(rel);
  return true;
}

enum class SlotUpdateState : uint8_t {
  UNKNOWN,
  UP_TO_DATE,
  UPDATE_AVAILABLE,
};

inline SlotUpdateState evaluate_slot_update(std::string_view latest,
                                            std::string_view installed) {
  if (latest.empty() || latest == "?") return SlotUpdateState::UNKNOWN;
  return (latest != installed) ? SlotUpdateState::UPDATE_AVAILABLE
                               : SlotUpdateState::UP_TO_DATE;
}

}  // namespace inkbrain
