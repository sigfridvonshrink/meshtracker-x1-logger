// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// Host tests of src/core: the RTC, the morning start and the loop's clock.
#include "test_common.h"

void test_clock() {
    if (part()) { // the switch-on's reading (RUL-off_when_window_ends), and the deep sleep waiting for a window
        // TST-deep_sleep_waits: Off and unplugged, the deepest sleep is not due while a window is open and is due once it is not (the 60 s with no phone are push.cpp's, seen only on the device). Verifies RUL-off_when_window_ends, RUL-off_controller_asleep.
        CHECK(!sleepDue({false, false, false, false, false, true}) && sleepDue({false, false, false, false, false, false}));
        CHECK(!sleepDue({true, false, false, false, false, false}) && !sleepDue({false, true, false, false, false, false})); // logging; on the cable
        // TST-time_ask_before_sleep: With the receiver's time still to be asked for, the X1 does not go to its deepest sleep. Verifies RUL-time_ask_before_sleep.
        CHECK(!sleepDue({false, false, false, false, false, false, true}));
        { TimeAsk a; NmeaIn n; CHECK(a.idle()); a.poll(0, true, false, n); CHECK(!a.idle()); TimeAsk b; b.end(); CHECK(!b.idle()); }
        CHECK(!sleepDue({false, false, true, false, false, false}) && !sleepDue({false, false, false, true, false, false}) && !sleepDue({false, false, false, false, true, false}));
    }
    if (part()) { // the RTC's registers, its alarm, and the morning start's next time
        uint8_t r[7]; uint32_t u = 0;
        const uint32_t t = 1797772800; // 2026-12-20 13:20:00 UTC, a Sunday
        rtcTimeRegs(t, r);
        // TST-rtc_registers_hold_utc: The time registers made for 2026-12-20 13:20:00 UTC hold just that UTC date and time, with no offset. Verifies RUL-holds_utc.
        CHECK(r[0] == 0x00 && r[1] == 0x20 && r[2] == 0x13 && r[3] == 0x01 && r[4] == 0x20 && r[5] == 0x12 && r[6] == 0x26);
        CHECK(rtcUnixFrom(r, u) && u == t);
        rtcTimeRegs(UNIX_2000, r); CHECK(r[3] == 0x40 && rtcUnixFrom(r, u) && u == UNIX_2000); // a Saturday
        for (uint32_t x = UNIX_2000; x < 4102444800u; x += 86400u * 37 + 3601) { rtcTimeRegs(x, r); if (!rtcUnixFrom(r, u) || u != x) { CHECK(false); break; } }
        const uint8_t junk[7] = {0x5A, 0x00, 0x00, 0x01, 0x01, 0x01, 0x00}; CHECK(!rtcUnixFrom(junk, u)); // 5A seconds
        const uint8_t feb30[7] = {0, 0, 0, 1, 0x30, 0x02, 0x26}; CHECK(!rtcUnixFrom(feb30, u));
        uint8_t all[16]; rtcInitRegs(t, all);
        CHECK(all[8] == 0x80 && all[9] == 0x80 && all[10] == 0x80 && all[RTC_EXT] == 0x02 && all[RTC_FLAGS] == 0 && all[RTC_CONTROL] == 0x40);
        uint8_t a[3]; rtcAlarmRegs(1797835800, a); CHECK(a[0] == 0x50 && a[1] == 0x06 && a[2] == 0x21); // Mon 21 Dec 06:50 UTC
        MorningSchedule s; s.on = true; s.minute = 450; s.offset = 60; // 07:30 at UTC+1
        s.lastDay = (uint16_t)((t - UNIX_2000) / 86400 + 5); // Fri 25 Dec
        CHECK(nextMorningStart(s, t) == 1797834600); // Sunday 14:20 local: tomorrow 07:30 local = 06:30 UTC
        CHECK(nextMorningStart(s, 1797834600) == 1797834600 + 86400); // at the start itself: the next day's
        CHECK(nextMorningStart(s, 1797834599) == 1797834600);
        // TST-next_start_last_day: After the last day's start there is no next start, while one second before it that start is still given (that the alarm is then switched off is morningArm's, on the device). Verifies RUL-no_alarm_after_last_day.
        CHECK(nextMorningStart(s, 1797834600 + 4 * 86400) == 0); // after Friday's: none
        CHECK(nextMorningStart(s, 1797834600 + 4 * 86400 - 1) == 1797834600 + 4 * 86400); // Friday's itself
        MorningSchedule e = s; e.offset = -300; e.minute = 23 * 60 + 30; // 23:30 at UTC-5: past midnight UTC
        CHECK(nextMorningStart(e, t) == 1797827400); // Sunday 08:20 local: today 23:30 local = Mon 04:30 UTC
        MorningSchedule o = s; o.on = false; CHECK(nextMorningStart(o, t) == 0);
        uint8_t b[SCHEDULE_BYTES]; writeSchedule(e, b); MorningSchedule back;
        CHECK(readSchedule(b, sizeof b, back) && back.on && back.minute == e.minute && back.offset == -300 && back.lastDay == e.lastDay);
        b[3] ^= 1; CHECK(!readSchedule(b, sizeof b, back) && !back.on); // damaged: nothing
        e.changeAt = 1792890000; e.offsetAfter = -360; writeSchedule(e, b);
        // TST-morning_start_kept_bytes: The schedule is written as 15 bytes and read back whole, and the checks after it refuse it when cut short or with a bit of any byte changed. Verifies RUL-morning_start_15_bytes.
        CHECK(sizeof b == 15 && readSchedule(b, sizeof b, back) && back.changeAt == 1792890000 && back.offsetAfter == -360 && back.minute == e.minute && back.lastDay == e.lastDay);
        for (size_t n = 0; n < sizeof b; n++) CHECK(!readSchedule(b, n, back)); // cut short, at 9 bytes too
        for (size_t i = 0; i < sizeof b; i++) { b[i] ^= 0x10; CHECK(!readSchedule(b, sizeof b, back)); b[i] ^= 0x10; }
        uint8_t old[9]; memcpy(old, b, 8); old[8] = crc8(old, 8); // the layout without the change
        CHECK(readSchedule(old, sizeof old, back) && back.on && back.minute == e.minute && back.offset == -300 && back.lastDay == e.lastDay && !back.changeAt && !back.offsetAfter);
        old[4] ^= 1; CHECK(!readSchedule(old, sizeof old, back));
    }
    if (part()) { // the morning start across the phone's clock change
        const auto at = [](int y, int m, int d, int h, int mi) { return UNIX_2000 + daysFromDate(y, m, d) * 86400u + (uint32_t)(h * 3600 + mi * 60); }; // UTC
        MorningSchedule a; a.on = true; a.minute = 450; a.offset = 120; a.lastDay = daysFromDate(2026, 10, 30); a.changeAt = at(2026, 10, 25, 1, 0); a.offsetAfter = 60; // autumn, 07:30
        // TST-start_across_clock_change: A 07:30 start asked for on the evening before the autumn change comes at 07:30 by the offset after it, and the spring change is checked likewise. Verifies RUL-start_keeps_local_time, CON-app_morning_same_local_time.
        CHECK(nextMorningStart(a, at(2026, 10, 24, 18, 0)) == at(2026, 10, 25, 6, 30) && nextMorningStart(a, at(2026, 10, 25, 2, 0)) == at(2026, 10, 25, 6, 30)); // the evening before, and after the change
        CHECK(nextMorningStart(a, a.changeAt - 1) == at(2026, 10, 25, 6, 30) && nextMorningStart(a, a.changeAt) == at(2026, 10, 25, 6, 30));
        CHECK(nextMorningStart(a, at(2026, 10, 24, 4, 0)) == at(2026, 10, 24, 5, 30)); // before the change: the offset before,
        CHECK(nextMorningStart(a, at(2026, 10, 24, 5, 30)) == at(2026, 10, 25, 6, 30) && nextMorningStart(a, at(2026, 10, 25, 6, 30)) == at(2026, 10, 26, 6, 30)); // and the one after it, the offset after
        MorningSchedule n = a; n.changeAt = 0; CHECK(nextMorningStart(n, at(2026, 10, 24, 18, 0)) == at(2026, 10, 25, 5, 30)); // none known: the offset after is not looked at
        MorningSchedule l = a; l.lastDay = daysFromDate(2026, 10, 25); CHECK(nextMorningStart(l, at(2026, 10, 24, 18, 0)) == at(2026, 10, 25, 6, 30) && nextMorningStart(l, at(2026, 10, 25, 6, 30)) == 0); // the last day, the change's
        l.lastDay--; CHECK(nextMorningStart(l, at(2026, 10, 24, 18, 0)) == 0);
        MorningSchedule p = a; p.offset = 60; p.offsetAfter = 120; p.changeAt = at(2027, 3, 28, 1, 0); p.lastDay = daysFromDate(2027, 3, 30); // spring
        CHECK(nextMorningStart(p, at(2027, 3, 27, 18, 0)) == at(2027, 3, 28, 5, 30) && nextMorningStart(p, at(2027, 3, 28, 1, 0)) == at(2027, 3, 28, 5, 30) && nextMorningStart(p, at(2027, 3, 27, 6, 0)) == at(2027, 3, 27, 6, 30));
        // midnight's side: the local date by the offset at the start, for the last day too
        MorningSchedule z = p; z.minute = 30; z.lastDay = daysFromDate(2027, 3, 29); CHECK(nextMorningStart(z, at(2027, 3, 28, 12, 0)) == at(2027, 3, 28, 22, 30) && nextMorningStart(z, at(2027, 3, 28, 22, 30)) == 0);
        // 02:30 on the night itself: repeated, once, the first time; skipped, with the offset before: 03:30 on the clock
        a.minute = p.minute = 150;
        // TST-repeated_start_once: A 02:30 start on the night the hour repeats comes at the first 02:30, and the next one after it is the following day's. Verifies RUL-repeated_start_comes_once.
        CHECK(nextMorningStart(a, at(2026, 10, 24, 18, 0)) == at(2026, 10, 25, 0, 30) && nextMorningStart(a, at(2026, 10, 25, 0, 30)) == at(2026, 10, 26, 1, 30));
        // TST-skipped_start_later: A 02:30 start on the night the hour is skipped comes at 03:30 on the clock, and the next day's at 02:30 again. Verifies RUL-skipped_start_comes_later.
        CHECK(nextMorningStart(p, at(2027, 3, 27, 18, 0)) == at(2027, 3, 28, 1, 30) && nextMorningStart(p, at(2027, 3, 28, 1, 30)) == at(2027, 3, 29, 0, 30));
        p.minute = 120; CHECK(nextMorningStart(p, at(2027, 3, 27, 18, 0)) == at(2027, 3, 28, 1, 0)); p.minute = 180; CHECK(nextMorningStart(p, at(2027, 3, 27, 18, 0)) == at(2027, 3, 28, 1, 0)); // the gap's edges
        // every start time, asked again at each start as the alarm is armed: one a local day, across either change
        for (MorningSchedule s : {a, p}) for (s.minute = 0; s.minute < 1440; s.minute++) { uint32_t t = s.changeAt - 3 * 86400, was = 0; int starts = 0; bool right = true;
            while (starts < 400 && (t = nextMorningStart(s, t))) { if (was) right &= t - was >= 82800 && t - was <= 90000; was = t, starts++; } // bounded: a fault that repeats a start fails here, it does not hang
            const int days = s.lastDay - (int)((s.changeAt - 3 * 86400 + s.offset * 60 - UNIX_2000) / 86400); CHECK(right && starts == days + (s.minute * 60u > (s.changeAt + s.offset * 60u - UNIX_2000) % 86400)); }
    }
    if (part()) { // the loop's clock: the core's millis() until the ticks' end, then on without a jump, and round at 2^32 ms
        const auto core = [](uint32_t ticks) { return (uint32_t)((uint64_t)ticks * 1000 / 1024); };
        { LongClock c; for (uint32_t t : {0u, 1u, 1023u, 1024u, 3000000000u, 0xFFFFFFFFu}) CHECK(c.ms(t) == core(t)); CHECK(core(0xFFFFFFFFu) == 4194303999u && c.ms(0) == 4194304000u && c.ms(1024) == 4194305000u); }
        LongClock c; uint64_t ticks = 0; uint32_t was = 0; bool right = true; // 200 days in steps of up to 11 hours: across the ticks' end four times, the milliseconds' four
        for (int i = 0; ticks < 200ull * 86400 * 1024; i++) { const uint32_t step = i % 3 ? (uint32_t)rand() % 40000000u : 1 + (uint32_t)rand() % 30; ticks += step; const uint32_t now = c.ms((uint32_t)ticks), gone = now - was; const uint64_t exact = (uint64_t)step * 1000 / 1024; right &= now == (uint32_t)(ticks * 1000 / 1024) && gone >= exact && gone <= exact + 1; was = now; }
        CHECK(right);
        LongClock e; const uint32_t since = e.ms(0xFFFFFFFFu - 511); CHECK(e.ms(512) - since == 1000); // a second across the ticks' end is a second
    }
    if (part()) { // the RTC chip's 16 registers
        uint8_t r[16]; memset(r, 0xEE, sizeof r); rtcInitRegs(1797772800, r); // 2026-12-20 13:20:00, a Sunday
        const uint8_t want[16] = {0x00, 0x20, 0x13, 0x01, 0x20, 0x12, 0x26, 0x00, 0x80, 0x80, 0x80, 0x00, 0x00, 0x02, 0x00, 0x40};
        // TST-clock_chip_every_register: For a time every one of the 16 registers has its value, the time, the RAM, the alarm, the timer, the extension, the flags and the control (that all are written to the chip at each setting is the device's part). Verifies RUL-rtc_registers_all_set.
        CHECK(!memcmp(r, want, sizeof r));
    }
}
