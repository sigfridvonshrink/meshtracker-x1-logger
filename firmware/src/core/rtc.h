// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// The RTC chip (YSN8900EP3, an Epson RX8900: docs/hardware.md, The hardware; ../reference/
// epson_rx8900_application_manual_etm45e-11.pdf) as plain arithmetic: its registers from and to UTC, its alarm, and
// the morning start's next time (spec/firmware.md, The clock and the morning start). The bus itself is main.cpp's.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "epo.h"

namespace x1 {

constexpr uint32_t UNIX_2000 = 946684800; // 2000-01-01 00:00 UTC
constexpr uint8_t RTC_ADDRESS = 0x32;
// Registers (the manual's §8.1.2): 00..06 the time, 07 RAM, 08..0A the alarm, 0D extension, 0E flags, 0F control.
enum : uint8_t { RTC_ALARM = 0x08, RTC_EXT = 0x0D, RTC_FLAGS = 0x0E, RTC_CONTROL = 0x0F };
enum : uint8_t { RTC_AF = 0x08, RTC_VLF = 0x02, RTC_VDET = 0x01 }; // in the flags
enum : uint8_t { RTC_AIE = 0x08, RTC_CSEL0 = 0x40 };               // in the control
enum : uint8_t { RTC_WADA = 0x40, RTC_TSEL1 = 0x02 };              // in the extension: the alarm on the day of the month

// The seven time registers (BCD; WEEK one bit, Sunday bit 0) for a Unix time from 2000 to 2099.
void rtcTimeRegs(uint32_t unix, uint8_t r[7]);
// Back: false when they are no time at all (bad BCD, a day that does not exist).
bool rtcUnixFrom(const uint8_t r[7], uint32_t &unix);
// The 16 registers 00..0F as a power-up asks them set (the manual's §8.1, after VLF): the time, RAM 0, the alarm off,
// the timer 0, the extension and control at their defaults, the flags cleared.
void rtcInitRegs(uint32_t unix, uint8_t r[16]);
// The alarm registers 08..0A for a start: its minute, hour and day of the month, each compared (WADA set).
void rtcAlarmRegs(uint32_t unix, uint8_t a[3]);

// The next morning start after `unixNow`, in Unix seconds; 0: none (off, or past the last day). Each day's start is
// reckoned with the offset in force at that start. A start time the clock change repeats comes once, the first time; one
// it skips comes with the offset before, so later on the clock by what was skipped (02:30 at 03:30): both as java.time has it.
uint32_t nextMorningStart(const MorningSchedule &s, uint32_t unixNow);
// A start that came while the clock had no time: between `up` seconds ago, when the controller started, and now (spec/firmware.md RUL-missed_start_made_up).
bool morningMissed(const MorningSchedule &s, uint32_t unixNow, uint32_t up);

// The schedule as kept in the controller's flash: 'M', on, minute, offset, last day, the next change and
// the offset after it, then the CRC-8 of those fourteen. One of 9 bytes, without the change, is read as no change known.
constexpr size_t SCHEDULE_BYTES = 15;
void writeSchedule(const MorningSchedule &s, uint8_t b[SCHEDULE_BYTES]);
bool readSchedule(const uint8_t *b, size_t n, MorningSchedule &s);

} // namespace x1
