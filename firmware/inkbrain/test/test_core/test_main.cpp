#include <unity.h>

#include <string>
#include <vector>

#include "inkbrain_core.h"
#include "core/ble_protocol.h"

void test_paths_canonical() {
  TEST_ASSERT_EQUAL_STRING("/inkbrain", inkbrain::paths::kNotesDir);
  TEST_ASSERT_EQUAL_STRING("/vault", inkbrain::paths::kVaultRoot);
  TEST_ASSERT_EQUAL_STRING("/vault/.dirty.txt", inkbrain::paths::kDirtyListPath);
  TEST_ASSERT_EQUAL_STRING("/config/inkbrain.json", inkbrain::paths::kConfigPath);
}

void test_wav_header_standard_pcm() {
  auto h = inkbrain::make_wav_header(32000, 16000, 16, 1);
  TEST_ASSERT_EQUAL_UINT32(44, sizeof(h));
  TEST_ASSERT_EQUAL_UINT32(32036, h.chunkSize);
  TEST_ASSERT_EQUAL_UINT32(32000, h.subchunk2Size);
  TEST_ASSERT_EQUAL_UINT32(32000, h.byteRate);
  TEST_ASSERT_EQUAL_UINT16(2, h.blockAlign);
}

void test_url_encode_and_utf8() {
  TEST_ASSERT_EQUAL_STRING("01_VoiceNotes/Note%201.md",
                           inkbrain::url_encode_std("01_VoiceNotes/Note 1.md").c_str());
  const char* s = "A\xC3\xA0\xE2\x82\xAC";  // A, à, €
  const char* p = s;
  const char* end = s + 6;
  TEST_ASSERT_EQUAL_UINT32('A', inkbrain::decode_utf8_next(p, end));
  TEST_ASSERT_EQUAL_UINT32(0x00E0, inkbrain::decode_utf8_next(p, end));
  TEST_ASSERT_EQUAL_UINT32(0x20AC, inkbrain::decode_utf8_next(p, end));
  TEST_ASSERT_EQUAL_UINT32(0, inkbrain::decode_utf8_next(p, end));
}

void test_markdown_checkbox_toggle_variants() {
  std::string a = "- [ ] Comprare latte";
  TEST_ASSERT_TRUE(inkbrain::toggle_markdown_checkbox(a));
  TEST_ASSERT_EQUAL_STRING("- [x] Comprare latte", a.c_str());
  TEST_ASSERT_TRUE(inkbrain::toggle_markdown_checkbox(a));
  TEST_ASSERT_EQUAL_STRING("- [ ] Comprare latte", a.c_str());

  std::string b = "  * [X] Indented done";
  TEST_ASSERT_TRUE(inkbrain::toggle_markdown_checkbox(b));
  TEST_ASSERT_EQUAL_STRING("  * [ ] Indented done", b.c_str());

  std::string c = "- Plain bullet";
  TEST_ASSERT_FALSE(inkbrain::toggle_markdown_checkbox(c));
}

void test_markdown_clean_and_frontmatter() {
  TEST_ASSERT_EQUAL_STRING("Call [Marco] now",
                           inkbrain::clean_inline_md_std("Call **[[Marco]]** __now__").c_str());
  TEST_ASSERT_EQUAL_STRING("Chiamare commercialista (oggi)",
                           inkbrain::clean_inline_md_std("Chiamare commercialista (oggi) [#42]").c_str());
  TEST_ASSERT_EQUAL_STRING("Nota pulita",
                           inkbrain::clean_inline_md_std("Nota pulita <!-- vik:42 -->").c_str());

  std::vector<std::string> withFm = {"---", "title: Test", "---", "# Heading", "Body"};
  TEST_ASSERT_EQUAL_UINT32(3, inkbrain::skip_yaml_frontmatter(withFm));

  std::vector<std::string> unclosedFm = {"---", "title: Test", "# Heading"};
  TEST_ASSERT_EQUAL_UINT32(0, inkbrain::skip_yaml_frontmatter(unclosedFm));

  std::vector<std::string> noFm = {"# Heading", "Body"};
  TEST_ASSERT_EQUAL_UINT32(0, inkbrain::skip_yaml_frontmatter(noFm));
}

