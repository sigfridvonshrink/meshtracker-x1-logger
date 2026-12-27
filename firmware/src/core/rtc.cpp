// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "rtc.h"

#include "fix.h"

namespace x1 {

static uint8_t bcd(unsigned v) { return (uint8_t)((v / 10) << 4 | v % 10); }
static bool unbcd(uint8_t b, unsigned max, unsigned &v)
{
    if ((b & 15) > 9 || (b >> 4) > 9) return false;
    v = (b >> 4) * 10 + (b & 15);
    return v <= max;
}

void rtcTimeRegs(uint32_t unix, uint8_t r[7])
{
    const uint32_t t = unix - UNIX_2000, sod = t % 86400;
    const uint16_t day = (uint16_t)(t / 86400);
    int y, m, d;
    dateFromDays(day, y, m, d);
    r[0] = bcd(sod % 60), r[1] = bcd(sod / 60 % 60), r[2] = bcd(sod / 3600);
    r[3] = (uint8_t)(1u << (day + 6) % 7); // 2000-01-01 was a Saturday
    r[4] = bcd((unsigned)d), r[5] = bcd((unsigned)m), r[6] = bcd((unsigned)(y - 2000));
}

bool rtcUnixFrom(const uint8_t r[7], uint32_t &unix)
{
    unsigned s, mi, h, d, m, y;
    if (!unbcd(r[0] & 0x7F, 59, s) || !unbcd(r[1] & 0x7F, 59, mi) || !unbcd(r[2] & 0x3F, 23, h)) return false;
    if (!unbcd(r[4] & 0x3F, 31, d) || !unbcd(r[5] & 0x1F, 12, m) || !unbcd(r[6], 99, y) || !d || !m) return false;
    const uint16_t day = daysFromDate(2000 + (int)y, (int)m, (int)d);
    int yy, mm, dd;
    dateFromDays(day, yy, mm, dd);
    if (dd != (int)d || mm != (int)m) return false; // the 31st of a short month
    unix = UNIX_2000 + day * 86400u + h * 3600u + mi * 60u + s;
    return true;
}

void rtcInitRegs(uint32_t unix, uint8_t r[16])
{
    rtcTimeRegs(unix, r);
    r[7] = 0;
    r[8] = r[9] = r[10] = 0x80; // AE: not compared, so no alarm
    r[11] = r[12] = 0;
    r[RTC_EXT] = RTC_TSEL1, r[RTC_FLAGS] = 0, r[RTC_CONTROL] = RTC_CSEL0;
}

void rtcAlarmRegs(uint32_t unix, uint8_t a[3])
{
    uint8_t t[7];
    rtcTimeRegs(unix, t);
    a[0] = t[1], a[1] = t[2], a[2] = t[4]; // minute, hour, day of the month; AE clear in each
}

// The start on a local day: the offset after the change only if the start then lies at or after it.
static int64_t startOn(const MorningSchedule &s, int64_t day)
{
    const int64_t local = UNIX_2000 + day * 86400 + s.minute * 60, before = local - s.offset * 60, after = local - s.offsetAfter * 60;
    return s.changeAt && before >= s.changeAt && after >= s.changeAt ? after : before;
}

uint32_t nextMorningStart(const MorningSchedule &s, uint32_t unixNow)
{
    if (!s.on) return 0;
    // From the earlier of the two local dates it can be: no start of a day before that one still lies ahead.
    const int64_t local = (int64_t)unixNow + (s.changeAt && s.offsetAfter < s.offset ? s.offsetAfter : s.offset) * 60;
    if (local < (int64_t)UNIX_2000) return 0;
    int64_t day = (local - UNIX_2000) / 86400;
    while (day <= s.lastDay && startOn(s, day) <= unixNow) day++;
    return day <= s.lastDay ? (uint32_t)startOn(s, day) : 0;
}

bool morningMissed(const MorningSchedule &s, uint32_t unixNow, uint32_t up)
{
    const uint32_t next = nextMorningStart(s, unixNow - up - 3); // 3 s: the bootloader's, before the controller's clock runs
    return next && next <= unixNow;
}

void writeSchedule(const MorningSchedule &s, uint8_t b[SCHEDULE_BYTES])
{
    b[0] = 0x4D, b[1] = s.on; // 'M'
    b[2] = (uint8_t)s.minute, b[3] = (uint8_t)(s.minute >> 8);
    b[4] = (uint8_t)s.offset, b[5] = (uint8_t)((uint16_t)s.offset >> 8);
    b[6] = (uint8_t)s.lastDay, b[7] = (uint8_t)(s.lastDay >> 8);
    for (int i = 0; i < 4; i++) b[8 + i] = (uint8_t)(s.changeAt >> 8 * i);
    b[12] = (uint8_t)s.offsetAfter, b[13] = (uint8_t)((uint16_t)s.offsetAfter >> 8);
    b[14] = crc8(b, 14);
}

bool readSchedule(const uint8_t *b, size_t n, MorningSchedule &s)
{
    s = MorningSchedule();
    const bool whole = n >= SCHEDULE_BYTES; // else the 9 bytes without the change
    const size_t crcAt = whole ? SCHEDULE_BYTES - 1 : 8;
    if ((!whole && n != 9) || b[0] != 0x4D || b[1] > 1 || b[crcAt] != crc8(b, crcAt)) return false;
    MorningSchedule t;
    t.on = b[1];
    t.minute = (uint16_t)(b[2] | b[3] << 8);
    t.offset = (int16_t)(b[4] | b[5] << 8);
    t.lastDay = (uint16_t)(b[6] | b[7] << 8);
    if (whole) t.changeAt = b[8] | b[9] << 8 | b[10] << 16 | (uint32_t)b[11] << 24, t.offsetAfter = (int16_t)(b[12] | b[13] << 8);
    if (t.minute > 1439 || t.offset < -18 * 60 || t.offset > 18 * 60 || t.offsetAfter < -18 * 60 || t.offsetAfter > 18 * 60) return false;
    s = t;
    return true;
}

} // namespace x1
