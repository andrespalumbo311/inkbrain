#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace inkbrain::ble {

// BLE GATT v1 Service & Characteristic UUIDs
inline constexpr const char* kServiceUuid = "7b5d0001-9f3a-4b1c-8e2d-1a2b3c4d5e6f";
inline constexpr const char* kCtrlRxUuid  = "7b5d0002-9f3a-4b1c-8e2d-1a2b3c4d5e6f";
inline constexpr const char* kCtrlTxUuid  = "7b5d0003-9f3a-4b1c-8e2d-1a2b3c4d5e6f";
inline constexpr const char* kDataTxUuid  = "7b5d0004-9f3a-4b1c-8e2d-1a2b3c4d5e6f";
inline constexpr const char* kDataRxUuid  = "7b5d0005-9f3a-4b1c-8e2d-1a2b3c4d5e6f";

inline constexpr const char* kDeviceName = "InkBrain-PaperMono";

inline constexpr uint32_t kAdvWaitTimeoutMs = 60000;
inline constexpr uint32_t kIdleTimeoutMs    = 30000;
// 16-packet sliding window backed by std::deque assumes ESP32-S3 N16R8 PSRAM headroom.
inline constexpr uint16_t kWindowSize        = 16;
inline constexpr size_t   kDataHeaderBytes   = 4;
inline constexpr uint16_t kMaxTxPayloadBytes = 480;
inline constexpr uint16_t kMinTxPayloadBytes = 16;
inline constexpr size_t   kMaxAskReplyBytes  = 32768;

enum class TransferState : uint8_t {
  IDLE,
  TX_STREAMING,
  TX_WAIT_ACK,
  RX_RECEIVING,
};

enum class TxSource : uint8_t {
  NONE,
  MEMORY_BUF,
  SD_FILE,
};

enum class RxSink : uint8_t {
  NONE,
  ASK_REPLY_MEM,
  SD_TMP_FILE,
};

enum class CtrlCmd : uint8_t {
  HELLO,
  GET,
  ACK,
  DEL,
  CLEAR_DIRTY,
  PUT_BEGIN,
  PUT_END,
  STATUS,
  DONE,
  UNKNOWN,
};

struct DataPacketHeader {
  uint16_t seq = 0;
  uint16_t len = 0;
};

inline uint32_t crc32_update(uint32_t crc, const uint8_t* data, size_t len) {
  crc = ~crc;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int b = 0; b < 8; ++b) {
      crc = (crc >> 1) ^ (0xEDB88320u & (-(crc & 1u)));
    }
  }
  return ~crc;
}

inline void encode_data_header(uint8_t* dst4, uint16_t seq, uint16_t len) {
  dst4[0] = static_cast<uint8_t>(seq & 0xFFu);
  dst4[1] = static_cast<uint8_t>((seq >> 8) & 0xFFu);
  dst4[2] = static_cast<uint8_t>(len & 0xFFu);
  dst4[3] = static_cast<uint8_t>((len >> 8) & 0xFFu);
}

inline bool decode_data_packet(const uint8_t* pkt, size_t pktLen,
                               DataPacketHeader& outHdr,
                               const uint8_t*& outPayload) {
  if (!pkt || pktLen < kDataHeaderBytes) return false;
  uint16_t seq = static_cast<uint16_t>(pkt[0]) | (static_cast<uint16_t>(pkt[1]) << 8);
  uint16_t plen = static_cast<uint16_t>(pkt[2]) | (static_cast<uint16_t>(pkt[3]) << 8);
  if (plen > pktLen - kDataHeaderBytes) return false;
  outHdr.seq = seq;
  outHdr.len = plen;
  outPayload = pkt + kDataHeaderBytes;
  return true;
}

inline uint16_t calc_tx_max_payload(uint16_t peerMtu) {
  if (peerMtu <= 11) return kMinTxPayloadBytes;
  return std::min<uint16_t>(static_cast<uint16_t>(peerMtu - 7), kMaxTxPayloadBytes);
}

inline bool is_safe_subpath(std::string_view path, std::string_view prefix) {
  if (prefix.empty() || path.size() <= prefix.size()) return false;
  if (path.substr(0, prefix.size()) != prefix) return false;
  if (path.find("..") != std::string_view::npos) return false;
  return true;
}

inline bool verify_hello_api_key(std::string_view expectedKey, std::string_view providedKey) {
  if (expectedKey.empty()) return true;
  return expectedKey == providedKey;
}

inline bool should_send_put_ack(uint16_t inWindow, uint32_t received, uint32_t expectedSize) {
  return inWindow >= kWindowSize || received >= expectedSize;
}

inline bool should_wait_tx_ack(uint16_t inWindow, uint32_t sentBytes, uint32_t totalSize) {
  return inWindow >= kWindowSize && sentBytes < totalSize;
}

inline bool verify_put_complete(uint32_t received, uint32_t expectedSize,
                                uint32_t crc, uint32_t expectedCrc) {
  return (received == expectedSize) && (crc == expectedCrc);
}

inline CtrlCmd parse_ctrl_cmd(std::string_view cmd) {
  if (cmd == "hello") return CtrlCmd::HELLO;
  if (cmd == "get") return CtrlCmd::GET;
  if (cmd == "ack") return CtrlCmd::ACK;
  if (cmd == "del") return CtrlCmd::DEL;
  if (cmd == "clear_dirty") return CtrlCmd::CLEAR_DIRTY;
  if (cmd == "put_begin") return CtrlCmd::PUT_BEGIN;
  if (cmd == "put_end") return CtrlCmd::PUT_END;
  if (cmd == "status") return CtrlCmd::STATUS;
  if (cmd == "done") return CtrlCmd::DONE;
  return CtrlCmd::UNKNOWN;
}

}  // namespace inkbrain::ble