void test_speaker_cand_id_extraction() {
  TEST_ASSERT_EQUAL_STRING(
      "Cand_02",
      inkbrain::extract_speaker_cand_id("- [ ] Assign speaker (`Cand_02`)").c_str());
  TEST_ASSERT_EQUAL_STRING("", inkbrain::extract_speaker_cand_id("- [ ] Normal task").c_str());
}

void test_agenda_preview_parsing() {
  std::vector<std::string> lines = {
      "---",
      "date: 2026-12-04",
      "---",
      "# Agenda Oggi",
      "",
      "- 09:30 - Standup **Team**",
      "- [ ] Comprare [[pane]]",
      "- [X] Inviare report",
      "* 14:00: Call cliente",
      "- Nota libera",
      "- Sesto elemento ignorato",
  };
  auto items = inkbrain::parse_agenda_preview(lines, 5);
  TEST_ASSERT_EQUAL_UINT32(5, items.size());

  TEST_ASSERT_FALSE(items[0].isTask);
  TEST_ASSERT_EQUAL_STRING("09:30", items[0].timeStr.c_str());
  TEST_ASSERT_EQUAL_STRING("Standup Team", items[0].text.c_str());

  TEST_ASSERT_TRUE(items[1].isTask);
  TEST_ASSERT_FALSE(items[1].checked);
  TEST_ASSERT_EQUAL_STRING("Comprare [pane]", items[1].text.c_str());

  TEST_ASSERT_TRUE(items[2].isTask);
  TEST_ASSERT_TRUE(items[2].checked);
  TEST_ASSERT_EQUAL_STRING("Inviare report", items[2].text.c_str());

  TEST_ASSERT_FALSE(items[3].isTask);
  TEST_ASSERT_EQUAL_STRING("14:00", items[3].timeStr.c_str());
  TEST_ASSERT_EQUAL_STRING("Call cliente", items[3].text.c_str());

  TEST_ASSERT_FALSE(items[4].isTask);
  TEST_ASSERT_EQUAL_STRING("", items[4].timeStr.c_str());
  TEST_ASSERT_EQUAL_STRING("Nota libera", items[4].text.c_str());
}

void test_vault_path_helpers() {
  TEST_ASSERT_EQUAL_STRING("04_Daily/2026.md",
                           inkbrain::strip_vault_prefix("/vault/04_Daily/2026.md").c_str());
  TEST_ASSERT_EQUAL_STRING("/Notes", inkbrain::vault_display_dir_label("/vault").c_str());
  TEST_ASSERT_EQUAL_STRING("/00_Risposte",
                           inkbrain::vault_display_dir_label("/vault/00_Risposte").c_str());
  TEST_ASSERT_TRUE(inkbrain::is_newest_first_vault_dir("/vault/01_VoiceNotes"));
  TEST_ASSERT_FALSE(inkbrain::is_newest_first_vault_dir("/vault/02_Projects"));
}

void test_reminders_evaluation_and_wakeup() {
  const int64_t now = 100000;
  std::vector<inkbrain::ReminderRecord> rems = {
      {"old", "Expired", now - 4000, 30},       // eventTs + 3600 < now -> expired
      {"dis", "Dismissed", now + 600, 60},      // dismissed -> skipped
      {"act", "Active Now", now + 600, 30},     // trigTs = now - 1200 <= now -> active
      {"fut2", "Later", now + 10000, 60},       // trigTs = now + 6400
      {"fut1", "Sooner", now + 5000, 60},       // trigTs = now + 1400 (earliest future)
  };
  std::vector<std::string> dismissed = {"dis"};

  auto res = inkbrain::evaluate_reminders(rems, dismissed, now, 2);
  TEST_ASSERT_EQUAL_UINT32(2, res.active.size());
  TEST_ASSERT_TRUE(res.active[0].isReplies);
  TEST_ASSERT_EQUAL_STRING("2 Replies to read", res.active[0].text.c_str());
  TEST_ASSERT_FALSE(res.active[1].isReplies);
  TEST_ASSERT_EQUAL_STRING("act", res.active[1].id.c_str());
  TEST_ASSERT_EQUAL_STRING("Active Now", res.active[1].text.c_str());
  TEST_ASSERT_EQUAL_INT64(now + 1400, res.nextTriggerTs);

  TEST_ASSERT_EQUAL_UINT64(1400, inkbrain::compute_reminder_wakeup_sec(now, res.nextTriggerTs));
  TEST_ASSERT_EQUAL_UINT64(10, inkbrain::compute_reminder_wakeup_sec(now, now + 3));
  TEST_ASSERT_EQUAL_UINT64(0, inkbrain::compute_reminder_wakeup_sec(now, now - 5));
  TEST_ASSERT_EQUAL_INT(1, inkbrain::clamp_notif_index(5, 2));
  TEST_ASSERT_EQUAL_INT(0, inkbrain::clamp_notif_index(1, 0));
}

