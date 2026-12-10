#include "ble_sync.h"

#include <ArduinoJson.h>
#include <string>
#include <vector>

#include "ble_link.h"
#include "core/ble_protocol.h"
#include "core/fsm_core.h"
#include "radio_power_guard.h"

namespace {

using namespace inkbrain::ble;

String build_state_json(BleSyncMode mode, const String& askPath, const BleSyncHooks& hooks) {
  auto& sd = SDCardManager::getInstance();
  JsonDocument doc;
  doc["mode"] = (mode == BleSyncMode::ASK) ? "ask" : "full";
  doc["ask_path"] = askPath;

  JsonArray recs = doc["recordings"].to<JsonArray>();
  JsonArray asks = doc["asks"].to<JsonArray>();
  JsonArray edits = doc["edits"].to<JsonArray>();
  JsonArray vpass = doc["vpass"].to<JsonArray>();

  FsFile dir = sd.open(hooks.notesDir, O_RDONLY);
  if (dir && dir.isDir()) {
    FsFile e;
    char nameBuf[128];
    while (e.openNext(&dir, O_RDONLY)) {
      e.getName(nameBuf, sizeof(nameBuf));
      String n = nameBuf;
      String full = n.startsWith("/") ? n : String(hooks.notesDir) + "/" + n;
      if (!e.isDir()) {
        if ((n.endsWith(".wav") || n.endsWith(".WAV")) && full != askPath) {
          if (n.startsWith("ASK_")) {
            JsonObject o = asks.add<JsonObject>();
            o["path"] = full;
            o["name"] = n;
            o["size"] = static_cast<uint32_t>(e.fileSize());
          } else {
            JsonObject o = recs.add<JsonObject>();
            o["path"] = full;
            o["name"] = n;
            o["size"] = static_cast<uint32_t>(e.fileSize());
            String marksPath = full + ".marks";
            String marks;
            if (sd.exists(marksPath.c_str()) && hooks.readSdLine) {
              FsFile mf = sd.open(marksPath.c_str(), O_RDONLY);
              if (mf) {
                hooks.readSdLine(mf, marks);
                marks.trim();
                mf.close();
              }
            }
            o["highlights"] = marks;
          }
        } else if ((n.startsWith("EDIT_") || n.startsWith("VPASS_")) && n.endsWith(".json")) {
          if (n.startsWith("EDIT_")) edits.add(full);
          else vpass.add(full);
        }
      }
      e.close();
    }
    dir.close();
  }

  JsonArray dirty = doc["dirty"].to<JsonArray>();
  if (sd.exists(hooks.dirtyListPath) && hooks.readSdLine) {
    FsFile df = sd.open(hooks.dirtyListPath, O_RDONLY);
    if (df) {
      String rel;
      while (hooks.readSdLine(df, rel)) {
        rel.trim();
        if (!rel.isEmpty()) dirty.add(rel);
      }
      df.close();
    }
  }

  String out;
  serializeJson(doc, out);
  return out;
}

bool remove_dirty_entry(const String& targetRel, const BleSyncHooks& hooks) {
  auto& sd = SDCardManager::getInstance();
  if (!sd.exists(hooks.dirtyListPath) || !hooks.readSdLine || !hooks.atomicReplace) return true;
  FsFile df = sd.open(hooks.dirtyListPath, O_RDONLY);
  if (!df) return false;
  std::vector<String> kept;
  String rel;
  while (hooks.readSdLine(df, rel)) {
    rel.trim();
    if (!rel.isEmpty() && rel != targetRel) kept.push_back(rel);
  }
  df.close();
  if (kept.empty()) {
    sd.remove(hooks.dirtyListPath);
    return true;
  }
  String tmp = String(hooks.dirtyListPath) + ".tmp";
  FsFile wf = sd.open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
  if (!wf) return false;
  for (const auto& k : kept) wf.println(k);
  wf.sync();
  bool werr = wf.getWriteError() != 0;
  wf.close();
  if (werr) {
    sd.remove(tmp.c_str());
    return false;
  }
  return hooks.atomicReplace(hooks.dirtyListPath, tmp);
}

void ensure_parent_dirs(const String& filePath) {
  auto& sd = SDCardManager::getInstance();
  int pos = 1;
  while ((pos = filePath.indexOf('/', pos)) >= 0) {
    String sub = filePath.substring(0, pos);
    if (!sd.exists(sub.c_str())) sd.mkdir(sub.c_str());
    pos++;
  }
}

void set_rtc_from_epoch(Rtc* rtc, int64_t epochSec, int32_t tzOffsetSec) {
  if (!rtc || !rtc->present() || epochSec < 1700000000LL) return;
  time_t localTs = static_cast<time_t>(epochSec + tzOffsetSec);
  struct tm tmVal {};
  gmtime_r(&localTs, &tmVal);
  Rtc::DateTime dt;
  dt.year = static_cast<uint16_t>(tmVal.tm_year + 1900);
  dt.month = static_cast<uint8_t>(tmVal.tm_mon + 1);
  dt.day = static_cast<uint8_t>(tmVal.tm_mday);
  dt.hour = static_cast<uint8_t>(tmVal.tm_hour);
  dt.minute = static_cast<uint8_t>(tmVal.tm_min);
  dt.second = static_cast<uint8_t>(tmVal.tm_sec);
  dt.weekday = static_cast<uint8_t>(tmVal.tm_wday);
  rtc->set(dt);
}

struct TxContext {
  TxSource source = TxSource::NONE;
  String memBuf;
  size_t memOffset = 0;
  FsFile file;
  uint32_t totalSize = 0;
  uint32_t sentBytes = 0;
  uint32_t crc = 0;
  uint16_t seq = 0;
  uint16_t inWindow = 0;
};

struct RxContext {
  RxSink sink = RxSink::NONE;
  String targetPath;
  String tmpPath;
  String memBuf;
  FsFile file;
  uint32_t expectedSize = 0;
  uint32_t expectedCrc = 0;
  uint32_t received = 0;
  uint32_t crc = 0;
  uint16_t expectedSeq = 0;
  uint16_t inWindow = 0;
};

}  // namespace

