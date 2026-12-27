// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// Host tests of src/core: the sync's header and its answer.
#include "test_common.h"

void test_protocol() {
    if (part()) { // protocol version 4's header after the files: the morning start with the next clock change, the leave, the battery log held; no other version
        std::vector<uint8_t> v = {0x01, 4, 0x80, 0x95, 0x44, 0x69, 0xF4, 0x01, 0, 0, 0, 0, 0, 0, // 2025-12-19, no place, no files
                                  1, 0xC2, 0x01, 0x3C, 0x00, 0xB7, 0x25, 0x90, 0xB9, 0x5E, 0x6A, 0x88, 0xFF, 0xF3, 0xCD, 0xAB, 4, 3, 2, 1}; // on, 07:30, +60 min, day 9655; a change, to -120 min
        // TST-header_morning_start: The phone's header, read byte by byte, gives the morning start with its time, offset and last day (that the X1 then keeps it is RUL-morning_start_in_flash, on the device). Verifies RUL-morning_start_from_phone, RUL-morning_start_content.
        EpoHeader h; CHECK(parseHeader(v.data(), v.size(), h) && h.version == 4 && h.morning.on && h.morning.minute == 450 && h.morning.offset == 60 && h.morning.lastDay == 9655);
        CHECK(v.size() == 14 + 20 && h.morning.changeAt == 0x6A5EB990u && h.morning.offsetAfter == -120);
        // TST-leave_bits_read: The header's leave is read with its nag-off bit, a check in this block shows it apart from the noise bit, and TST-nag_off_no_sound that it turns the nag off. Verifies RUL-leave_tells_nag_unticked.
        CHECK(h.leave == (LEAVE_NOISE | LEAVE_NAG_OFF) && h.logId == 0xABCD && h.logNext == 0x01020304);
        for (size_t n = 14; n < v.size(); n++) CHECK(!parseHeader(v.data(), n, h)); // cut short anywhere
        v[27] = 1; CHECK(parseHeader(v.data(), v.size(), h) && h.leave == LEAVE_NOISE); v[27] = 2; CHECK(parseHeader(v.data(), v.size(), h) && h.leave == LEAVE_NAG_OFF);
        for (int off : {-1080, 1080, -1081, 1081}) { v[25] = (uint8_t)off, v[26] = (uint8_t)((uint16_t)off >> 8); CHECK(parseHeader(v.data(), v.size(), h) == (abs(off) == 1080)); } // the offset after: +-18 h
        // TST-header_morning_off: A header with the morning start off gives a schedule that is off with every field zero, though the bytes after the flag still hold values (that it replaces the kept one is saveMorning's, on the device). Verifies RUL-header_off_clears_morning.
        v[14] = 0; CHECK(parseHeader(v.data(), v.size(), h) && !h.morning.on && h.morning.minute == 0 && h.morning.lastDay == 0 && !h.morning.changeAt && !h.morning.offsetAfter); // off: all cleared, the change unread
        v[14] = 1; v[25] = v[26] = 0; CHECK(parseHeader(v.data(), v.size(), h)); v[15] = 0xA0; v[16] = 0x05; CHECK(!parseHeader(v.data(), v.size(), h)); // minute 1440
        // TST-no_other_version_read: Of a header of version 1, 2, 3 or 5 the X1 reads the version alone and nothing after it, for the caller to refuse (the refusal sent is seen on the X1 only). Verifies RUL-msg_version_4_only.
        for (uint8_t x : {1, 2, 3, 5}) { v[1] = x; CHECK(parseHeader(v.data(), v.size(), h) && h.version == x && !h.logId); } // the caller refuses it
    }
    if (part()) { // the `81` answer
        const uint8_t bat[BATTERY_BYTES] = {0xE4, 0x0E, 57, 0x0D, 0xAA, 0x00}; // 3812 mV, 57 %, plugged, no estimate, the table measured, 1.70 %/h
        ChargeTell c; c.cause = CAUSE_ASK; c.before = 52; c.flags = TELL_CURVE_OWN | TELL_ALOUD; c.minutes = 89; c.rate = 0x01B9;
        c.cycles = 0x01020304; c.lastEnd = 81; c.lastPast80 = 0x0105; c.sinceUnplug = 65535; c.atSwitchOn = 64;
        uint8_t o[WANT_BYTES + 1]; memset(o, 0xEE, sizeof o);
        const uint8_t want[] = {0x81, 5, 1, 0xE4, 0x0E, 57, 0x0D, 0xAA, 0x00,
                                5, 52, 0x0A, 89, 0, 0xB9, 0x01, 0x04, 0x03, 0x02, 0x01, 81, 0x05, 0x01, 0xFF, 0xFF, 64, 0xEF, 0xBE, 0x34, 0x12, 4, 3, 2, 1, 0xFE, 0xCA, 2, 0, 17};
        const uint8_t fw[FIRMWARE_BYTES] = {2, 0, 17};
        // TST-want_answer_bytes: The answer to a header holds, byte for byte, the files wanted, the battery, the charge, the CRC-16 of the table and of the curve and the firmware's version (that a push sends it is in push.cpp, handle()). Verifies RUL-x1_sends_state, RUL-x1_answers_files_wanted, RUL-msg_81_answer, RUL-msg_81_files_wanted, RUL-msg_81_battery, RUL-msg_81_charge, RUL-msg_81_charge_before_plug, RUL-msg_81_charge_cycles, RUL-msg_81_last_charge_end, RUL-msg_81_charge_at_switch_on, RUL-msg_81_table_crc, RUL-msg_81_log_position, RUL-msg_81_curve_crc, RUL-msg_81_firmware_version.
        wantAnswer(5, 1, bat, c, 0xBEEF, 0x1234, 0x01020304, 0xCAFE, fw, o); CHECK(sizeof want == 39 && WANT_BYTES == 39 && CHARGE_TELL_BYTES == 17 && !memcmp(o, want, 39) && o[39] == 0xEE);
        // TST-refusal_bytes: The refusal is 84, the protocol's version 4, then the firmware's three bytes, and nothing more. Verifies RUL-msg_84_versions_told.
        uint8_t no[REFUSED_BYTES + 1]; memset(no, 0xEE, sizeof no); refusal(fw, no); const uint8_t k84[] = {0x84, 4, 2, 0, 17, 0xEE}; CHECK(sizeof k84 == sizeof no && !memcmp(no, k84, sizeof no));
        auto version = [](const char *s, uint8_t a, uint8_t b, uint8_t c) { uint8_t v[FIRMWARE_BYTES] = {9, 9, 9}; firmwareVersion(s, v); return v[0] == a && v[1] == b && v[2] == c; };
        CHECK(version("2.0.0", 2, 0, 0) && version("10.255.3", 10, 255, 3));
        for (const char *s : {"", "2", "2.0", "2.0.", "2.0.0.1", "2.0.0-rc1", "2.256.0", "2.0000.0", ".0.0", "v2.0.0"}) CHECK(version(s, 0, 0, 0));
        // TST-table_and_curve_receipts_2: The receipt for a table taken is 86, 0 and the CRC-16 in use (the 1 of a refusal is asserted with the curve's, from the same function: TST-table_and_curve_receipts). Verifies RUL-msg_86_table_receipt.
        uint8_t k[TAKEN_BYTES]; takenReceipt(MSG_TABLE_RECEIPT, true, 0xBEEF, k); const uint8_t k86[] = {0x86, 0, 0xEF, 0xBE}; CHECK(sizeof k == 4 && !memcmp(k, k86, 4)); // the receipts
        // TST-table_and_curve_receipts: The receipt for a curve refused is 87, 1 and the CRC-16 in use, in the table receipt's layout. Verifies RUL-msg_87_curve_receipt.
        takenReceipt(MSG_CURVE_RECEIPT, false, 0xCAFE, k); const uint8_t k87[] = {0x87, 1, 0xFE, 0xCA}; CHECK(!memcmp(k, k87, 4));
        CHECK(CAUSE_SWITCH_OFF == 6 && CAUSE_FULL == 7 && BATT_LOGGER == 16 && BATT_FULL == 32);
        ChargeTell none; uint8_t t[CHARGE_TELL_BYTES]; writeChargeTell(none, t); // nothing known: the "none" values
        CHECK(t[0] == CAUSE_BUTTON && t[1] == 255 && t[2] == 0 && t[11] == 255 && t[14] == 0xFF && t[15] == 0xFF && t[16] == 255);
    }
}