void test_dismissed_ids_dedup_and_cap() {
  std::vector<std::string> ids;
  TEST_ASSERT_FALSE(inkbrain::add_dismissed_id(ids, "", 3));
  TEST_ASSERT_TRUE(inkbrain::add_dismissed_id(ids, "a", 3));
  TEST_ASSERT_FALSE(inkbrain::add_dismissed_id(ids, "a", 3));
  TEST_ASSERT_TRUE(inkbrain::add_dismissed_id(ids, "b", 3));
  TEST_ASSERT_TRUE(inkbrain::add_dismissed_id(ids, "c", 3));
  TEST_ASSERT_TRUE(inkbrain::add_dismissed_id(ids, "d", 3));
  TEST_ASSERT_EQUAL_UINT32(3, ids.size());
  TEST_ASSERT_EQUAL_STRING("b", ids[0].c_str());
  TEST_ASSERT_EQUAL_STRING("d", ids[2].c_str());
}

void test_sync_safety_and_ota_state() {
  TEST_ASSERT_EQUAL_STRING("https://ink.example.com",
                           inkbrain::strip_trailing_slashes("https://ink.example.com///").c_str());
  TEST_ASSERT_TRUE(inkbrain::is_safe_vault_rel_path("04_Daily/2026-12-04.md"));
  TEST_ASSERT_FALSE(inkbrain::is_safe_vault_rel_path("/etc/passwd"));
  TEST_ASSERT_FALSE(inkbrain::is_safe_vault_rel_path("../secret.md"));
  TEST_ASSERT_FALSE(inkbrain::is_safe_vault_rel_path("a/../b.md"));
  TEST_ASSERT_FALSE(inkbrain::is_safe_vault_rel_path("a\\b.md"));

  std::vector<std::string> dirty;
  TEST_ASSERT_TRUE(inkbrain::append_unique_dirty_path(dirty, "a.md"));
  TEST_ASSERT_FALSE(inkbrain::append_unique_dirty_path(dirty, "a.md"));
  TEST_ASSERT_EQUAL_UINT32(1, dirty.size());

  TEST_ASSERT_EQUAL(inkbrain::SlotUpdateState::UNKNOWN,
                    inkbrain::evaluate_slot_update("?", "v2.0.0"));
  TEST_ASSERT_EQUAL(inkbrain::SlotUpdateState::UP_TO_DATE,
                    inkbrain::evaluate_slot_update("v2.0.0", "v2.0.0"));
  TEST_ASSERT_EQUAL(inkbrain::SlotUpdateState::UPDATE_AVAILABLE,
                    inkbrain::evaluate_slot_update("v2.1.0", "v2.0.0"));
}


void test_power_button_fsm_zero_and_rollover() {
  inkbrain::PowerButtonFsm fsm;
  // Release at t=0 must NOT be confused with IDLE!
  TEST_ASSERT_EQUAL(inkbrain::PowerButtonAction::NONE, fsm.onRelease(0));
  TEST_ASSERT_EQUAL(inkbrain::PowerButtonState::AWAITING_DOUBLE_CLICK, fsm.state);
  TEST_ASSERT_EQUAL(inkbrain::PowerButtonAction::NONE, fsm.tick(650));
  TEST_ASSERT_EQUAL(inkbrain::PowerButtonAction::ENTER_SLEEP, fsm.tick(651));
  TEST_ASSERT_EQUAL(inkbrain::PowerButtonState::IDLE, fsm.state);

  // Double click across uint32_t rollover
  TEST_ASSERT_EQUAL(inkbrain::PowerButtonAction::NONE, fsm.onRelease(0xFFFFFF00u));
  TEST_ASSERT_EQUAL(inkbrain::PowerButtonAction::POWER_OFF, fsm.onRelease(0x00000050u));
  TEST_ASSERT_EQUAL(inkbrain::PowerButtonState::IDLE, fsm.state);
}