void run_ble_sync(BleSyncMode mode, const String& askPath,
                  BleSyncResult& outRes, const BleSyncHooks& hooks) {
  outRes = BleSyncResult{};

  // Guarantee Wi-Fi is completely off before bringing up BLE on shared 2.4 GHz RF.
  inkbrain::WifiRadioGuard wifiOff(true);
  wifiOff.teardownNow();

  inkbrain::BleLink link;
  if (!link.begin()) {
    outRes.errorMsg = "BLE mutex failed";
    return;
  }

  auto sendCtrl = [&](const JsonDocument& doc) {
    std::string out;
    serializeJson(doc, out);
    link.sendCtrl(reinterpret_cast<const uint8_t*>(out.data()), out.size());
  };

  auto sendError = [&](const char* cmd, const char* err) {
    JsonDocument doc;
    doc["ok"] = false;
    doc["cmd"] = cmd;
    doc["err"] = err;
    sendCtrl(doc);
  };

  using SessionState = inkbrain::BleSessionState;
  SessionState sessionState = SessionState::ADVERTISING;
  TransferState transferState = TransferState::IDLE;
  TxContext tx;
  RxContext rx;

  auto resetTransfer = [&]() {
    if (tx.file) tx.file.close();
    tx = TxContext{};

    if (rx.file) rx.file.close();
    if (transferState == TransferState::RX_RECEIVING &&
        rx.sink == RxSink::SD_TMP_FILE && !rx.tmpPath.isEmpty()) {
      SDCardManager::getInstance().remove(rx.tmpPath.c_str());
    }
    rx = RxContext{};
    transferState = TransferState::IDLE;
  };

  auto finishWith = [&](BleSyncOutcome outcome, const String& err = "") {
    resetTransfer();
    outRes.outcome = outcome;
    if (!err.isEmpty()) outRes.errorMsg = err;
    outRes.bondedAfter = link.hasBonds();
  };

  auto dispatchPowerAction = [&](inkbrain::PowerButtonAction act) -> bool {
    if (act == inkbrain::PowerButtonAction::NONE) return false;
    finishWith(BleSyncOutcome::CANCELLED);
    if (act == inkbrain::PowerButtonAction::POWER_OFF) {
      if (hooks.powerOff) hooks.powerOff();
    } else {
      if (hooks.onDeepSleep) hooks.onDeepSleep();
      else if (hooks.powerOff) hooks.powerOff();
    }
    return true;
  };

  // Emit initial prompt deterministically before entering the event loop.
  if (link.hasBonds()) {
    if (hooks.onStatus) hooks.onStatus("BLE: waiting paired phone...\n(BtnA=Cancel | BtnB=Unpair)");
  } else {
    if (hooks.onStatus) hooks.onStatus("BLE: pairing mode...\nOpen InkBrain app on phone\n(BtnA=Cancel)");
  }

  uint32_t startMs = millis();
  uint32_t lastActivityMs = startMs;
  uint32_t lastStatusDrawMs = startMs;
  uint8_t txPkt[512];
  inkbrain::BleLinkSnapshot snap;

  while (true) {
    g_input.update();
    if (hooks.powerBtn) {
      if (g_input.wasReleased(InputManager::BTN_POWER)) {
        if (dispatchPowerAction(hooks.powerBtn->onRelease(millis()))) return;
      }
      if (dispatchPowerAction(hooks.powerBtn->tick(millis()))) return;
    } else if (g_input.wasReleased(InputManager::BTN_POWER)) {
      finishWith(BleSyncOutcome::CANCELLED);
      if (hooks.powerOff) hooks.powerOff();
      return;
    }

    if (g_input.wasReleased(InputManager::BTN_UP)) {
      finishWith(BleSyncOutcome::CANCELLED);
      return;
    }
    if (inkbrain::ble_allows_unpair(sessionState) &&
        g_input.wasReleased(InputManager::BTN_DOWN) &&
        link.hasBonds()) {
      link.deleteAllBonds();
      if (hooks.onStatus) hooks.onStatus("BLE unpaired! Ready to pair...\n(BtnA=Cancel)");
      startMs = millis();
      lastActivityMs = startMs;
      lastStatusDrawMs = startMs;
    }

    link.poll(snap);

    for (inkbrain::BleLinkEvent ev : snap.linkEvents) {
      switch (ev) {
        case inkbrain::BleLinkEvent::REJECT_STRANGER:
          link.disconnect(snap.connHandle);
          finishWith(BleSyncOutcome::ERROR, "Unknown phone rejected (BtnB to unpair)");
          return;
        case inkbrain::BleLinkEvent::AUTH_FAILED:
          link.disconnect(snap.connHandle);
          finishWith(BleSyncOutcome::ERROR, "BLE pairing/auth failed");
          return;
        case inkbrain::BleLinkEvent::SHOW_PASSKEY: {
          sessionState = SessionState::PAIRING_PIN;
          char pinMsg[96];
          snprintf(pinMsg, sizeof(pinMsg),
                   "BLE PAIRING PIN:\n\n   %03lu %03lu\n\nEnter on phone\n(BtnA=Cancel)",
                   static_cast<unsigned long>(snap.pendingPasskey / 1000u),
                   static_cast<unsigned long>(snap.pendingPasskey % 1000u));
          if (hooks.onStatus) hooks.onStatus(pinMsg);
          lastActivityMs = millis();
          lastStatusDrawMs = millis();
          break;
        }
        case inkbrain::BleLinkEvent::DISCONNECTED:
          finishWith(BleSyncOutcome::ERROR, "BLE disconnected");
          return;
      }
    }

    const SessionState nextSessionState = inkbrain::ble_advance_link_state(
        sessionState, snap.connected, snap.linkEncrypted, snap.linkAuthenticated);
    if (nextSessionState != sessionState) {
      sessionState = nextSessionState;
      lastActivityMs = millis();
      if (sessionState == SessionState::CONNECTED_WAIT_HELLO) {
        if (hooks.onStatus) hooks.onStatus("BLE paired & connected...\n(BtnA=Cancel)");
        lastStatusDrawMs = millis();
      }
    }

    uint32_t now = millis();
    if (inkbrain::ble_uses_adv_timeout(sessionState) && (now - startMs >= kAdvWaitTimeoutMs)) {
      finishWith(BleSyncOutcome::TIMED_OUT);
      return;
    }
    if (!inkbrain::ble_uses_adv_timeout(sessionState) && (now - lastActivityMs >= kIdleTimeoutMs)) {
      finishWith(BleSyncOutcome::TIMED_OUT, "BLE idle timeout");
      return;
    }

    // Process incoming DATA_RX packets (valid only in RX_RECEIVING)
    if (transferState == TransferState::RX_RECEIVING) {
      for (const auto& pkt : snap.dataRxBatch) {
        lastActivityMs = millis();
        DataPacketHeader hdr{};
        const uint8_t* payload = nullptr;
        if (!decode_data_packet(pkt.data(), pkt.size(), hdr, payload) ||
            hdr.seq != rx.expectedSeq) {
          continue;
        }

        if (rx.sink == RxSink::ASK_REPLY_MEM) {
          if (rx.memBuf.length() + hdr.len <= kMaxAskReplyBytes) {
            rx.memBuf.concat(reinterpret_cast<const char*>(payload), hdr.len);
          }
        } else if (rx.sink == RxSink::SD_TMP_FILE && rx.file && hdr.len > 0) {
          rx.file.write(payload, hdr.len);
        }
        rx.crc = crc32_update(rx.crc, payload, hdr.len);
        rx.received += hdr.len;
        rx.expectedSeq++;
        rx.inWindow++;

        if (should_send_put_ack(rx.inWindow, rx.received, rx.expectedSize)) {
          rx.inWindow = 0;
          JsonDocument ack;
          ack["ok"] = true;
          ack["cmd"] = "put_ack";
          ack["seq"] = static_cast<uint32_t>(rx.expectedSeq);
          sendCtrl(ack);
        }
      }
    }

    // Process incoming CTRL_RX JSON commands
    for (const auto& raw : snap.ctrlRxBatch) {
      lastActivityMs = millis();
      JsonDocument req;
      if (deserializeJson(req, raw) != DeserializationError::Ok) {
        sendError("parse", "invalid_json");
        continue;
      }
      const char* cmdStr = req["cmd"] | "";
      const CtrlCmd cmd = parse_ctrl_cmd(cmdStr);

      if (cmd == CtrlCmd::HELLO) {
        const char* key = req["key"] | "";
        if (!verify_hello_api_key(hooks.apiKey.c_str(), key)) {
          sendError("hello", "unauthorized");
          continue;
        }
        sessionState = SessionState::AUTHENTICATED;
        int64_t epoch = req["epoch"] | 0LL;
        int32_t tzOff = req["tz_off"] | 0;
        if (epoch > 0) set_rtc_from_epoch(hooks.rtc, epoch, tzOff);

        JsonDocument resp;
        resp["ok"] = true;
        resp["cmd"] = "hello";
        resp["mode"] = (mode == BleSyncMode::ASK) ? "ask" : "full";
        resp["ask_path"] = askPath;
        resp["mtu"] = static_cast<uint32_t>(snap.peerMtu);
        sendCtrl(resp);
        continue;
      }

      if (sessionState != SessionState::AUTHENTICATED) {
        sendError(cmdStr, "not_authenticated");
        continue;
      }

      switch (cmd) {
        case CtrlCmd::GET: {
          resetTransfer();
          String path = req["path"] | "";

          if (path == "@state.json") {
            tx.source = TxSource::MEMORY_BUF;
            tx.memBuf = build_state_json(mode, askPath, hooks);
            tx.totalSize = tx.memBuf.length();
            uint32_t fullCrc = crc32_update(
                0, reinterpret_cast<const uint8_t*>(tx.memBuf.c_str()), tx.totalSize);
            transferState = TransferState::TX_STREAMING;
            JsonDocument resp;
            resp["ok"] = true;
            resp["cmd"] = "get";
            resp["size"] = tx.totalSize;
            resp["crc"] = fullCrc;
            sendCtrl(resp);
          } else if (is_safe_subpath(path.c_str(), hooks.notesDir) ||
                     is_safe_subpath(path.c_str(), hooks.vaultRoot)) {
            tx.file = SDCardManager::getInstance().open(path.c_str(), O_RDONLY);
            if (!tx.file) {
              sendError("get", "open_failed");
              break;
            }
            tx.source = TxSource::SD_FILE;
            tx.totalSize = static_cast<uint32_t>(tx.file.fileSize());
            transferState = TransferState::TX_STREAMING;
            JsonDocument resp;
            resp["ok"] = true;
            resp["cmd"] = "get";
            resp["size"] = tx.totalSize;
            sendCtrl(resp);
          } else {
            sendError("get", "invalid_path");
          }
          break;
        }
        case CtrlCmd::ACK: {
          if (transferState != TransferState::TX_WAIT_ACK) {
            sendError("ack", "unexpected_ack");
            break;
          }
          transferState = TransferState::TX_STREAMING;
          break;
        }
        case CtrlCmd::DEL: {
          String path = req["path"] | "";
          if (!is_safe_subpath(path.c_str(), hooks.notesDir)) {
            sendError("del", "invalid_path");
            break;
          }
          auto& sd = SDCardManager::getInstance();
          sd.remove(path.c_str());
          if (path.endsWith(".wav") || path.endsWith(".WAV")) {
            String marks = path + ".marks";
            if (sd.exists(marks.c_str())) sd.remove(marks.c_str());
          }
          JsonDocument resp;
          resp["ok"] = true;
          resp["cmd"] = "del";
          sendCtrl(resp);
          break;
        }
        case CtrlCmd::CLEAR_DIRTY: {
          String rel = req["path"] | "";
          if (!remove_dirty_entry(rel, hooks)) {
            sendError("clear_dirty", "write_failed");
          } else {
            JsonDocument resp;
            resp["ok"] = true;
            resp["cmd"] = "clear_dirty";
            sendCtrl(resp);
          }
          break;
        }
        case CtrlCmd::PUT_BEGIN: {
          resetTransfer();
          String path = req["path"] | "";
          rx.expectedSize = req["size"] | 0u;
          rx.expectedCrc = req["crc"] | 0u;

          if (path == "@ask_reply.txt") {
            rx.sink = RxSink::ASK_REPLY_MEM;
            rx.targetPath = path;
            transferState = TransferState::RX_RECEIVING;
          } else if (is_safe_subpath(path.c_str(), hooks.vaultRoot)) {
            rx.targetPath = path;
            rx.tmpPath = path + ".tmp";
            ensure_parent_dirs(rx.tmpPath);
            rx.file = SDCardManager::getInstance().open(rx.tmpPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
            if (!rx.file) {
              rx.tmpPath = "";
              sendError("put_begin", "open_failed");
              break;
            }
            rx.sink = RxSink::SD_TMP_FILE;
            transferState = TransferState::RX_RECEIVING;
          } else {
            sendError("put_begin", "invalid_path");
            break;
          }
          JsonDocument resp;
          resp["ok"] = true;
          resp["cmd"] = "put_ready";
          sendCtrl(resp);
          break;
        }
        case CtrlCmd::PUT_END: {
          if (transferState != TransferState::RX_RECEIVING) {
            sendError("put_end", "no_active_put");
            break;
          }
          bool valid = verify_put_complete(rx.received, rx.expectedSize, rx.crc, rx.expectedCrc);
          if (rx.sink == RxSink::ASK_REPLY_MEM) {
            if (valid) outRes.askReply = rx.memBuf;
          } else if (rx.sink == RxSink::SD_TMP_FILE) {
            if (rx.file) {
              rx.file.sync();
              if (rx.file.getWriteError() != 0) valid = false;
              rx.file.close();
            }
            if (valid && hooks.atomicReplace) {
              if (!hooks.atomicReplace(rx.targetPath, rx.tmpPath)) valid = false;
            }
            if (!valid && !rx.tmpPath.isEmpty()) {
              SDCardManager::getInstance().remove(rx.tmpPath.c_str());
            }
            rx.tmpPath = "";
          }
          resetTransfer();
          if (!valid) {
            sendError("put_end", "crc_or_size_mismatch");
          } else {
            JsonDocument resp;
            resp["ok"] = true;
            resp["cmd"] = "put_done";
            sendCtrl(resp);
          }
          break;
        }
        case CtrlCmd::STATUS: {
          const char* msg = req["msg"] | "";
          if (strlen(msg) > 0 && (millis() - lastStatusDrawMs >= 1500)) {
            if (hooks.onStatus) hooks.onStatus(msg);
            lastStatusDrawMs = millis();
          }
          JsonDocument resp;
          resp["ok"] = true;
          resp["cmd"] = "status";
          sendCtrl(resp);
          break;
        }
        case CtrlCmd::DONE: {
          bool ok = req["ok"] | true;
          outRes.uploaded = req["uploaded"] | 0;
          outRes.failed = req["failed"] | 0;
          outRes.askUnreadInc = req["ask_unread_inc"] | 0;
          outRes.vaultOk = req["vault_ok"] | false;
          outRes.summary = req["summary"] | "";
          String inlineReply = req["reply"] | "";
          if (!inlineReply.isEmpty() && outRes.askReply.isEmpty()) {
            outRes.askReply = inlineReply;
          }
          JsonDocument resp;
          resp["ok"] = true;
          resp["cmd"] = "done";
          sendCtrl(resp);
          delay(80);
          finishWith(ok ? BleSyncOutcome::COMPLETED : BleSyncOutcome::ERROR);
          return;
        }
        case CtrlCmd::HELLO:
        case CtrlCmd::UNKNOWN:
        default:
          sendError(cmdStr, "unknown_cmd");
          break;
      }
    }

    // Stream DATA_TX chunks strictly in TX_STREAMING
    if (transferState == TransferState::TX_STREAMING) {
      uint16_t maxPayload = calc_tx_max_payload(snap.peerMtu);
      uint16_t burst = 0;
      while (transferState == TransferState::TX_STREAMING && burst < 4) {
        size_t avail = 0;
        if (tx.source == TxSource::MEMORY_BUF) {
          size_t rem = tx.totalSize - tx.memOffset;
          avail = min<size_t>(maxPayload, rem);
          if (avail > 0) {
            memcpy(txPkt + kDataHeaderBytes, tx.memBuf.c_str() + tx.memOffset, avail);
            tx.memOffset += avail;
          }
        } else if (tx.source == TxSource::SD_FILE && tx.file) {
          int n = tx.file.read(txPkt + kDataHeaderBytes, maxPayload);
          if (n > 0) avail = static_cast<size_t>(n);
        }

        if (avail > 0) {
          encode_data_header(txPkt, tx.seq, static_cast<uint16_t>(avail));
          tx.crc = crc32_update(tx.crc, txPkt + kDataHeaderBytes, avail);
          link.sendData(txPkt, kDataHeaderBytes + avail);
          tx.sentBytes += static_cast<uint32_t>(avail);
          tx.seq++;
          tx.inWindow++;
          lastActivityMs = millis();
          burst++;

          if (should_wait_tx_ack(tx.inWindow, tx.sentBytes, tx.totalSize)) {
            tx.inWindow = 0;
            transferState = TransferState::TX_WAIT_ACK;
          }
          delay(2);
        }

        if (tx.sentBytes >= tx.totalSize) {
          uint32_t sentBytes = tx.sentBytes;
          uint32_t finalCrc = tx.crc;
          resetTransfer();
          JsonDocument done;
          done["ok"] = true;
          done["cmd"] = "get_done";
          done["size"] = sentBytes;
          done["crc"] = finalCrc;
          sendCtrl(done);
          break;
        }
      }
    }

    delay(4);
  }
}
