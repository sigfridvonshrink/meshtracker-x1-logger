// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// One GNSS fix, as the receiver gives it, in integers.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace x1 {

constexpr uint16_t ERR_UNKNOWN = 1023;

struct Fix {
    uint16_t day = 0;       // days since 2000-01-01, UTC
    uint32_t sod = 0;       // second of that day
    int32_t lat = 0;        // 1e-5 minute of arc, north positive
    int32_t lon = 0;        // 1e-5 minute of arc, east positive
    int32_t alt = 0;        // 0.1 m above mean sea level
    uint16_t speed = 0;     // 0.01 knot
    uint16_t course = 0;    // 0.1 degree, 0..3599
    uint16_t hdop = 0;      // 0.01, capped at 1023
    uint8_t sats = 0;       // capped at 63
    uint8_t quality = 0;    // GGA fix quality, 1..7
    uint16_t err = ERR_UNKNOWN; // 0.1 m, GST semi-major axis; capped at 1022
    uint32_t pres = 0;          // the barometer: 0.25 Pa, 0 when there was no reading
};

// What a file's fixes carry beyond position: its blocks on the drive are as wide as these make them.
enum Carries : uint8_t { CARRIES_ERR = 1, CARRIES_X1 = 2 }; // $GNGST; $PX1BA, the barometer

// Calendar: days since 2000-01-01 <-> date. Years 2000..2099.
uint16_t daysFromDate(int y, int m, int d);
void dateFromDays(uint16_t days, int &y, int &m, int &d);

uint8_t crc8(const uint8_t *p, size_t n);
uint16_t crc16(const uint8_t *p, size_t n);

} // namespace x1