void test_orientation_hysteresis_fsm() {
  inkbrain::OrientationFsm fsm;
  TEST_ASSERT_FALSE(fsm.isInverted());
  TEST_ASSERT_FALSE(fsm.update(0.30f));   // deadband
  TEST_ASSERT_TRUE(fsm.update(0.70f));    // flips to inverted
  TEST_ASSERT_TRUE(fsm.isInverted());
  TEST_ASSERT_FALSE(fsm.update(0.10f));   // stays inverted in deadband
  TEST_ASSERT_FALSE(fsm.update(-0.50f));  // stays inverted in deadband
  TEST_ASSERT_TRUE(fsm.update(-0.70f));   // flips back to normal
  TEST_ASSERT_FALSE(fsm.isInverted());
}

void test_md_paginator_invariants() {
  inkbrain::MdPaginator pg;
  TEST_ASSERT_TRUE(pg.isFirstPage());
  TEST_ASSERT_EQUAL_UINT32(0, pg.currentStartLine());
  TEST_ASSERT_FALSE(pg.stepPrev());

  pg.nextPageStart = 12;
  TEST_ASSERT_TRUE(pg.stepNext(30));
  TEST_ASSERT_FALSE(pg.isFirstPage());
  TEST_ASSERT_EQUAL_UINT32(12, pg.currentStartLine());

  pg.nextPageStart = 25;
  TEST_ASSERT_TRUE(pg.stepNext(30));
  TEST_ASSERT_EQUAL_UINT32(25, pg.currentStartLine());

  pg.reflowAtCurrentLine();
  TEST_ASSERT_EQUAL_UINT32(25, pg.currentStartLine());
  TEST_ASSERT_TRUE(pg.stepPrev());
  TEST_ASSERT_EQUAL_UINT32(0, pg.currentStartLine());
  TEST_ASSERT_TRUE(pg.isFirstPage());
}

void test_atomic_recovery_all_8_states() {
  using A = inkbrain::AtomicRecoveryAction;
  TEST_ASSERT_EQUAL(A::NONE, inkbrain::decide_atomic_recovery(false, false, false));
  TEST_ASSERT_EQUAL(A::NONE, inkbrain::decide_atomic_recovery(true, false, false));
  TEST_ASSERT_EQUAL(A::REMOVE_TMP, inkbrain::decide_atomic_recovery(false, true, false));
  TEST_ASSERT_EQUAL(A::REMOVE_TMP, inkbrain::decide_atomic_recovery(true, true, false));
  TEST_ASSERT_EQUAL(A::RESTORE_BAK, inkbrain::decide_atomic_recovery(false, false, true));
  TEST_ASSERT_EQUAL(A::PROMOTE_TMP_AND_REMOVE_BAK, inkbrain::decide_atomic_recovery(false, true, true));
  TEST_ASSERT_EQUAL(A::REMOVE_BAK, inkbrain::decide_atomic_recovery(true, false, true));
  TEST_ASSERT_EQUAL(A::REMOVE_BAK_AND_TMP, inkbrain::decide_atomic_recovery(true, true, true));
}

void test_keyboard_mode_shift_fsm() {
  auto mode = inkbrain::KbMode::LETTERS;
  auto shift = inkbrain::ShiftState::OFF;

  inkbrain::kb_press_shift(mode, shift);
  TEST_ASSERT_EQUAL(inkbrain::ShiftState::ONESHOT, shift);
  TEST_ASSERT_TRUE(inkbrain::kb_on_char_committed(mode, shift));
  TEST_ASSERT_EQUAL(inkbrain::ShiftState::OFF, shift);

  // Entering SYMBOLS clears shift (no hidden SYMBOLS+LOCK state)
  inkbrain::kb_press_shift(mode, shift);
  inkbrain::kb_press_shift(mode, shift);
  TEST_ASSERT_EQUAL(inkbrain::ShiftState::LOCK, shift);
  inkbrain::kb_toggle_mode(mode, shift);
  TEST_ASSERT_EQUAL(inkbrain::KbMode::SYMBOLS, mode);
  TEST_ASSERT_EQUAL(inkbrain::ShiftState::OFF, shift);

  // Pressing SHF from SYMBOLS cleanly transitions to LETTERS + ONESHOT
  inkbrain::kb_press_shift(mode, shift);
  TEST_ASSERT_EQUAL(inkbrain::KbMode::LETTERS, mode);
  TEST_ASSERT_EQUAL(inkbrain::ShiftState::ONESHOT, shift);
}

void test_slider_gesture_fsm() {
  inkbrain::SliderGestureFsm sl;
  TEST_ASSERT_FALSE(sl.isDragging());
  TEST_ASSERT_FALSE(sl.update(50));
  sl.begin(50);
  TEST_ASSERT_TRUE(sl.isDragging());
  TEST_ASSERT_FALSE(sl.update(52));  // < 4% step
  TEST_ASSERT_TRUE(sl.update(54));   // >= 4% step
  TEST_ASSERT_EQUAL_UINT8(54, sl.lastPct);
  sl.begin(98);
  TEST_ASSERT_TRUE(sl.update(100));  // endpoint snap
  TEST_ASSERT_EQUAL_UINT8(100, sl.lastPct);
  sl.reset();
  TEST_ASSERT_FALSE(sl.isDragging());
}

void test_ble_session_fsm() {
  using S = inkbrain::BleSessionState;
  S st = S::ADVERTISING;
  TEST_ASSERT_TRUE(inkbrain::ble_allows_unpair(st));
  TEST_ASSERT_TRUE(inkbrain::ble_uses_adv_timeout(st));

  // Connect before encryption -> CONNECTED_UNENCRYPTED (unpair & adv timeout disabled!)
  st = inkbrain::ble_advance_link_state(st, true, false, false);
  TEST_ASSERT_EQUAL(S::CONNECTED_UNENCRYPTED, st);
  TEST_ASSERT_FALSE(inkbrain::ble_allows_unpair(st));
  TEST_ASSERT_FALSE(inkbrain::ble_uses_adv_timeout(st));

  // Complete encryption + auth -> CONNECTED_WAIT_HELLO
  st = inkbrain::ble_advance_link_state(st, true, true, true);
  TEST_ASSERT_EQUAL(S::CONNECTED_WAIT_HELLO, st);

  // Already AUTHENTICATED stays AUTHENTICATED
  st = S::AUTHENTICATED;
  TEST_ASSERT_EQUAL(S::AUTHENTICATED, inkbrain::ble_advance_link_state(st, true, true, true));
}

void test_utf8_rejects_overlong_and_surrogates() {
  // Overlong 2-byte encoding of '/' (0xC0 0xAF)
  const char overlong2[] = {static_cast<char>(0xC0), static_cast<char>(0xAF)};
  const char* p = overlong2;
  TEST_ASSERT_EQUAL_UINT32('?', inkbrain::decode_utf8_next(p, overlong2 + 2));

  // UTF-16 surrogate U+D800 (0xED 0xA0 0x80)
  const char surrogate[] = {static_cast<char>(0xED), static_cast<char>(0xA0), static_cast<char>(0x80)};
  p = surrogate;
  TEST_ASSERT_EQUAL_UINT32('?', inkbrain::decode_utf8_next(p, surrogate + 3));

  // Out-of-range > U+10FFFF (0xF4 0x90 0x80 0x80)
  const char tooHigh[] = {static_cast<char>(0xF4), static_cast<char>(0x90), static_cast<char>(0x80), static_cast<char>(0x80)};
  p = tooHigh;
  TEST_ASSERT_EQUAL_UINT32('?', inkbrain::decode_utf8_next(p, tooHigh + 4));

  // Valid 2-byte é (U+00E9)
  const char valid[] = {static_cast<char>(0xC3), static_cast<char>(0xA9)};
  p = valid;
  TEST_ASSERT_EQUAL_UINT32(0x00E9, inkbrain::decode_utf8_next(p, valid + 2));
}


void test_ble_protocol_crc32_and_framing() {
  const char* msg = "123456789";
  uint32_t crc = inkbrain::ble::crc32_update(0, reinterpret_cast<const uint8_t*>(msg), 9);
  TEST_ASSERT_EQUAL_HEX32(0xCBF43926u, crc);

  // Incremental CRC32 must match single-shot
  uint32_t inc = inkbrain::ble::crc32_update(0, reinterpret_cast<const uint8_t*>(msg), 4);
  inc = inkbrain::ble::crc32_update(inc, reinterpret_cast<const uint8_t*>(msg + 4), 5);
  TEST_ASSERT_EQUAL_HEX32(crc, inc);

  // Packet encode / decode round-trip
  uint8_t pkt[16] = {};
  inkbrain::ble::encode_data_header(pkt, 0x1234u, 5u);
  for (int i = 0; i < 5; ++i) pkt[4 + i] = static_cast<uint8_t>('A' + i);

  inkbrain::ble::DataPacketHeader hdr{};
  const uint8_t* payload = nullptr;
  TEST_ASSERT_TRUE(inkbrain::ble::decode_data_packet(pkt, 9, hdr, payload));
  TEST_ASSERT_EQUAL_UINT16(0x1234u, hdr.seq);
  TEST_ASSERT_EQUAL_UINT16(5u, hdr.len);
  TEST_ASSERT_EQUAL_PTR(pkt + 4, payload);

  // Truncated packet / length overflow must fail
  TEST_ASSERT_FALSE(inkbrain::ble::decode_data_packet(pkt, 3, hdr, payload));
  TEST_ASSERT_FALSE(inkbrain::ble::decode_data_packet(pkt, 8, hdr, payload));
}

void test_ble_protocol_handshake_paths_and_window() {
  TEST_ASSERT_EQUAL_UINT16(16, inkbrain::ble::calc_tx_max_payload(11));
  TEST_ASSERT_EQUAL_UINT16(16, inkbrain::ble::calc_tx_max_payload(23));
  TEST_ASSERT_EQUAL_UINT16(480, inkbrain::ble::calc_tx_max_payload(517));
  TEST_ASSERT_EQUAL_UINT16(240, inkbrain::ble::calc_tx_max_payload(247));

  TEST_ASSERT_TRUE(inkbrain::ble::is_safe_subpath("/vault/note.md", "/vault"));
  TEST_ASSERT_FALSE(inkbrain::ble::is_safe_subpath("/vault", "/vault"));
  TEST_ASSERT_FALSE(inkbrain::ble::is_safe_subpath("/vault/../etc/passwd", "/vault"));
  TEST_ASSERT_FALSE(inkbrain::ble::is_safe_subpath("/other/note.md", "/vault"));

  TEST_ASSERT_TRUE(inkbrain::ble::verify_hello_api_key("", "anything"));
  TEST_ASSERT_TRUE(inkbrain::ble::verify_hello_api_key("secret", "secret"));
  TEST_ASSERT_FALSE(inkbrain::ble::verify_hello_api_key("secret", "wrong"));

  TEST_ASSERT_FALSE(inkbrain::ble::should_send_put_ack(15, 100, 200));
  TEST_ASSERT_TRUE(inkbrain::ble::should_send_put_ack(16, 100, 200));
  TEST_ASSERT_TRUE(inkbrain::ble::should_send_put_ack(1, 200, 200));

  TEST_ASSERT_TRUE(inkbrain::ble::should_wait_tx_ack(16, 100, 200));
  TEST_ASSERT_FALSE(inkbrain::ble::should_wait_tx_ack(16, 200, 200));
  TEST_ASSERT_FALSE(inkbrain::ble::should_wait_tx_ack(15, 100, 200));

  TEST_ASSERT_TRUE(inkbrain::ble::verify_put_complete(100, 100, 0x1234u, 0x1234u));
  TEST_ASSERT_FALSE(inkbrain::ble::verify_put_complete(99, 100, 0x1234u, 0x1234u));
  TEST_ASSERT_FALSE(inkbrain::ble::verify_put_complete(100, 100, 0x1234u, 0x9999u));

  TEST_ASSERT_EQUAL(inkbrain::ble::CtrlCmd::HELLO, inkbrain::ble::parse_ctrl_cmd("hello"));
  TEST_ASSERT_EQUAL(inkbrain::ble::CtrlCmd::PUT_BEGIN, inkbrain::ble::parse_ctrl_cmd("put_begin"));
  TEST_ASSERT_EQUAL(inkbrain::ble::CtrlCmd::DONE, inkbrain::ble::parse_ctrl_cmd("done"));
  TEST_ASSERT_EQUAL(inkbrain::ble::CtrlCmd::UNKNOWN, inkbrain::ble::parse_ctrl_cmd("bogus"));
}

void test_power_button_startup_guard() {
  inkbrain::PowerButtonFsm fsm;
  fsm.armStartupGuard(1000, 600);
  TEST_ASSERT_EQUAL(inkbrain::PowerButtonAction::NONE, fsm.onRelease(1200));
  TEST_ASSERT_EQUAL(inkbrain::PowerButtonAction::NONE, fsm.tick(1599));
  TEST_ASSERT_EQUAL(inkbrain::PowerButtonAction::NONE, fsm.tick(2500));
  // After guard expires, normal single-click sleep works
  TEST_ASSERT_EQUAL(inkbrain::PowerButtonAction::NONE, fsm.onRelease(1600));
  TEST_ASSERT_EQUAL(inkbrain::PowerButtonAction::ENTER_SLEEP, fsm.tick(2500));
}


void test_hid_it_keymap_letters_digits_and_symbols() {
  using namespace inkbrain;
  auto a = hid_map_char_it('a');
  TEST_ASSERT_EQUAL_UINT8(kHidModNone, a.mod);
  TEST_ASSERT_EQUAL_UINT8(0x04, a.key);

  auto Z = hid_map_char_it('Z');
  TEST_ASSERT_EQUAL_UINT8(kHidModLShift, Z.mod);
  TEST_ASSERT_EQUAL_UINT8(0x1D, Z.key);

  auto zero = hid_map_char_it('0');
  TEST_ASSERT_EQUAL_UINT8(kHidModNone, zero.mod);
  TEST_ASSERT_EQUAL_UINT8(0x27, zero.key);

  auto at = hid_map_char_it('@');
  TEST_ASSERT_EQUAL_UINT8(kHidModRAlt, at.mod);
  TEST_ASSERT_EQUAL_UINT8(0x33, at.key);

  auto hash = hid_map_char_it('#');
  TEST_ASSERT_EQUAL_UINT8(kHidModRAlt, hash.mod);
  TEST_ASSERT_EQUAL_UINT8(0x34, hash.key);

  auto lbrace = hid_map_char_it('{');
  TEST_ASSERT_EQUAL_UINT8(kHidModRAlt | kHidModLShift, lbrace.mod);
  TEST_ASSERT_EQUAL_UINT8(0x2F, lbrace.key);

  auto dash = hid_map_char_it('-');
  TEST_ASSERT_EQUAL_UINT8(kHidModNone, dash.mod);
  TEST_ASSERT_EQUAL_UINT8(0x38, dash.key);

  auto slash = hid_map_char_it('/');
  TEST_ASSERT_EQUAL_UINT8(kHidModLShift, slash.mod);
  TEST_ASSERT_EQUAL_UINT8(0x24, slash.key);

  auto lt = hid_map_char_it('<');
  TEST_ASSERT_EQUAL_UINT8(kHidModNone, lt.mod);
  TEST_ASSERT_EQUAL_UINT8(0x64, lt.key);

  auto bslash = hid_map_char_it('\\');
  TEST_ASSERT_EQUAL_UINT8(kHidModNone, bslash.mod);
  TEST_ASSERT_EQUAL_UINT8(0x35, bslash.key);

  const char* syms = "!@#$%^&*()-/:;\"$&@~|.,?!'[]{}_+=\\<>`";
  for (const char* p = syms; *p; ++p) {
    TEST_ASSERT_TRUE(hid_map_char_it(*p).valid());
  }
}

void test_hid_touchpad_tap_move_drag_longpress_and_scroll() {
  using namespace inkbrain;
  TouchpadFsm pad;
  constexpr int kStripX = 436;

  auto o1 = pad.update(1, 100, 150, 0, 0, kStripX, 1000);
  TEST_ASSERT_FALSE(o1.leftClick);
  auto o2 = pad.update(1, 103, 152, 0, 0, kStripX, 1050);
  TEST_ASSERT_EQUAL_INT8(0, o2.dx);
  auto o3 = pad.update(0, 0, 0, 0, 0, kStripX, 1100);
  TEST_ASSERT_TRUE(o3.leftClick);
  TEST_ASSERT_FALSE(o3.rightClick);

  auto d1 = pad.update(1, 105, 155, 0, 0, kStripX, 1250);
  TEST_ASSERT_TRUE(d1.leftDown);
  auto d2 = pad.update(1, 130, 175, 0, 0, kStripX, 1280);
  TEST_ASSERT_TRUE(d2.leftDown);
  TEST_ASSERT_TRUE(d2.dx > 25);
  TEST_ASSERT_TRUE(d2.dy > 20);
  auto d3 = pad.update(0, 0, 0, 0, 0, kStripX, 1350);
  TEST_ASSERT_FALSE(d3.leftDown);
  TEST_ASSERT_FALSE(d3.leftClick);

  pad.update(1, 200, 200, 0, 0, kStripX, 2000);
  auto lp = pad.update(1, 201, 201, 0, 0, kStripX, 2500);
  TEST_ASSERT_TRUE(lp.rightClick);
  auto lpRel = pad.update(0, 0, 0, 0, 0, kStripX, 2600);
  TEST_ASSERT_FALSE(lpRel.leftClick);

  pad.update(1, 455, 200, 0, 0, kStripX, 3000);
  auto sc1 = pad.update(1, 455, 150, 0, 0, kStripX, 3050);
  TEST_ASSERT_EQUAL_INT8(-2, sc1.wheel);
  TEST_ASSERT_EQUAL_INT8(0, sc1.dx);
  pad.update(0, 0, 0, 0, 0, kStripX, 3100);

  pad.update(2, 100, 150, 160, 150, kStripX, 4000);
  auto tf = pad.update(0, 0, 0, 0, 0, kStripX, 4120);
  TEST_ASSERT_TRUE(tf.rightClick);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_paths_canonical);
  RUN_TEST(test_wav_header_standard_pcm);
  RUN_TEST(test_url_encode_and_utf8);
  RUN_TEST(test_markdown_checkbox_toggle_variants);
  RUN_TEST(test_markdown_clean_and_frontmatter);
  RUN_TEST(test_speaker_cand_id_extraction);
  RUN_TEST(test_agenda_preview_parsing);
  RUN_TEST(test_vault_path_helpers);
  RUN_TEST(test_reminders_evaluation_and_wakeup);
  RUN_TEST(test_dismissed_ids_dedup_and_cap);
  RUN_TEST(test_sync_safety_and_ota_state);
  RUN_TEST(test_power_button_fsm_zero_and_rollover);
  RUN_TEST(test_power_button_startup_guard);
  RUN_TEST(test_orientation_hysteresis_fsm);
  RUN_TEST(test_md_paginator_invariants);
  RUN_TEST(test_atomic_recovery_all_8_states);
  RUN_TEST(test_keyboard_mode_shift_fsm);
  RUN_TEST(test_slider_gesture_fsm);
  RUN_TEST(test_ble_session_fsm);
  RUN_TEST(test_utf8_rejects_overlong_and_surrogates);
  RUN_TEST(test_ble_protocol_crc32_and_framing);
  RUN_TEST(test_ble_protocol_handshake_paths_and_window);
  RUN_TEST(test_hid_it_keymap_letters_digits_and_symbols);
  RUN_TEST(test_hid_touchpad_tap_move_drag_longpress_and_scroll);
  return UNITY_END();
}
